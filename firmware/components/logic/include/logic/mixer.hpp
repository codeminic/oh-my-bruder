#pragma once
#include <cstddef>
#include <cstdint>

#include "logic/settings.hpp"

namespace logic {

struct Clip {
  const int16_t* data;
  size_t len;
};  // 22050 Hz mono, 16-bit signed

// Two layers: a looping bed (engine, beeper) and a one-shot (horn, siren, tones).
// While a one-shot is active (including a repeating one) the loop is ducked to 40 %.
//   out = sat16((loop * loop_gain * (oneshot ? 0.4 : 1) + oneshot) * volume)
// Clip data must outlive playback (clips live in flash).
class Mixer {
 public:
  void set_volume(float v);                  // clamped to [0, kMaxVolume]
  void play_loop(const Clip& c, float rate = 1.0f);  // restarts from sample 0
  void set_loop_rate(float rate);            // clamped to [0.5, 2.0]; linear interpolation
  void set_loop_gain(float g);               // clamped to [0, 1]; default 1
  void stop_loop();
  void play_oneshot(const Clip& c, bool repeat = false);  // replaces any current one-shot
  void stop_oneshot();
  bool oneshot_active() const { return shot_active_; }
  void render(int16_t* out, size_t n);       // mono

 private:
  float loop_sample();  // returns current interpolated sample and advances the phase

  float volume_ = kMaxVolume;
  float loop_gain_ = 1.0f;

  Clip loop_{nullptr, 0};
  bool loop_active_ = false;
  uint64_t loop_phase_ = 0;  // Q16.16 sample position
  uint32_t loop_step_ = 1u << 16;

  Clip shot_{nullptr, 0};
  bool shot_active_ = false;
  bool shot_repeat_ = false;
  size_t shot_pos_ = 0;
};

}  // namespace logic
