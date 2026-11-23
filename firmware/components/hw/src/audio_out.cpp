#include <atomic>

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hw/hw.hpp"
#include "hw/pins.hpp"
#include "pin_routing.hpp"

namespace hw {
namespace {

const char* TAG = "hw.audio";

constexpr uint32_t kSampleRateHz = 22050;
constexpr size_t kBlockSamples = 256;   // one render, about 11.6 ms
constexpr uint32_t kDmaDescriptors = 4;
constexpr uint32_t kTaskStack = 4096;
constexpr UBaseType_t kTaskPriority = 10;  // above the main loop and console
constexpr TickType_t kWriteTimeout = pdMS_TO_TICKS(100);

SemaphoreHandle_t s_mixer_mutex = nullptr;
i2s_chan_handle_t s_tx = nullptr;
TaskHandle_t s_task = nullptr;
std::atomic<bool> s_running{false};  // false while the pins are detached

i2s_std_gpio_config_t gpio_cfg() {
  i2s_std_gpio_config_t g = {};
  g.mclk = I2S_GPIO_UNUSED;
  g.bclk = pins::kI2sBclk;
  g.ws = pins::kI2sWs;
  g.dout = pins::kI2sDout;
  g.din = I2S_GPIO_UNUSED;
  return g;
}

void audio_task(void* arg) {
  auto& mixer = *static_cast<logic::Mixer*>(arg);
  int16_t buf[kBlockSamples];
  for (;;) {
    if (!s_running.load()) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    audio_lock();
    mixer.render(buf, kBlockSamples);
    audio_unlock();
    size_t written = 0;
    // Blocks until DMA has room, which paces the task at the sample rate.
    // Returns an error without blocking if the channel was just disabled.
    i2s_channel_write(s_tx, buf, sizeof(buf), &written, kWriteTimeout);
  }
}

}  // namespace

void audio_lock() { xSemaphoreTake(s_mixer_mutex, portMAX_DELAY); }
void audio_unlock() { xSemaphoreGive(s_mixer_mutex); }

void audio_init(logic::Mixer& mixer) {
  const gpio_config_t sd_cfg = {
      .pin_bit_mask = 1ULL << pins::kAmpSd,
      .mode = GPIO_MODE_OUTPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  ESP_ERROR_CHECK(gpio_config(&sd_cfg));
  ESP_ERROR_CHECK(gpio_set_level(pins::kAmpSd, 0));

  s_mixer_mutex = xSemaphoreCreateMutex();
  configASSERT(s_mixer_mutex);

  i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chan_cfg.dma_desc_num = kDmaDescriptors;
  chan_cfg.dma_frame_num = kBlockSamples;
  chan_cfg.auto_clear_after_cb = true;  // send silence on underrun instead of repeating stale data
  ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, &s_tx, nullptr));

  // On the S3 the mono default puts the same sample in both slots, so the
  // MAX98357A gets it whichever slot its SD level selects.
  i2s_std_config_t std_cfg = {};
  std_cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRateHz);
  std_cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
  // No pins and no clocks yet (carry-over 2): the rail may still be off.
  // rails_set(true) -> audio_attach_pins() routes the pins and enables the channel.
  std_cfg.gpio_cfg = gpio_cfg();
  std_cfg.gpio_cfg.bclk = I2S_GPIO_UNUSED;
  std_cfg.gpio_cfg.ws = I2S_GPIO_UNUSED;
  std_cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
  ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_tx, &std_cfg));
  s_running.store(false);  // the task parks until audio_attach_pins()

  BaseType_t ok = xTaskCreate(audio_task, "audio", kTaskStack, &mixer, kTaskPriority, &s_task);
  configASSERT(ok == pdPASS);
  ESP_LOGI(TAG, "I2S %u Hz mono 16-bit, %u-sample blocks", (unsigned)kSampleRateHz,
           (unsigned)kBlockSamples);
}

void audio_set_amp(bool on) { ESP_ERROR_CHECK(gpio_set_level(pins::kAmpSd, on ? 1 : 0)); }

namespace detail {

void audio_detach_pins() {
  if (!s_tx || !s_running.load()) return;
  s_running.store(false);
  // Waits for a write in progress; the task then parks on its notification.
  ESP_ERROR_CHECK(i2s_channel_disable(s_tx));
}

void audio_attach_pins() {
  if (!s_tx || s_running.load()) return;
  const i2s_std_gpio_config_t g = gpio_cfg();
  ESP_ERROR_CHECK(i2s_channel_reconfig_std_gpio(s_tx, &g));
  ESP_ERROR_CHECK(i2s_channel_enable(s_tx));
  s_running.store(true);
  xTaskNotifyGive(s_task);
}

}  // namespace detail
}  // namespace hw
