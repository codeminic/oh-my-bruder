#include <gtest/gtest.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "logic/toy_controller.hpp"

using logic::BatteryLevel;
using logic::BeaconMode;
using logic::Commands;
using logic::Direction;
using logic::LoopCmd;
using logic::MotionState;
using logic::MotionTracker;
using logic::Settings;
using logic::SoundId;
using logic::ToyController;
using logic::ToyState;
using logic::WakeReason;
using logic::Zone;

namespace {

struct Tick {
  uint32_t t;
  Commands c;
};
using MotionFn = std::function<MotionState(uint32_t)>;

// Ticks from `from` (inclusive) to `to` (exclusive). If `motion` is given, on_motion
// is called with its state before each tick, as the hardware loop does.
std::vector<Tick> run(ToyController& ctrl, uint32_t from, uint32_t to, uint32_t step = 10,
                      const MotionFn& motion = nullptr) {
  std::vector<Tick> out;
  for (uint32_t t = from; t < to; t += step) {
    if (motion) ctrl.on_motion(motion(t), t);
    out.push_back({t, ctrl.tick(t)});
  }
  return out;
}

std::optional<uint32_t> first(const std::vector<Tick>& ticks, const std::function<bool(const Commands&)>& pred) {
  for (const auto& k : ticks)
    if (pred(k.c)) return k.t;
  return std::nullopt;
}

int count(const std::vector<Tick>& ticks, const std::function<bool(const Commands&)>& pred) {
  int n = 0;
  for (const auto& k : ticks)
    if (pred(k.c)) ++n;
  return n;
}

const Commands* at(const std::vector<Tick>& ticks, uint32_t t) {
  for (const auto& k : ticks)
    if (k.t == t) return &k.c;
  return nullptr;
}

auto sound(SoundId s) {
  return [s](const Commands& c) { return c.oneshot == s; };
}
auto loop_is(LoopCmd l) {
  return [l](const Commands& c) { return c.loop == l; };
}
auto beacon_is(BeaconMode m) {
  return [m](const Commands& c) { return c.beacon == m; };
}
bool any_oneshot(const Commands& c) { return c.oneshot.has_value(); }
bool any_loop(const Commands& c) { return c.loop != LoopCmd::Keep; }
bool sleeps(const Commands& c) { return c.sleep; }

bool empty(const Commands& c) {
  return !c.oneshot && !c.oneshot_repeat && !c.stop_oneshot && c.loop == LoopCmd::Keep &&
         c.drive_rate == 1.0f && c.drive_gain == 1.0f && !c.beacon && !c.interior_on && !c.rails_on && !c.sleep;
}

MotionState moving(Direction d, float sps, uint32_t t, bool reversing = false) {
  MotionState m;
  m.direction = d;
  m.steps_per_s = sps;
  m.reversing = reversing;
  m.last_motion_ms = t;
  return m;
}
MotionState stopped(uint32_t last_motion_ms) {
  MotionState m;
  m.last_motion_ms = last_motion_ms;
  return m;
}

ToyController awake(WakeReason r = WakeReason::Motion) {
  ToyController c{Settings{}};
  c.on_wake(r, BatteryLevel::Ok, 0);
  c.tick(0);
  return c;
}

}  // namespace

// ---- Brief tests ----

TEST(ToyController, CutBatteryOnWakeSleepsImmediately) {
  ToyController c{Settings{}};
  c.on_wake(WakeReason::Motion, BatteryLevel::Cut, 0);
  Commands k = c.tick(10);
  EXPECT_TRUE(k.sleep);
  EXPECT_FALSE(k.rails_on);
  EXPECT_FALSE(k.oneshot);
  EXPECT_FALSE(k.beacon);
  EXPECT_FALSE(k.interior_on);
  EXPECT_EQ(k.loop, LoopCmd::Keep);
  EXPECT_EQ(c.state(), ToyState::Asleep);
}

