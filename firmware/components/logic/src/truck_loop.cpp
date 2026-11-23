#include "logic/truck_loop.hpp"

namespace logic {

TruckLoop::TruckLoop(const Settings& s)
    : hall_fitted_(s.hall_fitted),
      taps_{TapDetector(TapConfig{s.touch_threshold_ratio[0]}),
            TapDetector(TapConfig{s.touch_threshold_ratio[1]}),
            TapDetector(TapConfig{s.touch_threshold_ratio[2]})},
      battery_(s),
      ctrl_(s) {}

void TruckLoop::boot(const BootInputs& in, uint32_t now_ms) {
  ctrl_.on_wake(in.reason, battery_.classify_once(in.vbat_mv), now_ms);
  for (size_t z = 0; z < kNumZones; ++z) taps_[z].reset(in.touch_raw[z]);
  tilt_.set_reference(in.accel);
  accel_dir_.set_reference(in.accel);
  picked_up_ = false;
  battery_ms_ = now_ms;
}

bool TruckLoop::battery_due(uint32_t now_ms) const { return now_ms - battery_ms_ >= kBatteryPeriodMs; }

Commands TruckLoop::tick(const TickInputs& in, uint32_t now_ms) {
  for (size_t z = 0; z < kNumZones; ++z) {
    if (taps_[z].update(now_ms, in.touch_raw[z])) ctrl_.on_tap(static_cast<Zone>(z), now_ms);
  }

  if (!hall_fitted_) {
    const int8_t step = accel_dir_.update(in.accel, now_ms);
    if (step != 0) tracker_.on_step(step, now_ms);
  }
  ctrl_.on_motion(tracker_.state(now_ms), now_ms);

  const bool picked = tilt_.picked_up(in.accel);
  if (picked && !picked_up_) ctrl_.on_pickup(now_ms);
  picked_up_ = picked;

  if (in.vbat_mv) {
    ctrl_.on_battery(battery_.on_reading(*in.vbat_mv), now_ms);
    battery_ms_ = now_ms;
  }

  return ctrl_.tick(now_ms);
}

}  // namespace logic
