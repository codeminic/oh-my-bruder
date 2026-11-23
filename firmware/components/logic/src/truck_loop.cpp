#include "logic/truck_loop.hpp"

namespace logic {

namespace {
// A standstill reference must look like gravity. A failed accel read returns
// {0,0,0}, which would leave TiltMonitor blind and give AccelDirection a
// permanent x impulse on any slope.
bool plausible_gravity(Vec3 a) {
  const float n2 = a.x * a.x + a.y * a.y + a.z * a.z;
  return n2 > 0.5f * 0.5f && n2 < 1.5f * 1.5f;
}
}  // namespace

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
  accel_ref_pending_ = true;
  take_accel_reference(in.accel);
  picked_up_ = false;
  battery_ms_ = now_ms;
}

bool TruckLoop::take_accel_reference(Vec3 a) {
  if (!accel_ref_pending_ || !plausible_gravity(a)) return false;
  tilt_.set_reference(a);
  accel_dir_.set_reference(a);
  accel_ref_pending_ = false;
  return true;
}

bool TruckLoop::battery_due(uint32_t now_ms) const { return now_ms - battery_ms_ >= kBatteryPeriodMs; }

Commands TruckLoop::tick(const TickInputs& in, uint32_t now_ms) {
  for (size_t z = 0; z < kNumZones; ++z) {
    if (taps_[z].update(now_ms, in.touch_raw[z])) ctrl_.on_tap(static_cast<Zone>(z), now_ms);
  }

  // While the reference is pending, the first plausible sample becomes it; that
  // tick and every tick before it skip the accel-based checks.
  const bool accel_ok = !accel_ref_pending_;
  take_accel_reference(in.accel);

  if (!hall_fitted_ && accel_ok) {
    const int8_t step = accel_dir_.update(in.accel, now_ms);
    if (step != 0) tracker_.on_step(step, now_ms);
  }
  ctrl_.on_motion(tracker_.state(now_ms), now_ms);

  if (accel_ok) {
    const bool picked = tilt_.picked_up(in.accel);
    if (picked && !picked_up_) ctrl_.on_pickup(now_ms);
    picked_up_ = picked;
  }

  if (in.vbat_mv) {
    ctrl_.on_battery(battery_.on_reading(*in.vbat_mv), now_ms);
    battery_ms_ = now_ms;
  }

  return ctrl_.tick(now_ms);
}

}  // namespace logic