TEST(ToyController, LowBatteryOnWakeIsSleepyThenSleepsAfter5s) {
  ToyController c{Settings{}};
  c.on_wake(WakeReason::Motion, BatteryLevel::Low, 0);
  EXPECT_EQ(c.state(), ToyState::LowBattery);
  auto ticks = run(c, 0, 6000);
  EXPECT_EQ(ticks[0].c.oneshot, SoundId::Sleepy);
  EXPECT_EQ(ticks[0].c.beacon, BeaconMode::Dim);
  EXPECT_TRUE(ticks[0].c.rails_on);  // Ruling R1
  EXPECT_EQ(first(ticks, sleeps), 5000u);
  EXPECT_EQ(c.state(), ToyState::Asleep);
}

TEST(ToyController, MotionWakeTurnsOnRailsBeaconInterior) {
  ToyController c{Settings{}};
  c.on_wake(WakeReason::Motion, BatteryLevel::Ok, 0);
  Commands k = c.tick(0);
  EXPECT_TRUE(k.rails_on);
  EXPECT_EQ(k.beacon, BeaconMode::Rotate);
  EXPECT_EQ(k.interior_on, true);
  EXPECT_FALSE(k.oneshot);
  EXPECT_FALSE(k.sleep);
  EXPECT_EQ(c.state(), ToyState::Awake);
  EXPECT_FALSE(c.tick(10).rails_on);  // only the first tick
}

TEST(ToyController, ColdBootIsSilent) {
  ToyController c{Settings{}};
  c.on_wake(WakeReason::ColdBoot, BatteryLevel::Ok, 0);
  auto ticks = run(c, 0, 2000);
  EXPECT_TRUE(ticks[0].c.rails_on);
  EXPECT_EQ(ticks[0].c.beacon, BeaconMode::Rotate);
  EXPECT_EQ(ticks[0].c.interior_on, true);
  EXPECT_FALSE(first(ticks, any_oneshot));
}

TEST(ToyController, RoofTapHornAndPulse) {
  auto c = awake();
  c.on_tap(Zone::Roof, 100);
  Commands k = c.tick(100);
  EXPECT_EQ(k.oneshot, SoundId::Horn);
  EXPECT_FALSE(k.oneshot_repeat);
  EXPECT_EQ(k.beacon, BeaconMode::Pulse);
}

TEST(ToyController, HammeringRoofRestartsHornEachTime) {
  auto c = awake();
  std::vector<Tick> ticks;
  for (uint32_t i = 0; i < 10; ++i) {
    const uint32_t t = 100 + 150 * i;
    c.on_tap(Zone::Roof, t);
    ticks.push_back({t, c.tick(t)});
  }
  EXPECT_EQ(count(ticks, sound(SoundId::Horn)), 10);
  EXPECT_EQ(c.state(), ToyState::Awake);
}

TEST(ToyController, BackLeftStartsEngineThenIdle) {
  auto c = awake();
  c.on_tap(Zone::BackLeft, 1000);
  auto ticks = run(c, 1000, 3000);
  EXPECT_EQ(ticks[0].c.oneshot, SoundId::EngineStart);
  EXPECT_EQ(ticks[0].c.interior_on, true);
  EXPECT_EQ(first(ticks, any_loop), 2200u);
  const Commands* h = at(ticks, 2200);
  ASSERT_NE(h, nullptr);
  EXPECT_EQ(h->loop, LoopCmd::Idle);
  EXPECT_FLOAT_EQ(h->drive_rate, 1.0f);
  EXPECT_FLOAT_EQ(h->drive_gain, 0.7f);
}

TEST(ToyController, BackRightSirenFastFlashThenRotate) {
  auto c = awake();
  c.on_tap(Zone::BackRight, 1000);
  auto ticks = run(c, 1000, 5000);
  EXPECT_EQ(ticks[0].c.oneshot, SoundId::Siren);
  EXPECT_EQ(ticks[0].c.beacon, BeaconMode::FastFlash);
  EXPECT_EQ(first(ticks, beacon_is(BeaconMode::Rotate)), 4000u);
}

