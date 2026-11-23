#include "logic/mixer.hpp"

#include <algorithm>
#include <cmath>

namespace logic {

namespace {
constexpr float kDuck = 0.4f;
constexpr float kMinRate = 0.5f;
constexpr float kMaxRate = 2.0f;
constexpr uint32_t kOne = 1u << 16;

float clampf(float v, float lo, float hi) {
  if (!(v > lo)) return lo;  // also maps NaN to lo
  return v > hi ? hi : v;
}

uint32_t rate_to_step(float rate) {
  return static_cast<uint32_t>(std::lround(static_cast<double>(clampf(rate, kMinRate, kMaxRate)) * kOne));
}

int16_t sat16(float v) {
  if (v >= 32767.0f) return 32767;
  if (v <= -32768.0f) return -32768;
  return static_cast<int16_t>(v);  // truncates toward zero
}
}  // namespace

void Mixer::set_volume(float v) { volume_ = clampf(v, 0.0f, kMaxVolume); }

void Mixer::play_loop(const Clip& c, float rate) {
  loop_ = c;
  loop_active_ = c.data != nullptr && c.len > 0;
  loop_phase_ = 0;
  loop_step_ = rate_to_step(rate);
}

void Mixer::set_loop_rate(float rate) { loop_step_ = rate_to_step(rate); }

void Mixer::set_loop_gain(float g) { loop_gain_ = clampf(g, 0.0f, 1.0f); }

void Mixer::stop_loop() { loop_active_ = false; }

void Mixer::play_oneshot(const Clip& c, bool repeat) {
  shot_ = c;
  shot_active_ = c.data != nullptr && c.len > 0;
  shot_repeat_ = repeat;
  shot_pos_ = 0;
}

void Mixer::stop_oneshot() { shot_active_ = false; }

float Mixer::loop_sample() {
  const size_t i = static_cast<size_t>(loop_phase_ >> 16);
  const uint32_t frac = static_cast<uint32_t>(loop_phase_ & (kOne - 1));
  const float a = loop_.data[i];
  float s = a;
  if (frac != 0) {
    const size_t j = (i + 1 == loop_.len) ? 0 : i + 1;
    s = a + (static_cast<float>(loop_.data[j]) - a) * (static_cast<float>(frac) / static_cast<float>(kOne));
  }
  loop_phase_ += loop_step_;
  const uint64_t span = static_cast<uint64_t>(loop_.len) << 16;
  while (loop_phase_ >= span) loop_phase_ -= span;
  return s;
}

void Mixer::render(int16_t* out, size_t n) {
  for (size_t k = 0; k < n; ++k) {
    float loop = 0.0f;
    if (loop_active_) loop = loop_sample() * loop_gain_;
    float shot = 0.0f;
    if (shot_active_) {
      loop *= kDuck;
      shot = shot_.data[shot_pos_++];
      if (shot_pos_ >= shot_.len) {
        if (shot_repeat_) {
          shot_pos_ = 0;
        } else {
          shot_active_ = false;
        }
      }
    }
    out[k] = sat16((loop + shot) * volume_);
  }
}

}  // namespace logic
