#include <gtest/gtest.h>

#include <optional>

#include "logic/truck_loop.hpp"

using logic::BatteryLevel;
using logic::BeaconMode;
using logic::BootInputs;
using logic::Commands;
using logic::LoopCmd;
using logic::Settings;
using logic::SoundId;
using logic::TickInputs;
using logic::ToyState;
using logic::TruckLoop;
using logic::Vec3;
using logic::WakeReason;

namespace {

constexpr uint32_t kBase = 10000;
constexpr Vec3 kFlat{0.0f, 0.0f, 1.0f};

BootInputs boot_in(uint32_t vbat_mv = 3600, WakeReason r = WakeReason::Motion) {
  return BootInputs{r, vbat_mv, {kBase, kBase, kBase}, kFlat};
}

TickInputs idle_in() { return TickInputs{{kBase, kBase, kBase}, kFlat, std::nullopt}; }

// Holds zone z touched from t0 for dur_ms, ticking every 10 ms; returns the
// Commands of the tick after release.
Commands tap(TruckLoop& loop, size_t z, uint32_t& t, uint32_t dur_ms = 100) {
  TickInputs in = idle_in();
  in.touch_raw[z] = kBase * 2;
  for (uint32_t end = t + dur_ms; t < end; t += 10) loop.tick(in, t);
  const Commands c = loop.tick(idle_in(), t);
  t += 10;
  return c;
}

}  // namespace

TEST(TruckLoop, BootWithOkBatteryWakesWithRailsAndBeacon) {
  TruckLoop loop{Settings{}};
  loop.boot(boot_in(), 0);
  const Commands c = loop.tick(idle_in(), 0);
  EXPECT_TRUE(c.rails_on);
  EXPECT_EQ(c.beacon, BeaconMode::Rotate);
  EXPECT_EQ(c.interior_on, true);
  EXPECT_EQ(loop.state(), ToyState::Awake);
}

TEST(TruckLoop, BootBelowWarnIsLowBatteryAndBelowCutSleeps) {
  TruckLoop low{Settings{}};
  low.boot(boot_in(3250), 0);
  const Commands c = low.tick(idle_in(), 0);
  EXPECT_TRUE(c.rails_on);
  EXPECT_EQ(c.oneshot, SoundId::Sleepy);
  EXPECT_EQ(c.beacon, BeaconMode::Dim);

  TruckLoop cut{Settings{}};
  cut.boot(boot_in(2950), 0);
  const Commands s = cut.tick(idle_in(), 0);
  EXPECT_FALSE(s.rails_on);
  EXPECT_TRUE(s.sleep);
}

TEST(TruckLoop, RoofTapHonks) {
  TruckLoop loop{Settings{}};
  loop.boot(boot_in(), 0);
  uint32_t t = 0;
  loop.tick(idle_in(), t);
  t += 10;
  const Commands c = tap(loop, 0, t);
  EXPECT_EQ(c.oneshot, SoundId::Horn);
  EXPECT_EQ(c.beacon, BeaconMode::Pulse);
}

TEST(TruckLoop, TapsUseTheBootRawAsBaseline) {
  // Boot raw is 20000 on the roof: a reading of 20000 is not a touch.
  TruckLoop loop{Settings{}};
  BootInputs b = boot_in();
  b.touch_raw[0] = kBase * 2;
  loop.boot(b, 0);
  TickInputs in = idle_in();
  in.touch_raw[0] = kBase * 2;
  for (uint32_t t = 0; t < 200; t += 10) loop.tick(in, t);
  in.touch_raw[0] = kBase;  // drop below baseline: no tap either
  EXPECT_FALSE(loop.tick(in, 200).oneshot.has_value());
}

