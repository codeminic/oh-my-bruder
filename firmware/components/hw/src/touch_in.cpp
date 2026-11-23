#include <optional>

#include "driver/touch_sens.h"
#include "esp_err.h"
#include "esp_log.h"
#include "hw/hw.hpp"
#include "hw/pins.hpp"
#include "logic/touch_threshold.hpp"
#include "pin_routing.hpp"

// Uses esp_driver_touch_sens (driver/touch_sens.h), not the legacy
// driver/touch_pad.h API: in IDF v5.5 it is the maintained driver for the S3,
// and touch_sensor_config_sleep_wakeup() can name one channel (TOUCH1) as the
// only deep-sleep wake source with the RTC peripherals powered down
// (deep_slp_allow_pd + deep_slp_chan): see detail::touch_prepare_sleep.

namespace hw {
namespace {

const char* TAG = "hw.touch";

struct TouchChannel {
  int id;
  gpio_num_t gpio;
};
// Indexed by logic::Zone.
constexpr TouchChannel kChannels[logic::kNumZones] = {
    {1, pins::kTouchT1},  // Roof: TOUCH1
    {2, pins::kTouchT2},  // BackLeft: TOUCH2
    {4, pins::kTouchT3},  // BackRight: TOUCH4
};

// IDF example defaults for the S3: 500 charge/discharge cycles per measurement
// between 0.5 V and 2.2 V, fastest charge speed.
constexpr uint32_t kChargeTimes = 500;
// The driver's own active threshold only drives its active/inactive events,
// which we do not use while awake: logic::TapDetector does the detection in
// software. The deep-sleep wake threshold is computed from the benchmark at
// sleep time (detail::touch_prepare_sleep), not from this.
constexpr uint32_t kDriverActiveThresh = 2000;
constexpr int kInitialScans = 3;
constexpr int kInitialScanTimeoutMs = 2000;

touch_sensor_handle_t s_sens = nullptr;
touch_channel_handle_t s_chan[logic::kNumZones] = {};

}  // namespace

void touch_init() {
  if (s_sens) return;
  touch_sensor_sample_config_t sample_cfg[TOUCH_SAMPLE_CFG_NUM] = {
      TOUCH_SENSOR_V2_DEFAULT_SAMPLE_CONFIG(kChargeTimes, TOUCH_VOLT_LIM_L_0V5, TOUCH_VOLT_LIM_H_2V2),
  };
  const touch_sensor_config_t sens_cfg = TOUCH_SENSOR_DEFAULT_BASIC_CONFIG(1, sample_cfg);
  ESP_ERROR_CHECK(touch_sensor_new_controller(&sens_cfg, &s_sens));

  touch_channel_config_t chan_cfg = {};
  chan_cfg.active_thresh[0] = kDriverActiveThresh;
  chan_cfg.charge_speed = TOUCH_CHARGE_SPEED_7;
  chan_cfg.init_charge_volt = TOUCH_INIT_CHARGE_VOLT_DEFAULT;
  for (size_t z = 0; z < logic::kNumZones; ++z) {
    ESP_ERROR_CHECK(touch_sensor_new_channel(s_sens, kChannels[z].id, &chan_cfg, &s_chan[z]));
    touch_chan_info_t info = {};
    ESP_ERROR_CHECK(touch_sensor_get_channel_info(s_chan[z], &info));
    if (info.chan_gpio != kChannels[z].gpio) {
      ESP_LOGE(TAG, "TOUCH%d is on GPIO%d, pin map says GPIO%d", kChannels[z].id,
               static_cast<int>(info.chan_gpio), static_cast<int>(kChannels[z].gpio));
    }
  }

  // Hardware IIR smoothing for the data we read; the benchmark filter only
  // feeds the driver's own threshold logic.
  const touch_sensor_filter_config_t filter_cfg = TOUCH_SENSOR_DEFAULT_FILTER_CONFIG();
  ESP_ERROR_CHECK(touch_sensor_config_filter(s_sens, &filter_cfg));

  ESP_ERROR_CHECK(touch_sensor_enable(s_sens));
  // A few one-shot scans so the first reads are valid (IDF example practice).
  for (int i = 0; i < kInitialScans; ++i) {
    ESP_ERROR_CHECK(touch_sensor_trigger_oneshot_scanning(s_sens, kInitialScanTimeoutMs));
  }
  // Continuous scanning is triggered by the touch FSM's own timer.
  ESP_ERROR_CHECK(touch_sensor_start_continuous_scanning(s_sens));
  ESP_LOGI(TAG, "touch on TOUCH1/2/4");
}

uint32_t touch_read_raw(logic::Zone z) {
  const size_t i = static_cast<size_t>(z);
  if (!s_sens || i >= logic::kNumZones) return 0;
  uint32_t data[TOUCH_SAMPLE_CFG_NUM] = {};
  if (touch_channel_read_data(s_chan[i], TOUCH_CHAN_DATA_TYPE_SMOOTH, data) != ESP_OK) return 0;
  return data[0];
}

namespace detail {

void touch_prepare_sleep(bool wake, float ratio) {
  if (!s_sens) return;
  constexpr size_t kRoof = static_cast<size_t>(logic::Zone::Roof);  // TOUCH1, the only wake pad
  std::optional<uint32_t> thresh;
  if (wake) {
    uint32_t bm[TOUCH_SAMPLE_CFG_NUM] = {};
    if (touch_channel_read_data(s_chan[kRoof], TOUCH_CHAN_DATA_TYPE_BENCHMARK, bm) == ESP_OK) {
      thresh = logic::touch_wake_threshold(bm[0], ratio);
    }
    if (thresh) {
      ESP_LOGI(TAG, "TOUCH1 wake: benchmark %u, threshold %u (ratio %.4f)", (unsigned)bm[0],
               (unsigned)*thresh, static_cast<double>(ratio));
    } else {
      ESP_LOGW(TAG, "TOUCH1 wake not armed: benchmark %u, ratio %.4f", (unsigned)bm[0],
               static_cast<double>(ratio));
    }
  }
  // The sleep config can only change with the controller disabled.
  ESP_ERROR_CHECK(touch_sensor_stop_continuous_scanning(s_sens));
  ESP_ERROR_CHECK(touch_sensor_disable(s_sens));
  if (!thresh) return;  // touch off in deep sleep: no scanning, no wake source
  // Deep sleep scans every channel still in the controller's scan mask. In IDF
  // v5.5, deep_slp_allow_pd only sets the sleep channel number in the HAL, and
  // the ext0 accel wake keeps RTC_PERIPH powered anyway, so TOUCH2/TOUCH4 would
  // keep scanning and add to the sleep current (V11-2/V11-3). Delete them so
  // only TOUCH1 is left in the mask. touch_init() is not re-run until the next
  // boot, which a deep-sleep wake always is.
  for (logic::Zone z : {logic::Zone::BackLeft, logic::Zone::BackRight}) {
    touch_channel_handle_t& chan = s_chan[static_cast<size_t>(z)];
    if (!chan) continue;
    ESP_ERROR_CHECK(touch_sensor_del_channel(chan));
    chan = nullptr;
  }
  // RTC_PERIPH may power down; only TOUCH1 keeps scanning and can wake the chip.
  // The driver also calls esp_sleep_enable_touchpad_wakeup().
  // Same fields as TOUCH_SENSOR_DEFAULT_DSLP_PD_CONFIG (which trips
  // -Wmissing-field-initializers in C++); deep_slp_sens_cfg stays null: the
  // awake sampling config is kept in sleep.
  touch_sleep_config_t slp_cfg = {};
  slp_cfg.slp_wakeup_lvl = TOUCH_DEEP_SLEEP_WAKEUP;
  slp_cfg.deep_slp_allow_pd = true;
  slp_cfg.deep_slp_chan = s_chan[kRoof];
  slp_cfg.deep_slp_thresh[0] = *thresh;
  ESP_ERROR_CHECK(touch_sensor_config_sleep_wakeup(s_sens, &slp_cfg));
  ESP_ERROR_CHECK(touch_sensor_enable(s_sens));
  ESP_ERROR_CHECK(touch_sensor_start_continuous_scanning(s_sens));
}

}  // namespace detail
}  // namespace hw
