#pragma once
#include <cstdint>

#include "logic/beacon.hpp"
#include "logic/mixer.hpp"

namespace hw {

// --- Power (power.cpp) ---
void power_init();                       // RAIL_EN and VBAT_SENSE_EN outputs, both low
void rails_set(bool on);                 // RAIL_EN; on: wait 5 ms; off: call prepare_pins_for_rail_off() first
// LED_DATA, I2S x3, AMP_SD low + gpio_hold_en; HALL_A/B input no-pull. LED and
// I2S are detached from their peripherals first so the pins really sit low.
void prepare_pins_for_rail_off();
// On wake, before rails_set(true). Drops the holds and reattaches LED_DATA and
// the I2S pins to their peripherals (if led_init/audio_init have run).
void release_pin_holds();
uint32_t read_vbat_mv(float divider_ratio);  // VBAT_SENSE_EN high, 2 ms, 8-sample average, EN low

// --- LEDs (led_out.cpp) ---
void led_init();                                          // RMT, SK6812, GRB order
void led_show(const logic::Rgb px[logic::kNumPixels]);    // no-op while the pin is detached

// --- Audio (audio_out.cpp) ---
// I2S std, 22050 Hz, 16-bit mono. A task pulls mixer.render(256) under audio_lock().
void audio_init(logic::Mixer& mixer);
void audio_set_amp(bool on);             // AMP_SD
// Guards the Mixer: every Mixer call outside the audio task must hold it.
// The audio task holds it for one 256-sample render. Valid after audio_init().
void audio_lock();
void audio_unlock();

}  // namespace hw
