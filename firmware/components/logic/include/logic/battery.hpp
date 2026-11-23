#pragma once
#include <cstdint>

#include "logic/settings.hpp"

namespace logic {

enum class BatteryLevel : uint8_t { Ok, Low, Cut };

// Converts the ADC pin voltage (mV) to battery voltage (mV), rounded to nearest.
uint32_t vbat_mv_from_adc(uint32_t adc_mv, float divider_ratio);

// Debounced battery level. Gets worse after 3 consecutive readings below the
// threshold; returns to Ok after 3 consecutive readings >= warn + 100 mV.
class BatteryPolicy {
 public:
  explicit BatteryPolicy(const Settings& s);
  BatteryLevel on_reading(uint32_t vbat_mv);
  BatteryLevel level() const { return level_; }
  // Unfiltered classification, for the single reading on wake.
  BatteryLevel classify_once(uint32_t vbat_mv) const;

 private:
  static constexpr uint8_t kStreak = 3;
  static constexpr uint32_t kRecoveryMarginMv = 100;

  uint32_t warn_mv_;
  uint32_t cut_mv_;
  BatteryLevel level_ = BatteryLevel::Ok;
  uint8_t below_warn_ = 0;
  uint8_t below_cut_ = 0;
  uint8_t recovered_ = 0;
};

}  // namespace logic
