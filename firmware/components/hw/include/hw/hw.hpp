#pragma once
#include <cstdint>

#include "logic/beacon.hpp"
#include "logic/mixer.hpp"
#include "logic/motion_tracker.hpp"
#include "logic/settings.hpp"
#include "logic/tilt.hpp"
#include "logic/toy_controller.hpp"

namespace hw {

// --- Power (power.cpp) ---
// Power-up order (boot and console `rail on`): release_pin_holds() -> rails_set(true)
// -> audio_set_amp(true). No clock reaches a 3V3_SW part before its rail is up.
void power_init();                       // RAIL_EN and VBAT_SENSE_EN outputs, both low
// RAIL_EN. on: wait 5 ms, then (if they were detached by a rail-off) resync the
// hall decoder and re-enable the hall interrupts, then route LED_DATA to the RMT
// and the I2S pins to I2S (if led_init/audio_init have run). off:
// prepare_pins_for_rail_off() first.
void rails_set(bool on);
// AMP_SD low first (so the amp is shut down before its clocks stop), then LED
// and I2S detached from their peripherals, then LED_DATA, I2S x3, AMP_SD driven
// low + gpio_hold_en; HALL_A/B input no-pull.
void prepare_pins_for_rail_off();
// Before rails_set(true), on boot and after a rail-off. Drops every hold that
// prepare_pins_for_rail_off() or enter_deep_sleep() set (RTC pins keep theirs
// through deep sleep), with the 3V3_SW pins re-driven low as plain GPIO first.
// It routes nothing to a peripheral: rails_set(true) does that. A no-op while
// nothing is held (e.g. a second `rail on`).
void release_pin_holds();
// VBAT_SENSE_EN high, 2 ms, 8-sample average, EN low. Mutex-guarded: the main
// loop and the console `vbat` command may call it at the same time.
uint32_t read_vbat_mv(float divider_ratio);

// --- Sleep (sleep.cpp) ---
// esp_sleep wake-up cause: ext0 -> Motion, touchpad -> Touch, else ColdBoot.
logic::WakeReason wake_reason();
// audio_set_amp(false); rails_set(false) (prepare_pins_for_rail_off included);
// RAIL_EN, VBAT_SENSE_EN low + held, HALL_A/B held as inputs; touch: TOUCH1
// armed as the only deep-sleep wake channel with threshold benchmark *
// touch_wake_ratio if touch_wake (TOUCH2/TOUCH4 deleted so they do not scan in
// sleep), otherwise touch scanning stopped; accel_clear_int(); I2C SDA/SCL
// parked as held inputs (external pull-ups to always-on 3V3); GPIO5 RTC
// pull-down on (no floating ext0 if the accel is missing); ext0 on GPIO5 level
// high; gpio_deep_sleep_hold_en();
// esp_deep_sleep_start().
[[noreturn]] void enter_deep_sleep(bool touch_wake, float touch_wake_ratio);

// --- LEDs (led_out.cpp) ---
// RMT, SK6812, GRB order. The strip is created by rails_set(true), not here.
void led_init();
void led_show(const logic::Rgb px[logic::kNumPixels]);    // no-op while the pin is detached

// --- Audio (audio_out.cpp) ---
// I2S std, 22050 Hz, 16-bit mono. A task pulls mixer.render(256) under audio_lock().
// The channel is set up with no pins and left disabled: rails_set(true) routes
// the pins and starts the clocks, so none toggle into the unpowered amp.
void audio_init(logic::Mixer& mixer);
void audio_set_amp(bool on);             // AMP_SD
// Guards the Mixer: every Mixer call outside the audio task must hold it.
// The audio task holds it for one 256-sample render. Valid after audio_init().
void audio_lock();
void audio_unlock();

// --- Touch (touch_in.cpp) ---
// esp_driver_touch_sens (the v5.5 driver; its sleep config can keep TOUCH1 alone
// as a deep-sleep wake channel). TOUCH1, TOUCH2, TOUCH4; hardware-timer (FSM)
// continuous scanning.
void touch_init();
// Despite the name: the driver's SMOOTH (IIR-filtered) data, not its RAW
// channel value. Rises when touched.
uint32_t touch_read_raw(logic::Zone z);

// --- Accelerometer (accel_lis2dw12.cpp) ---
// LIS2DW12 at 0x19 on i2c_master (GPIO8/9, 400 kHz): ODR 12.5 Hz low-power,
// FS +-2 g, wake-up threshold 2 LSB (62.5 mg), INT1 = wake-up, latched.
// ACCEL_INT (GPIO5) is configured as an input with no pull while awake
// (enter_deep_sleep adds an RTC pull-down). Waits up to ~200 ms for the first
// sample (STATUS DRDY) and logs a warning on timeout or a stuck SOFT_RESET.
void accel_init();
logic::Vec3 accel_read();   // in g; (0, 0, 0) if the sensor does not answer
void accel_clear_int();     // reads ALL_INT_SRC, which releases the latched INT1
bool accel_int_pending();   // ACCEL_INT level (high = latched wake-up event)

// --- Hall inputs (hall_in.cpp) ---
// Any-edge IRAM ISR on HALL_A/HALL_B (no internal pulls) that only records
// {a, b, now_ms} in a ring. hall_poll() drains the ring in task context through
// a QuadratureDecoder into tracker.on_step(). Ordering contract: rail-off
// disables the hall interrupts (prepare_pins_for_rail_off); they come back only
// in rails_set(true), after the rail has settled, with a fresh decoder resync.
// hall_init() must run with the rail on. Call hall_poll() from one task at
// a time; it is mutex-guarded so the console and the main loop cannot race.
void hall_init(bool invert);
void hall_poll(logic::MotionTracker& tracker);
uint32_t hall_overflows();  // edges dropped because the ring was full

}  // namespace hw
