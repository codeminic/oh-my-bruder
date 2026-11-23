#include "logic/stored_settings.hpp"

#include "logic/touch_threshold.hpp"

namespace logic {

Settings apply_stored(Settings base, const StoredSettings& stored) {
  for (size_t z = 0; z < kNumZones; ++z) {
    if (!stored.threshold_bits[z]) continue;
    const std::optional<float> r = sanitize_threshold_ratio(threshold_from_bits(*stored.threshold_bits[z]));
    if (r) base.touch_threshold_ratio[z] = *r;
  }
  if (stored.touch_wake) base.touch_wake_enabled = *stored.touch_wake != 0;
  return clamp_to_limits(base);
}

}  // namespace logic