TEST(ToyController, DriveRateFollowsSpeed) {
  struct Case {
    float sps;
    LoopCmd loop;
    float rate, gain;
  };
  // Default drive_threshold_hz is 8 (Ruling R13): below it Idle, at it Drive at
  // rate 1.0, then +0.04 per step/s above it, clamped at 1.6.
  for (const Case& k : {Case{6, LoopCmd::Idle, 1.0f, 0.7f}, Case{8, LoopCmd::Drive, 1.0f, 0.7f},
                        Case{13, LoopCmd::Drive, 1.2f, 0.8f}, Case{40, LoopCmd::Drive, 1.6f, 1.0f}}) {
    SCOPED_TRACE(k.sps);
    auto c = awake();
    auto ticks = run(c, 10, 3000, 10, [&](uint32_t t) { return moving(Direction::Forward, k.sps, t); });
    EXPECT_EQ(ticks[0].c.oneshot, SoundId::EngineStart);  // first motion after a motion wake
    EXPECT_EQ(first(ticks, any_loop), 1210u);
    EXPECT_EQ(at(ticks, 1210)->loop, k.loop);
    const Commands* later = at(ticks, 2500);
    EXPECT_NEAR(later->drive_rate, k.rate, 1e-5);
    EXPECT_NEAR(later->drive_gain, k.gain, 1e-5);
  }
}

TEST(ToyController, EngineStops4sAfterLastMotion) {
  auto c = awake();
  auto ticks = run(c, 10, 9000, 10, [](uint32_t t) {
    return t < 3000 ? moving(Direction::Forward, 10, t) : stopped(2990);
  });
  EXPECT_EQ(first(ticks, loop_is(LoopCmd::Drive)), 1210u);
  EXPECT_EQ(first(ticks, loop_is(LoopCmd::Idle)), 3300u);  // below threshold for the 300 ms dwell
  EXPECT_EQ(first(ticks, loop_is(LoopCmd::Stop)), 6990u);
}

TEST(ToyController, ReverseStartsAndStopsBeeper) {
  auto c = awake();
  auto ticks = run(c, 10, 4000, 10, [](uint32_t t) {
    return moving(Direction::Backward, 8, t, t >= 1000 && t < 3000);
  });
  EXPECT_EQ(first(ticks, sound(SoundId::Beeper)), 1000u);
  EXPECT_TRUE(at(ticks, 1000)->oneshot_repeat);
  EXPECT_EQ(first(ticks, [](const Commands& k) { return k.stop_oneshot; }), 3000u);
  EXPECT_EQ(count(ticks, sound(SoundId::Beeper)), 1);
}

TEST(ToyController, PickupDoesNotStartEngine) {
  auto c = awake(WakeReason::Touch);
  c.on_pickup(500);
  auto ticks = run(c, 500, 12000);
  EXPECT_FALSE(first(ticks, any_oneshot));
  EXPECT_FALSE(first(ticks, any_loop));
}

TEST(ToyController, IdleTimeoutFadesThenSleeps) {
  auto c = awake();
  auto ticks = run(c, 10, 93000);
  EXPECT_EQ(first(ticks, beacon_is(BeaconMode::FadeOut)), 90000u);
  EXPECT_EQ(first(ticks, sleeps), 92000u);
  EXPECT_EQ(c.state(), ToyState::Asleep);
}

TEST(ToyController, TapDuringFadeCancelsSleep) {
  auto c = awake();
  run(c, 10, 91000);
  EXPECT_EQ(c.state(), ToyState::FadingOut);
  c.on_tap(Zone::Roof, 91000);
  auto ticks = run(c, 91000, 96000);
  EXPECT_EQ(ticks[0].c.oneshot, SoundId::Horn);
  EXPECT_FALSE(first(ticks, sleeps));
  EXPECT_EQ(c.state(), ToyState::Awake);
}

