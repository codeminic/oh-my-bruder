#include "logic/settings.hpp"

namespace logic {

namespace {
float clamp(float v, float max) {
  if (!(v > 0.0f)) return 0.0f;  // also maps NaN to 0
  return v > max ? max : v;
}
}  // namespace

Settings clamp_to_limits(Settings s) {
  s.volume = clamp(s.volume, kMaxVolume);
  s.beacon_brightness = clamp(s.beacon_brightness, kMaxBeaconBrightness);
  s.interior_brightness = clamp(s.interior_brightness, kMaxInteriorBrightness);
  return s;
}

}  // namespace logic
