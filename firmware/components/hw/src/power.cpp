#include "driver/gpio.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "hw/hw.hpp"
#include "hw/pins.hpp"
#include "logic/battery.hpp"
#include "pin_routing.hpp"

namespace hw {
namespace {

const char* TAG = "hw.power";

constexpr adc_channel_t kVbatChannel = ADC_CHANNEL_5;  // GPIO6
constexpr adc_atten_t kVbatAtten = ADC_ATTEN_DB_12;
constexpr int kVbatSamples = 8;
constexpr uint32_t kRailSettleUs = 5000;
constexpr uint32_t kSenseSettleUs = 2000;

// Driven low and held before the rail goes off (they all go to parts on 3V3_SW).
constexpr gpio_num_t kHeldLow[] = {pins::kLedData, pins::kI2sBclk, pins::kI2sWs, pins::kI2sDout,
                                   pins::kAmpSd};

adc_oneshot_unit_handle_t s_adc = nullptr;
adc_cali_handle_t s_cali = nullptr;  // null if the chip has no calibration eFuse

void output_low(gpio_num_t pin) {
  const gpio_config_t cfg = {
      .pin_bit_mask = 1ULL << pin,
      .mode = GPIO_MODE_OUTPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  ESP_ERROR_CHECK(gpio_config(&cfg));  // also routes the pin back to plain GPIO
  ESP_ERROR_CHECK(gpio_set_level(pin, 0));
}

void input_no_pull(gpio_num_t pin) {
  const gpio_config_t cfg = {
      .pin_bit_mask = 1ULL << pin,
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  ESP_ERROR_CHECK(gpio_config(&cfg));
}

uint32_t adc_pin_mv() {
  int sum = 0;
  int raw_sum = 0;
  for (int i = 0; i < kVbatSamples; ++i) {
    int raw = 0;
    ESP_ERROR_CHECK(adc_oneshot_read(s_adc, kVbatChannel, &raw));
    raw_sum += raw;
    if (s_cali) {
      int mv = 0;
      ESP_ERROR_CHECK(adc_cali_raw_to_voltage(s_cali, raw, &mv));
      sum += mv;
    }
  }
  if (s_cali) return static_cast<uint32_t>((sum + kVbatSamples / 2) / kVbatSamples);
  // Uncalibrated fallback: 12 dB full scale is roughly 3100 mV at 4095.
  return static_cast<uint32_t>((raw_sum / kVbatSamples) * 3100 / 4095);
}

}  // namespace

void power_init() {
  output_low(pins::kRailEn);
  output_low(pins::kVbatSenseEn);

  const adc_oneshot_unit_init_cfg_t unit_cfg = {
      .unit_id = ADC_UNIT_1,
      .clk_src = ADC_RTC_CLK_SRC_DEFAULT,
      .ulp_mode = ADC_ULP_MODE_DISABLE,
  };
  ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &s_adc));
  const adc_oneshot_chan_cfg_t chan_cfg = {
      .atten = kVbatAtten,
      .bitwidth = ADC_BITWIDTH_DEFAULT,
  };
  ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, kVbatChannel, &chan_cfg));

  const adc_cali_curve_fitting_config_t cali_cfg = {
      .unit_id = ADC_UNIT_1,
      .chan = kVbatChannel,
      .atten = kVbatAtten,
      .bitwidth = ADC_BITWIDTH_DEFAULT,
  };
  if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali) != ESP_OK) {
    s_cali = nullptr;
    ESP_LOGW(TAG, "no ADC calibration eFuse; battery readings are approximate");
  }
}

void rails_set(bool on) {
  if (on) {
    ESP_ERROR_CHECK(gpio_set_level(pins::kRailEn, 1));
    esp_rom_delay_us(kRailSettleUs);
    // Hall pull-ups are on 3V3_SW: resync and re-enable only now that they are
    // powered, so the rising rail cannot look like Gray-code steps.
    detail::hall_attach_pins();
  } else {
    prepare_pins_for_rail_off();
    ESP_ERROR_CHECK(gpio_set_level(pins::kRailEn, 0));
  }
}

void prepare_pins_for_rail_off() {
  detail::audio_detach_pins();
  detail::led_detach_pins();
  detail::hall_detach_pins();
  for (gpio_num_t pin : kHeldLow) {
    output_low(pin);
    ESP_ERROR_CHECK(gpio_hold_en(pin));
  }
  input_no_pull(pins::kHallA);
  input_no_pull(pins::kHallB);
}

void release_pin_holds() {
  for (gpio_num_t pin : kHeldLow) ESP_ERROR_CHECK(gpio_hold_dis(pin));
  detail::led_attach_pins();
  detail::audio_attach_pins();
  // The hall interrupts stay off here; rails_set(true) re-enables them.
}

uint32_t read_vbat_mv(float divider_ratio) {
  ESP_ERROR_CHECK(gpio_set_level(pins::kVbatSenseEn, 1));
  esp_rom_delay_us(kSenseSettleUs);
  const uint32_t adc_mv = adc_pin_mv();
  ESP_ERROR_CHECK(gpio_set_level(pins::kVbatSenseEn, 0));
  return logic::vbat_mv_from_adc(adc_mv, divider_ratio);
}

}  // namespace hw
