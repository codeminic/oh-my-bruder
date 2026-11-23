#pragma once
#include <cstdint>
#include <optional>

#include "logic/settings.hpp"

namespace logic {

// Persisted per-zone touch thresholds (ruling R4). The console writes them and
// app_settings reads them; both use these names and the bit-pattern codec.
inline constexpr const char* kNvsNamespace = "truck";
inline constexpr const char* kThresholdKeys[kNumZones] = {"thr0", "thr1", "thr2"};
inline constexpr float kMaxThresholdRatio = 0.5f;

// "0".."2" or "roof" | "left" | "right". Anything else (or null) is nullopt.
std::optional<Zone> parse_zone(const char* s);
const char* zone_name(Zone z);  // "roof" | "left" | "right"

// Valid ratios lie in (0, kMaxThresholdRatio]. Larger values are clamped down;
// zero, negative and NaN are rejected (nullopt).
std::optional<float> sanitize_threshold_ratio(float ratio);

// The float's IEEE-754 bit pattern, as stored with nvs_set_u32.
uint32_t threshold_to_bits(float ratio);
float threshold_from_bits(uint32_t bits);

// TOUCH1 deep-sleep wake threshold for esp_driver_touch_sens: relative to the
// benchmark (active when smooth - benchmark > threshold), so benchmark * ratio
// rounded to nearest, at least 1. nullopt (do not arm) if the benchmark is
// 0 or sanitize_threshold_ratio rejects the ratio; larger ratios are clamped.
std::optional<uint32_t> touch_wake_threshold(uint32_t benchmark, float ratio);

}  // namespace logic