TEST(ToyController, SpuriousTouchWakeSleepsAfter10s) {
  ToyController c{Settings{}};
  c.on_wake(WakeReason::Touch, BatteryLevel::Ok, 0);
  auto ticks = run(c, 0, 13000);
  EXPECT_FALSE(first(ticks, any_oneshot));  // a Touch wake plays no sound
  EXPECT_EQ(first(ticks, beacon_is(BeaconMode::FadeOut)), 10000u);
  EXPECT_EQ(first(ticks, sleeps), 12000u);
}

TEST(ToyController, CutWhileAwakeSleepsImmediately) {
  auto c = awake();
  c.on_battery(BatteryLevel::Low, 400);
  EXPECT_TRUE(empty(c.tick(400)));  // Low while awake: no change until the next wake
  EXPECT_EQ(c.state(), ToyState::Awake);
  c.on_battery(BatteryLevel::Cut, 500);
  EXPECT_EQ(c.state(), ToyState::Asleep);
  EXPECT_TRUE(c.tick(500).sleep);
}

// ---- Clarification tests ----

TEST(ToyController, LoopCommandOnlyOnTransitionsRateEveryTick) {
  auto c = awake();
  auto ticks = run(c, 10, 5000, 10, [](uint32_t t) {
    return moving(Direction::Forward, t < 3000 ? 14.0f : 24.0f, t);  // threshold 8
  });
  EXPECT_EQ(count(ticks, any_loop), 1);  // Drive once at the hand-off, never restarted
  EXPECT_EQ(at(ticks, 1210)->loop, LoopCmd::Drive);
  EXPECT_FLOAT_EQ(at(ticks, 1000)->drive_rate, 1.0f);  // no loop yet: defaults
  EXPECT_FLOAT_EQ(at(ticks, 1000)->drive_gain, 1.0f);
  for (const auto& k : ticks) {
    if (k.t < 1210) continue;
    const float want = k.t < 3000 ? 1.24f : 1.6f;
    EXPECT_NEAR(k.c.drive_rate, want, 1e-5) << k.t;
    EXPECT_NEAR(k.c.drive_gain, 0.7f + 0.5f * (want - 1.0f), 1e-5) << k.t;
  }
}

TEST(ToyController, BackLeftWithoutMotionIdlesAbout4sThenStops) {
  auto c = awake();
  c.on_tap(Zone::BackLeft, 1000);
  auto ticks = run(c, 1000, 9000, 10, [](uint32_t) { return stopped(0); });
  EXPECT_EQ(first(ticks, loop_is(LoopCmd::Idle)), 2200u);
  EXPECT_EQ(first(ticks, loop_is(LoopCmd::Stop)), 6200u);  // 4 s after the hand-off
  EXPECT_EQ(count(ticks, any_loop), 2);
  EXPECT_FLOAT_EQ(at(ticks, 7000)->drive_gain, 1.0f);  // no loop: defaults again
}

TEST(ToyController, TapDuringFadeRestoresRotateAndInterior) {
  auto c = awake();
  run(c, 10, 91000);
  ASSERT_EQ(c.state(), ToyState::FadingOut);
  c.on_tap(Zone::BackLeft, 91000);
  Commands k = c.tick(91000);
  EXPECT_EQ(k.beacon, BeaconMode::Rotate);
  EXPECT_EQ(k.interior_on, true);
  EXPECT_EQ(k.oneshot, SoundId::EngineStart);
  EXPECT_EQ(c.state(), ToyState::Awake);
  // The 90 s timer restarts from the tap.
  auto ticks = run(c, 91010, 183000);
  EXPECT_EQ(first(ticks, beacon_is(BeaconMode::FadeOut)), 181000u);
}

