#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "hw/hw.hpp"
#include "hw/pins.hpp"
#include "led_strip.h"
#include "pin_routing.hpp"

namespace hw {
namespace {

const char* TAG = "hw.led";

constexpr uint32_t kRmtResolutionHz = 10 * 1000 * 1000;  // 10 MHz, 0.1 us ticks

SemaphoreHandle_t s_mutex = nullptr;  // guards s_strip (main loop vs console rail off/on)
led_strip_handle_t s_strip = nullptr;  // null while detached

void create_strip() {
  led_strip_config_t strip_cfg = {};
  strip_cfg.strip_gpio_num = pins::kLedData;
  strip_cfg.max_leds = logic::kNumPixels;
  strip_cfg.led_model = LED_MODEL_SK6812;
  strip_cfg.color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB;
  strip_cfg.flags.invert_out = false;

  led_strip_rmt_config_t rmt_cfg = {};
  rmt_cfg.clk_src = RMT_CLK_SRC_DEFAULT;
  rmt_cfg.resolution_hz = kRmtResolutionHz;
  rmt_cfg.flags.with_dma = false;

  // No clear here: the rail may still be off, and the line idles low.
  ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &s_strip));
}

}  // namespace

void led_init() {
  s_mutex = xSemaphoreCreateMutex();
  configASSERT(s_mutex);
  // No strip yet (carry-over 2): rails_set(true) -> led_attach_pins() creates it
  // once 3V3_SW is up. Until then LED_DATA stays a low GPIO and led_show is a no-op.
  ESP_LOGI(TAG, "SK6812 x%u on GPIO%d", (unsigned)logic::kNumPixels, (int)pins::kLedData);
}

void led_show(const logic::Rgb px[logic::kNumPixels]) {
  if (!s_mutex) return;
  xSemaphoreTake(s_mutex, portMAX_DELAY);
  if (s_strip) {
    for (size_t i = 0; i < logic::kNumPixels; ++i) {
      ESP_ERROR_CHECK(led_strip_set_pixel(s_strip, i, px[i].r, px[i].g, px[i].b));
    }
    ESP_ERROR_CHECK(led_strip_refresh(s_strip));
  }
  xSemaphoreGive(s_mutex);
}

namespace detail {

void led_detach_pins() {
  if (!s_mutex) return;
  xSemaphoreTake(s_mutex, portMAX_DELAY);
  if (s_strip) {
    ESP_ERROR_CHECK(led_strip_del(s_strip));
    s_strip = nullptr;
  }
  xSemaphoreGive(s_mutex);
}

void led_attach_pins() {
  if (!s_mutex) return;
  xSemaphoreTake(s_mutex, portMAX_DELAY);
  if (!s_strip) create_strip();
  xSemaphoreGive(s_mutex);
}

}  // namespace detail
}  // namespace hw
