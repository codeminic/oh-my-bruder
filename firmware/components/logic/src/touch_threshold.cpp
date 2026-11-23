#include "logic/touch_threshold.hpp"

#include <cmath>
#include <cstring>

namespace logic {

namespace {
struct ZoneName {
  const char* index;
  const char* name;
  Zone zone;
};
constexpr ZoneName kZoneNames[kNumZones] = {
    {"0", "roof", Zone::Roof},
    {"1", "left", Zone::BackLeft},
    {"2", "right", Zone::BackRight},
};
}  // namespace

std::optional<Zone> parse_zone(const char* s) {
  if (!s) return std::nullopt;
  for (const ZoneName& z : kZoneNames) {
    if (std::strcmp(s, z.index) == 0 || std::strcmp(s, z.name) == 0) return z.zone;
  }
  return std::nullopt;
}

const char* zone_name(Zone z) { return kZoneNames[static_cast<size_t>(z)].name; }

std::optional<float> sanitize_threshold_ratio(float ratio) {
  if (!(ratio > 0.0f)) return std::nullopt;  // also rejects NaN
  return ratio > kMaxThresholdRatio ? kMaxThresholdRatio : ratio;
}

uint32_t threshold_to_bits(float ratio) {
  static_assert(sizeof(float) == sizeof(uint32_t), "float must be 32-bit");
  uint32_t bits = 0;
  std::memcpy(&bits, &ratio, sizeof bits);
  return bits;
}

float threshold_from_bits(uint32_t bits) {
  float ratio = 0.0f;
  std::memcpy(&ratio, &bits, sizeof ratio);
  return ratio;
}

std::optional<uint32_t> touch_wake_threshold(uint32_t benchmark, float ratio) {
  const std::optional<float> r = sanitize_threshold_ratio(ratio);
  if (benchmark == 0 || !r) return std::nullopt;
  const long t = std::lround(static_cast<double>(benchmark) * static_cast<double>(*r));
  return t < 1 ? 1u : static_cast<uint32_t>(t);
}

}  // namespace logic