TEST(ToyController, EventsIgnoredAfterSleep) {
  auto c = awake();
  c.on_battery(BatteryLevel::Cut, 500);
  c.tick(500);
  c.on_tap(Zone::Roof, 600);
  c.on_tap(Zone::BackLeft, 600);
  c.on_pickup(600);
  c.on_battery(BatteryLevel::Ok, 600);
  auto ticks = run(c, 600, 3000, 10, [](uint32_t t) { return moving(Direction::Backward, 10, t, true); });
  for (const auto& k : ticks) EXPECT_TRUE(empty(k.c)) << k.t;
  EXPECT_EQ(c.state(), ToyState::Asleep);
  // The next wake re-arms everything.
  c.on_wake(WakeReason::Motion, BatteryLevel::Ok, 5000);
  Commands w = c.tick(5000);
  EXPECT_TRUE(w.rails_on);
  EXPECT_EQ(c.state(), ToyState::Awake);
}

TEST(ToyController, PickupSatisfiesGuardButDoesNotExtendIdleTimer) {
  auto c = awake(WakeReason::Touch);
  c.on_pickup(5000);
  auto ticks = run(c, 10, 93000);
  EXPECT_EQ(first(ticks, beacon_is(BeaconMode::FadeOut)), 90000u);  // counted from the wake
  EXPECT_EQ(first(ticks, sleeps), 92000u);
}

TEST(ToyController, TapReplacesBeeperAndReverseEndDoesNotCutIt) {
  auto c = awake();
  bool horn_sent = false;
  auto ticks = run(c, 10, 4000, 10, [&](uint32_t t) {
    if (t == 1500 && !horn_sent) {
      c.on_tap(Zone::Roof, t);
      horn_sent = true;
    }
    return moving(Direction::Backward, 8, t, t >= 1000 && t < 3000);
  });
  EXPECT_EQ(first(ticks, sound(SoundId::Beeper)), 1000u);
  EXPECT_EQ(first(ticks, sound(SoundId::Horn)), 1500u);
  EXPECT_FALSE(at(ticks, 1500)->oneshot_repeat);
  EXPECT_FALSE(first(ticks, [](const Commands& k) { return k.stop_oneshot; }));
  EXPECT_EQ(count(ticks, sound(SoundId::Beeper)), 1);  // no auto-resume
}

TEST(ToyController, WheelMotionDuringFadeCancelsIt) {
  auto c = awake();
  run(c, 10, 91000);
  ASSERT_EQ(c.state(), ToyState::FadingOut);
  auto ticks = run(c, 91000, 94000, 10, [](uint32_t t) { return moving(Direction::Forward, 10, t); });
  EXPECT_EQ(ticks[0].c.beacon, BeaconMode::Rotate);
  EXPECT_EQ(ticks[0].c.interior_on, true);
  EXPECT_FALSE(first(ticks, sleeps));
  EXPECT_EQ(first(ticks, sound(SoundId::EngineStart)), 91000u);
  EXPECT_EQ(c.state(), ToyState::Awake);
}

TEST(ToyController, SlowPushWithRealTrackerDoesNotChatterLoop) {
  // MotionTracker quantises speed to 4 steps/s and reads 0 between sparse steps,
  // so a push near the 8.0 threshold (the ~6 steps/s phase reads 4 or 8) swings
  // across it; the loop must not restart.
  auto c = awake();
  MotionTracker mt;
  std::vector<Tick> slow, fast;
  for (uint32_t t = 10; t < 20000; t += 10) {
    const uint32_t period = t < 10000 ? 330 : 170;  // ~3 steps/s, then ~6 steps/s
    if (t % period == 0) mt.on_step(1, t);
    c.on_motion(mt.state(t), t);
    (t < 10000 ? slow : fast).push_back({t, c.tick(t)});
  }
  EXPECT_EQ(first(slow, sound(SoundId::EngineStart)).has_value(), true);
  EXPECT_LE(count(slow, any_loop), 1);
  EXPECT_LE(count(fast, any_loop), 1);
  for (const auto& k : slow) EXPECT_GE(k.c.drive_rate, 1.0f) << k.t;  // continuous, clamped at 1.0
}

