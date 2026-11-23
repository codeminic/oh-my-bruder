#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "hw/hw.hpp"
#include "hw/pins.hpp"
#include "logic/wake.hpp"
#include "pin_routing.hpp"

namespace hw {
namespace {

const char* TAG = "hw.sleep";

logic::WakeSource wake_source() {
  switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_EXT0: return logic::WakeSource::Ext0;
    case ESP_SLEEP_WAKEUP_TOUCHPAD: return logic::WakeSource::Touchpad;
    default: return logic::WakeSource::Other;
  }
}

}  // namespace

logic::WakeReason wake_reason() { return logic::wake_reason_from(wake_source()); }

void enter_deep_sleep(bool touch_wake, float touch_wake_ratio) {
  ESP_LOGI(TAG, "deep sleep (touch wake %s)", touch_wake ? "on" : "off");
  audio_set_amp(false);
  // prepare_pins_for_rail_off(): AMP_SD low, I2S/LED detached, 3V3_SW pins low + held.
  rails_set(false);
  detail::power_hold_for_sleep();  // RAIL_EN, VBAT_SENSE_EN low + held; hall inputs held
  detail::touch_prepare_sleep(touch_wake, touch_wake_ratio);

  // Carry-over 6: release the latched INT1 right before arming ext0, or a
  // still-high ACCEL_INT wakes the chip at once. Then park the bus.
  accel_clear_int();
  detail::accel_park_bus_pins();
  // INT1 is push-pull, but a missing or disconnected accelerometer would leave
  // the ext0 pin floating and wake the chip at random. A weak RTC pull-down
  // keeps it low; a driven INT1 overrides it.
  ESP_ERROR_CHECK(rtc_gpio_pullup_dis(pins::kAccelInt));
  ESP_ERROR_CHECK(rtc_gpio_pulldown_en(pins::kAccelInt));
  ESP_ERROR_CHECK(esp_sleep_enable_ext0_wakeup(pins::kAccelInt, 1));

  gpio_deep_sleep_hold_en();  // digital pads (GPIO39-42) keep their gpio_hold_en state
  esp_deep_sleep_start();
}

}  // namespace hw
