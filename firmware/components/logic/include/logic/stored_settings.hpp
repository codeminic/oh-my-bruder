#pragma once
#include <cstdint>
#include <optional>

#include "logic/settings.hpp"

namespace logic {

// Ruling R4: namespace kNvsNamespace ("truck"), keys kThresholdKeys (thr0..thr2,
// u32 float bit patterns, see touch_threshold.hpp) and kTouchWakeKey (u8, 0 = off).
inline constexpr const char* kTouchWakeKey = "twake";

// What app_settings found in NVS; nullopt = key missing or unreadable.
struct StoredSettings {
  std::optional<uint32_t> threshold_bits[kNumZones];
  std::optional<uint8_t> touch_wake;
};

// base with the stored values applied, then clamp_to_limits. A threshold that
// sanitize_threshold_ratio rejects keeps the base value; touch_wake != 0 is on.
Settings apply_stored(Settings base, const StoredSettings& stored);

}  // namespace logic
