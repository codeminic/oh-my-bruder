#include "logic/battery.hpp"

#include <cmath>

namespace logic {

uint32_t vbat_mv_from_adc(uint32_t adc_mv, float divider_ratio) {
  return static_cast<uint32_t>(std::lround(static_cast<double>(adc_mv) * divider_ratio));
}

BatteryPolicy::BatteryPolicy(const Settings& s)
    : warn_mv_(s.battery_warn_mv), cut_mv_(s.battery_cut_mv) {}

BatteryLevel BatteryPolicy::classify_once(uint32_t vbat_mv) const {
  if (vbat_mv < cut_mv_) return BatteryLevel::Cut;
  if (vbat_mv < warn_mv_) return BatteryLevel::Low;
  return BatteryLevel::Ok;
}

BatteryLevel BatteryPolicy::on_reading(uint32_t vbat_mv) {
  auto streak = [](bool cond, uint8_t& n) {
    if (!cond) n = 0;
    else if (n < 255) ++n;
  };
  streak(vbat_mv < cut_mv_, below_cut_);
  streak(vbat_mv < warn_mv_, below_warn_);
  streak(vbat_mv >= warn_mv_ + kRecoveryMarginMv, recovered_);

  if (below_cut_ >= kStreak) {
    level_ = BatteryLevel::Cut;
  } else if (below_warn_ >= kStreak && level_ == BatteryLevel::Ok) {
    level_ = BatteryLevel::Low;
  } else if (recovered_ >= kStreak) {
    level_ = BatteryLevel::Ok;
  }
  return level_;
}

}  // namespace logic
