#pragma once
#include <cstddef>
#include <cstdint>

namespace logic {

enum class Zone : uint8_t { Roof = 0, BackLeft = 1, BackRight = 2 };
constexpr size_t kNumZones = 3;
constexpr float kMaxVolume = 0.5f;  // compile-time ceiling, tuned in v0 bench test
constexpr float kMaxBeaconBrightness = 0.25f;
constexpr float kMaxInteriorBrightness = 0.10f;

struct Settings {
  float volume = kMaxVolume;  // 0..kMaxVolume
  float beacon_brightness = kMaxBeaconBrightness;
  float interior_brightness = kMaxInteriorBrightness;
  float touch_threshold_ratio[kNumZones] = {0.015f, 0.015f, 0.015f};
  uint32_t battery_warn_mv = 3300;
  uint32_t battery_cut_mv = 3000;
  float vbat_divider_ratio = 2.0f;  // 100k/100k
  bool hall_fitted = true;
  bool hall_invert = false;           // flips forward/back
  bool touch_wake_enabled = false;    // set true only if the v0 sleep-current gate passes
  float drive_threshold_hz = 8.0f;    // quadrature steps per second (Ruling R13: 2 steps per 250 ms window)
};

// Clamps the brightness/volume caps to their k* maxima and to >= 0.
Settings clamp_to_limits(Settings s);

}  // namespace logic
