#include "logic/beacon.hpp"

#include <cmath>

#include "logic/settings.hpp"

namespace logic {

namespace {
constexpr uint32_t kPulseMs = 1000;
constexpr uint32_t kFadeMs = 2000;
constexpr uint32_t kInteriorFadeMs = 500;
constexpr double kHeadLevel = 0.70;
constexpr double kDimLevel = 0.30;
constexpr double kAmber[3] = {255, 100, 0};
constexpr double kWarm[3] = {255, 140, 40};

// Brightness by distance d behind the head (d = phase - pixel, mod 6): knots at
// head, 35 %, 12 %, 0, linear in between so the tail slides with the fractional
// phase. The pixel one ahead of the head (d in [5, 6)) ramps up to the head level
// as the tail fades, so the ring total stays at 0.70 + 0.35 + 0.12 = 1.17 at every
// phase. Without the ramp the total is a 7.2 Hz sawtooth (1.17 -> 0.47).
double tail_level(double d) {
  static constexpr double knots[4] = {kHeadLevel, 0.35, 0.12, 0.0};
  if (d >= 5.0) return kHeadLevel * (d - 5.0);
  if (d >= 3.0) return 0.0;
  const int i = static_cast<int>(d);
  return knots[i] + (knots[i + 1] - knots[i]) * (d - i);
}

uint8_t channel(double base, double level, double cap) {
  if (level > 1.0) level = 1.0;
  if (level < 0.0) level = 0.0;
  return static_cast<uint8_t>(std::floor(base * level * cap));
}

// NaN and negatives become 0; anything above the compile-time maximum is clamped.
float clamp_cap(float v, float max) { return v > 0.0f ? (v < max ? v : max) : 0.0f; }
}  // namespace

BeaconRenderer::BeaconRenderer(float beacon_cap, float interior_cap)
    : beacon_cap_(clamp_cap(beacon_cap, kMaxBeaconBrightness)),
      interior_cap_(clamp_cap(interior_cap, kMaxInteriorBrightness)) {}

bool BeaconRenderer::fading(uint32_t now_ms) const {
  return mode_ == BeaconMode::FadeOut && (now_ms - mode_t0_) < kFadeMs;
}

BeaconMode BeaconRenderer::mode(uint32_t now_ms) const {
  switch (mode_) {
    case BeaconMode::Pulse:
      return (now_ms - mode_t0_) < kPulseMs ? BeaconMode::Pulse : BeaconMode::Rotate;
    case BeaconMode::FadeOut:
      return fading(now_ms) ? BeaconMode::FadeOut : BeaconMode::Off;
    default:
      return mode_;
  }
}

double BeaconRenderer::interior_level(uint32_t now_ms) const {
  const uint32_t e = now_ms - interior_t0_;
  if (e >= kInteriorFadeMs) return interior_to_;
  return interior_from_ + (interior_to_ - interior_from_) * (static_cast<double>(e) / kInteriorFadeMs);
}

void BeaconRenderer::settle(uint32_t now_ms) {
  if (mode_ == BeaconMode::FadeOut && !fading(now_ms)) {
    mode_ = BeaconMode::Off;
    interior_from_ = interior_to_ = 0.0;  // the fade took the interior to zero
  }
}

void BeaconRenderer::set_mode(BeaconMode m, uint32_t now_ms) {
  settle(now_ms);
  if (m == BeaconMode::FadeOut) {
    if (mode_ == BeaconMode::FadeOut) return;  // already fading
    fade_base_ = mode(now_ms);                 // resolves an expired Pulse to Rotate
    fade_interior_ = interior_level(now_ms);
  }
  mode_ = m;
  mode_t0_ = now_ms;
}

void BeaconRenderer::set_interior(bool on, uint32_t now_ms) {
  settle(now_ms);
  const double target = on ? 1.0 : 0.0;
  if (target == interior_to_) return;
  interior_from_ = interior_level(now_ms);
  interior_to_ = target;
  interior_t0_ = now_ms;
}

void BeaconRenderer::ring(BeaconMode m, uint32_t now_ms, double scale, Rgb* out) const {
  double level[kRingPixels] = {};
  switch (m) {
    case BeaconMode::Rotate:
    case BeaconMode::Pulse: {
      // phase = now_ms * 1.2 / 1000 * 6 = now_ms * 0.0072 pixels, in exact integer units of 1/10000 px
      const double phase = static_cast<double>((static_cast<uint64_t>(now_ms) * 72u) % (kRingPixels * 10000u)) / 10000.0;
      // Pulse is the same rotation with the head at 100 % of the cap.
      const double gain = (m == BeaconMode::Pulse ? 1.0 / kHeadLevel : 1.0) * scale;
      for (size_t k = 0; k < kRingPixels; ++k) {
        double d = std::fmod(phase - static_cast<double>(k), static_cast<double>(kRingPixels));
        if (d < 0) d += kRingPixels;
        level[k] = tail_level(d) * gain;
      }
      break;
    }
    case BeaconMode::FastFlash: {
      const bool on = (static_cast<uint64_t>(now_ms) * 3u) % 1000u < 500u;  // 3 Hz, 50 % duty
      for (double& l : level) l = on ? scale : 0.0;
      break;
    }
    case BeaconMode::Dim:
      for (double& l : level) l = kDimLevel * scale;
      break;
    default:  // Off, FadeOut (never a base)
      break;
  }
  for (size_t k = 0; k < kRingPixels; ++k) {
    out[k] = Rgb{channel(kAmber[0], level[k], beacon_cap_), channel(kAmber[1], level[k], beacon_cap_),
                 channel(kAmber[2], level[k], beacon_cap_)};
  }
}

void BeaconRenderer::render(uint32_t now_ms, Rgb out[kNumPixels]) {
  settle(now_ms);
  double interior;
  if (mode_ == BeaconMode::FadeOut) {
    const double scale = 1.0 - static_cast<double>(now_ms - mode_t0_) / kFadeMs;
    ring(fade_base_, now_ms, scale, out);
    interior = fade_interior_ * scale;
  } else {
    ring(mode(now_ms), now_ms, 1.0, out);
    interior = interior_level(now_ms);
  }
  out[kRingPixels] = Rgb{channel(kWarm[0], interior, interior_cap_), channel(kWarm[1], interior, interior_cap_),
                         channel(kWarm[2], interior, interior_cap_)};
}

}  // namespace logic
