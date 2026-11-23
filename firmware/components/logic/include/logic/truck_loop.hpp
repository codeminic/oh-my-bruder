#pragma once
#include <cstdint>
#include <optional>

#include "logic/battery.hpp"
#include "logic/motion_tracker.hpp"
#include "logic/settings.hpp"
#include "logic/tap_detector.hpp"
#include "logic/tilt.hpp"
#include "logic/toy_controller.hpp"

namespace logic {

struct BootInputs {
  WakeReason reason;
  uint32_t vbat_mv;                  // the single reading on wake
  uint32_t touch_raw[kNumZones];     // indexed by Zone
  Vec3 accel;                        // standstill gravity reference
};

struct TickInputs {
  uint32_t touch_raw[kNumZones];
  Vec3 accel;
  std::optional<uint32_t> vbat_mv;   // present when battery_due() said so
};

// The sensor fan-in of the main loop: owns the tap detectors, the tilt and
// accel-direction monitors, the battery policy, the wheel MotionTracker and the
// ToyController, and feeds them in the plan's order each 10 ms tick.
class TruckLoop {
 public:
  static constexpr uint32_t kBatteryPeriodMs = 60000;

  explicit TruckLoop(const Settings& s);

  // classify_once(vbat) -> on_wake; taps reset to the current raw values;
  // tilt and accel-direction references set from in.accel if it looks like
  // gravity (0.5 g < |a| < 1.5 g), otherwise from the first tick sample that
  // does. The next tick() drains on_wake.
  void boot(const BootInputs& in, uint32_t now_ms);

  // With hall_fitted, hw::hall_poll feeds this tracker before each tick (it is
  // the only consumer of hall edges in the main loop). Without, tick() feeds it
  // from AccelDirection.
  MotionTracker& tracker() { return tracker_; }

  // True when 60 s have passed since the boot reading or the last tick reading.
  bool battery_due(uint32_t now_ms) const;

  // 1. taps -> on_tap, 2. motion (AccelDirection steps if !hall_fitted) ->
  // on_motion, 3. tilt rising edge -> on_pickup, 4. vbat -> BatteryPolicy ->
  // on_battery, 5. controller tick.
  Commands tick(const TickInputs& in, uint32_t now_ms);

  ToyState state() const { return ctrl_.state(); }
  void set_keep_awake(bool on) { ctrl_.set_keep_awake(on); }  // see ToyController

 private:
  bool take_accel_reference(Vec3 a);  // only while pending and |a| plausible

  bool hall_fitted_;
  TapDetector taps_[kNumZones];
  TiltMonitor tilt_;
  AccelDirection accel_dir_;
  BatteryPolicy battery_;
  MotionTracker tracker_;
  ToyController ctrl_;
  bool accel_ref_pending_ = true;
  bool picked_up_ = false;
  uint32_t battery_ms_ = 0;
};

}  // namespace logic
