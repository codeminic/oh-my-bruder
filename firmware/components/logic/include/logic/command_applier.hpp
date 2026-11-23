#pragma once
#include <cstdint>

#include "logic/beacon.hpp"
#include "logic/toy_controller.hpp"

namespace logic {

// The audio side of Commands. The hardware adapter maps SoundId to a clip and
// takes the audio lock around each call.
class MixerPort {
 public:
  virtual ~MixerPort() = default;
  virtual void play_oneshot(SoundId s, bool repeat) = 0;
  virtual void stop_oneshot() = 0;
  virtual void play_loop(SoundId s) = 0;  // restarts the clip
  virtual void stop_loop() = 0;
  virtual void set_loop_rate(float rate) = 0;
  virtual void set_loop_gain(float gain) = 0;
};

// The LED side of Commands. The hardware adapter takes the beacon lock.
class BeaconPort {
 public:
  virtual ~BeaconPort() = default;
  virtual void set_mode(BeaconMode m, uint32_t now_ms) = 0;
  virtual void set_interior(bool on, uint32_t now_ms) = 0;
};

// Turns one tick's Commands into mixer and beacon calls (rails_on and sleep
// stay with the caller: they need ordering against the hardware).
//  - stop_oneshot, then oneshot (with its repeat flag).
//  - loop is acted on only when it is not Keep (ruling R7): Idle/Drive call
//    play_loop(EngineIdle/EngineDrive), Stop calls stop_loop.
//  - While a loop runs, set_loop_rate(drive_rate) and set_loop_gain(drive_gain)
//    every tick, including the tick that started it.
//  - beacon -> set_mode, interior_on -> set_interior.
class CommandApplier {
 public:
  void apply(const Commands& c, uint32_t now_ms, MixerPort& mixer, BeaconPort& beacon);
  bool loop_running() const { return loop_running_; }

 private:
  bool loop_running_ = false;
};

}  // namespace logic