TEST(TruckLoop, PerZoneThresholdFromSettings) {
  Settings s;
  s.touch_threshold_ratio[1] = 0.3f;  // back-left needs +30 %
  TruckLoop loop{s};
  loop.boot(boot_in(), 0);
  uint32_t t = 0;
  loop.tick(idle_in(), t);
  t += 10;
  TickInputs in = idle_in();
  in.touch_raw[1] = kBase + kBase / 5;  // +20 %: below threshold
  for (uint32_t end = t + 100; t < end; t += 10) loop.tick(in, t);
  EXPECT_FALSE(loop.tick(idle_in(), t).oneshot.has_value());
  t += 10;
  in.touch_raw[1] = kBase * 2;
  for (uint32_t end = t + 100; t < end; t += 10) loop.tick(in, t);
  EXPECT_EQ(loop.tick(idle_in(), t).oneshot, SoundId::EngineStart);
}

TEST(TruckLoop, HallTrackerFeedsMotion) {
  TruckLoop loop{Settings{}};
  loop.boot(boot_in(), 0);
  loop.tick(idle_in(), 0);
  // Steady forward steps at 10/s via the tracker hall_poll would feed.
  bool engine_started = false;
  for (uint32_t t = 10; t < 1000; t += 10) {
    if (t % 100 == 0) loop.tracker().on_step(1, t);
    const Commands c = loop.tick(idle_in(), t);
    if (c.oneshot == SoundId::EngineStart) engine_started = true;
  }
  EXPECT_TRUE(engine_started);
}

TEST(TruckLoop, WithoutHallAccelImpulsesDriveTheTracker) {
  Settings s;
  s.hall_fitted = false;
  TruckLoop loop{s};
  loop.boot(boot_in(), 0);
  loop.tick(idle_in(), 0);
  TickInputs push = idle_in();
  push.accel = Vec3{-0.3f, 0.0f, 1.0f};  // backward impulse
  bool engine_started = false;
  bool beeper = false;
  for (uint32_t t = 10; t < 2000; t += 10) {
    const Commands c = loop.tick(push, t);
    if (c.oneshot == SoundId::EngineStart) engine_started = true;
    if (c.oneshot == SoundId::Beeper) beeper = true;
  }
  EXPECT_TRUE(engine_started);
  EXPECT_TRUE(beeper);  // backward for > 0.3 s
}

TEST(TruckLoop, WithHallFittedAccelImpulsesAreIgnored) {
  TruckLoop loop{Settings{}};
  loop.boot(boot_in(), 0);
  loop.tick(idle_in(), 0);
  TickInputs push = idle_in();
  push.accel = Vec3{0.3f, 0.0f, 1.0f};
  for (uint32_t t = 10; t < 2000; t += 10) {
    EXPECT_NE(loop.tick(push, t).oneshot, SoundId::EngineStart) << t;
  }
}

TEST(TruckLoop, PickupConfirmsATouchWake) {
  // Touch wake arms a 10 s guard; a pick-up disarms it, so no fade at 10 s.
  TruckLoop guarded{Settings{}};
  guarded.boot(boot_in(3600, WakeReason::Touch), 0);
  TruckLoop picked{Settings{}};
  picked.boot(boot_in(3600, WakeReason::Touch), 0);
  TickInputs lifted = idle_in();
  lifted.accel = Vec3{0.0f, 0.7f, 0.7f};  // 45 deg
  for (uint32_t t = 0; t < 11000; t += 10) {
    guarded.tick(idle_in(), t);
    picked.tick(t >= 1000 && t < 1100 ? lifted : idle_in(), t);
  }
  EXPECT_EQ(guarded.state(), ToyState::FadingOut);
  EXPECT_EQ(picked.state(), ToyState::Awake);
}

TEST(TruckLoop, BatteryDueEverySixtySeconds) {
  TruckLoop loop{Settings{}};
  loop.boot(boot_in(), 1000);
  EXPECT_FALSE(loop.battery_due(1000));
  EXPECT_FALSE(loop.battery_due(60999));
  EXPECT_TRUE(loop.battery_due(61000));
  TickInputs in = idle_in();
  in.vbat_mv = 3600;
  loop.tick(in, 61000);
  EXPECT_FALSE(loop.battery_due(61010));
  EXPECT_TRUE(loop.battery_due(121000));
}

