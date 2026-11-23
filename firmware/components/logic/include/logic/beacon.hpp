#pragma once
#include <cstddef>
#include <cstdint>

namespace logic {

constexpr size_t kRingPixels = 6;
constexpr size_t kNumPixels = 7;  // index 6 = interior

struct Rgb {
  uint8_t r, g, b;
};

enum class BeaconMode : uint8_t { Off, Rotate, FastFlash, Pulse, Dim, FadeOut };

// Renders the LED chain (6 ring pixels, then 1 interior). Every channel is
// floor(base component * level * cap) with level <= 1, so the caps are hard limits.
// The constructor clamps the caps to [0, kMaxBeaconBrightness] and
// [0, kMaxInteriorBrightness]; NaN becomes 0.
class BeaconRenderer {
 public:
  BeaconRenderer(float beacon_cap, float interior_cap);

  // Pulse lasts 1 s then reverts to Rotate; FadeOut lasts 2 s then Off.
  // FadeOut scales whatever the ring and interior show at that moment to 0
  // (the ring keeps rotating/flashing meanwhile). Setting FadeOut while one is
  // already running has no effect. Interior requests made during a fade are
  // recorded and take effect if another set_mode cancels the fade; a fade that
  // completes discards them (everything ends dark).
  void set_mode(BeaconMode m, uint32_t now_ms);
  void set_interior(bool on, uint32_t now_ms);  // 500 ms linear fade either way
  BeaconMode mode(uint32_t now_ms) const;
  void render(uint32_t now_ms, Rgb out[kNumPixels]);

 private:
  bool fading(uint32_t now_ms) const;
  double interior_level(uint32_t now_ms) const;
  void settle(uint32_t now_ms);  // commits an expired FadeOut
  void ring(BeaconMode m, uint32_t now_ms, double scale, Rgb* out) const;

  float beacon_cap_;
  float interior_cap_;

  BeaconMode mode_ = BeaconMode::Off;  // Off, Rotate, FastFlash, Pulse, Dim or FadeOut
  uint32_t mode_t0_ = 0;
  BeaconMode fade_base_ = BeaconMode::Off;  // what the ring shows while fading
  double fade_interior_ = 0.0;              // interior level when the fade began

  double interior_from_ = 0.0;
  double interior_to_ = 0.0;
  uint32_t interior_t0_ = 0;
};

}  // namespace logic
