#pragma once

// Internal to hw: hand a peripheral's pins back to plain GPIO before the rail
// goes off, and route them to the peripheral again after the holds drop.
// Each is a no-op if the peripheral was never initialised.
namespace hw::detail {

void led_detach_pins();   // deletes the strip; led_show is a no-op until attach
void led_attach_pins();   // recreates the strip on LED_DATA
void audio_detach_pins(); // stops the I2S channel; the audio task waits
void audio_attach_pins(); // reroutes the I2S pins and restarts the channel
void hall_detach_pins();  // disables the hall pin interrupts (pull-ups lose power)
// Resyncs the decoder to the pin levels and re-enables the interrupts. Called by
// rails_set(true) after the settle delay; a no-op unless detached first.
void hall_attach_pins();

}  // namespace hw::detail