TEST(TruckLoop, ThreeCutReadingsSleep) {
  TruckLoop loop{Settings{}};
  loop.boot(boot_in(), 0);
  TickInputs cut = idle_in();
  cut.vbat_mv = 2900;
  bool slept = false;
  for (int i = 0; i < 3; ++i) {
    slept = loop.tick(cut, 10 + i * 10).sleep;
  }
  EXPECT_TRUE(slept);
  EXPECT_EQ(loop.state(), ToyState::Asleep);
}

TEST(TruckLoop, IdleNinetySecondsFadesThenSleeps) {
  TruckLoop loop{Settings{}};
  loop.boot(boot_in(), 0);
  bool faded = false;
  bool slept = false;
  for (uint32_t t = 0; t <= 92100 && !slept; t += 10) {
    const Commands c = loop.tick(idle_in(), t);
    if (c.beacon == BeaconMode::FadeOut) faded = true;
    slept = c.sleep;
  }
  EXPECT_TRUE(faded);
  EXPECT_TRUE(slept);
}

TEST(TruckLoop, KeepAwakeIsForwardedToTheController) {
  TruckLoop loop{Settings{}};
  loop.boot(boot_in(), 0);
  loop.set_keep_awake(true);
  for (uint32_t t = 0; t <= 300000; t += 10) {
    const Commands c = loop.tick(idle_in(), t);
    ASSERT_FALSE(c.sleep) << t;
    ASSERT_NE(c.beacon, BeaconMode::FadeOut) << t;
  }
  EXPECT_EQ(loop.state(), ToyState::Awake);
}

// An accel read that fails at boot returns {0,0,0}; it must not become the
// tilt reference (which would make every later sample "not picked up").
TEST(TruckLoop, ZeroBootAccelTakesFirstPlausibleSampleAsReference) {
  // A Touch wake arms a 10 s guard that only a tap, motion or pick-up disarms,
  // so still being Awake after 11 s means on_pickup fired.
  TruckLoop loop{Settings{}};
  BootInputs b = boot_in(3600, WakeReason::Touch);
  b.accel = Vec3{0.0f, 0.0f, 0.0f};
  loop.boot(b, 0);
  TickInputs lifted = idle_in();
  lifted.accel = Vec3{0.707f, 0.0f, 0.707f};  // 45 deg from flat
  for (uint32_t t = 0; t < 11000; t += 10) loop.tick(t >= 1000 && t < 1100 ? lifted : idle_in(), t);
  EXPECT_EQ(loop.state(), ToyState::Awake);
}

TEST(TruckLoop, ZeroBootAccelWithoutHallGivesNoPermanentImpulse) {
  Settings s;
  s.hall_fitted = false;
  TruckLoop loop{s};
  BootInputs b = boot_in();
  b.accel = Vec3{0.0f, 0.0f, 0.0f};
  loop.boot(b, 0);
  TickInputs rest = idle_in();
  rest.accel = Vec3{0.2f, 0.0f, 0.98f};  // parked on a slope: gravity has an x part
  for (uint32_t t = 0; t < 3000; t += 10) {
    const Commands c = loop.tick(rest, t);
    EXPECT_NE(c.oneshot, SoundId::EngineStart) << t;
    EXPECT_NE(c.loop, LoopCmd::Idle) << t;
    EXPECT_NE(c.loop, LoopCmd::Drive) << t;
  }
}

TEST(TruckLoop, ImplausibleTickSamplesDoNotBecomeTheReference) {
  TruckLoop touch{Settings{}};
  BootInputs tb = boot_in(3600, WakeReason::Touch);
  tb.accel = Vec3{0.0f, 0.0f, 0.0f};
  touch.boot(tb, 0);
  TickInputs zero = idle_in();
  zero.accel = Vec3{0.0f, 0.0f, 0.0f};
  TickInputs lifted = idle_in();
  lifted.accel = Vec3{0.707f, 0.0f, 0.707f};
  for (uint32_t t = 0; t < 11000; t += 10) {
    TickInputs in = t < 500 ? zero : idle_in();
    if (t >= 1000 && t < 1100) in = lifted;
    touch.tick(in, t);
  }
  EXPECT_EQ(touch.state(), ToyState::Awake);  // pick-up seen against the flat reference
}