// ---- Bench keep-awake (console `stay on|off`) ----

TEST(ToyController, KeepAwakeSuppressesFadeAndSleepFor600s) {
  auto c = awake();
  c.set_keep_awake(true);
  auto ticks = run(c, 10, 600010);
  EXPECT_FALSE(first(ticks, beacon_is(BeaconMode::FadeOut)).has_value());
  EXPECT_FALSE(first(ticks, sleeps).has_value());
  for (uint32_t t : {90000u, 300000u, 600000u}) {
    ASSERT_NE(at(ticks, t), nullptr);
    EXPECT_FALSE(at(ticks, t)->beacon.has_value()) << t;
  }
  EXPECT_EQ(c.state(), ToyState::Awake);
}

TEST(ToyController, KeepAwakeOffRestoresThe90sTimeoutFromThatMoment) {
  auto c = awake();
  c.set_keep_awake(true);
  run(c, 10, 300000);
  c.set_keep_awake(false);
  auto ticks = run(c, 300000, 400000);
  // Last keep-awake tick was 299990: fade 90 s after that, not earlier.
  EXPECT_EQ(first(ticks, beacon_is(BeaconMode::FadeOut)), std::optional<uint32_t>(389990));
  EXPECT_EQ(first(ticks, sleeps), std::optional<uint32_t>(391990));
}

TEST(ToyController, KeepAwakeDisarmsTheTouchWakeGuard) {
  auto c = awake(WakeReason::Touch);  // would fade at 10 s
  c.set_keep_awake(true);
  auto ticks = run(c, 10, 30000);
  EXPECT_FALSE(first(ticks, beacon_is(BeaconMode::FadeOut)).has_value());
}

TEST(ToyController, KeepAwakeDuringFadeCancelsIt) {
  auto c = awake();
  run(c, 10, 91000);
  ASSERT_EQ(c.state(), ToyState::FadingOut);
  c.set_keep_awake(true);
  const Commands k = c.tick(91000);
  EXPECT_EQ(k.beacon, BeaconMode::Rotate);
  EXPECT_EQ(c.state(), ToyState::Awake);
  auto after = run(c, 91010, 300000);
  EXPECT_FALSE(first(after, sleeps).has_value());
}

TEST(ToyController, BatteryCutStillSleepsWithKeepAwake) {
  auto c = awake();
  c.set_keep_awake(true);
  run(c, 10, 1000);
  c.on_battery(BatteryLevel::Cut, 1000);
  EXPECT_TRUE(c.tick(1000).sleep);
  EXPECT_EQ(c.state(), ToyState::Asleep);
}

TEST(ToyController, TapsStillWorkWithKeepAwake) {
  auto c = awake();
  c.set_keep_awake(true);
  run(c, 10, 200000);
  c.on_tap(Zone::Roof, 200000);
  EXPECT_EQ(c.tick(200000).oneshot, SoundId::Horn);
}

// ---- Settings survive a wake ----

TEST(ToyController, CustomDriveThresholdSurvivesRepeatedWakes) {
  Settings s;
  s.drive_threshold_hz = 20.0f;
  ToyController c{s};
  for (uint32_t base : {0u, 100000u}) {  // two wake cycles
    c.on_wake(WakeReason::Motion, BatteryLevel::Ok, base);
    c.tick(base);
    auto ticks = run(c, base + 10, base + 3000, 10, [](uint32_t t) { return moving(Direction::Forward, 16, t); });
    EXPECT_EQ(at(ticks, base + 1210)->loop, LoopCmd::Idle) << "16 < 20: idle, base " << base;
  }
}
