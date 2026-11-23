#pragma once
#include <cstdint>
#include <optional>

#include "logic/battery.hpp"
#include "logic/beacon.hpp"
#include "logic/motion_tracker.hpp"
#include "logic/settings.hpp"

namespace logic {

enum class SoundId : uint8_t { Horn, EngineStart, EngineIdle, EngineDrive, Siren, Beeper, Sleepy };
enum class WakeReason : uint8_t { ColdBoot, Motion, Touch };
enum class LoopCmd : uint8_t { Keep, Idle, Drive, Stop };

// Commands for the hardware layer, drained by ToyController::tick. Within one
// tick the latest value of each field wins.
struct Commands {
  std::optional<SoundId> oneshot;  bool oneshot_repeat = false;  bool stop_oneshot = false;
  LoopCmd loop = LoopCmd::Keep;    float drive_rate = 1.0f;  float drive_gain = 1.0f;
  std::optional<BeaconMode> beacon;
  std::optional<bool> interior_on;
  bool rails_on = false;           // request 3V3_SW on (first tick after wake)
  bool sleep = false;              // hardware layer must enter deep sleep
};

enum class ToyState : uint8_t { Awake, LowBattery, FadingOut, Asleep };

class ToyController {
 public:
  explicit ToyController(const Settings& s);
  void on_wake(WakeReason r, BatteryLevel b, uint32_t now_ms);
  void on_tap(Zone z, uint32_t now_ms);
  void on_motion(const MotionState& m, uint32_t now_ms);   // called every tick with the latest state
  void on_pickup(uint32_t now_ms);
  void on_battery(BatteryLevel b, uint32_t now_ms);
  Commands tick(uint32_t now_ms);                          // drains pending commands
  // Bench aid (console `stay on|off`, RAM only). While on, every Awake tick
  // counts as activity and disarms the touch-wake guard, so the 90 s fade never
  // starts; a fade already running is cancelled. Turning it off restarts the
  // 90 s timeout from the last tick. Battery Cut and the LowBattery 5 s sleep
  // are not affected.
  void set_keep_awake(bool on) { keep_awake_ = on; }
  ToyState state() const;

 private:
  enum class Engine : uint8_t { Stopped, Starting, Idle, Drive };

  void emit_oneshot(SoundId s, bool repeat = false);
  void start_engine(uint32_t now_ms);
  void update_engine(uint32_t now_ms);
  void enter_drive();
  LoopCmd wanted_loop() const;
  void start_fade(uint32_t now_ms);
  void cancel_fade();
  void go_to_sleep();
  void note_activity(uint32_t t_ms);

  Settings settings_;  // kept so on_wake can rebuild from the same settings
  ToyState state_ = ToyState::Asleep;
  Commands pending_;
  bool keep_awake_ = false;

  uint32_t wake_ms_ = 0;
  uint32_t activity_ms_ = 0;  // latest of wake, last tap, last_motion_ms (90 s timer)
  bool guard_armed_ = false;  // Touch wake not yet confirmed by a tap, pick-up or motion
  uint32_t fade_ms_ = 0;
  bool siren_pending_ = false;
  uint32_t siren_ms_ = 0;

  MotionState motion_;
  uint32_t seen_motion_ms_ = 0;   // last_motion_ms already accounted for
  bool have_motion_ = false;
  bool beeper_playing_ = false;   // the current one-shot is the reverse beeper

  Engine engine_ = Engine::Stopped;
  uint32_t engine_start_ms_ = 0;
  uint32_t engine_ref_ms_ = 0;    // later of last motion and the start hand-off
  bool low_pending_ = false;      // in Drive, speed below threshold since low_since_ms_
  uint32_t low_since_ms_ = 0;
};

}  // namespace logic
