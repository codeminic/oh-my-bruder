#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "logic/command_applier.hpp"
#include "logic/toy_controller.hpp"

using logic::BeaconMode;
using logic::CommandApplier;
using logic::Commands;
using logic::LoopCmd;
using logic::SoundId;

namespace {

std::string sound(SoundId s) {
  switch (s) {
    case SoundId::Horn: return "horn";
    case SoundId::EngineStart: return "engine_start";
    case SoundId::EngineIdle: return "idle";
    case SoundId::EngineDrive: return "drive";
    case SoundId::Siren: return "siren";
    case SoundId::Beeper: return "beeper";
    case SoundId::Sleepy: return "sleepy";
  }
  return "?";
}

struct Recorder : logic::MixerPort, logic::BeaconPort {
  std::vector<std::string> calls;
  void play_oneshot(SoundId s, bool repeat) override {
    calls.push_back("oneshot " + sound(s) + (repeat ? " repeat" : ""));
  }
  void stop_oneshot() override { calls.push_back("stop_oneshot"); }
  void play_loop(SoundId s) override { calls.push_back("loop " + sound(s)); }
  void stop_loop() override { calls.push_back("stop_loop"); }
  void set_loop_rate(float r) override { calls.push_back("rate " + std::to_string(r)); }
  void set_loop_gain(float g) override { calls.push_back("gain " + std::to_string(g)); }
  void set_mode(BeaconMode m, uint32_t t) override {
    calls.push_back("mode " + std::to_string(static_cast<int>(m)) + " @" + std::to_string(t));
  }
  void set_interior(bool on, uint32_t t) override {
    calls.push_back(std::string("interior ") + (on ? "on" : "off") + " @" + std::to_string(t));
  }
  std::vector<std::string> take() {
    std::vector<std::string> out;
    out.swap(calls);
    return out;
  }
};

using Calls = std::vector<std::string>;

}  // namespace

TEST(CommandApplier, EmptyCommandsMakeNoCalls) {
  CommandApplier a;
  Recorder r;
  a.apply(Commands{}, 0, r, r);
  EXPECT_TRUE(r.calls.empty());
}

TEST(CommandApplier, OneshotWithRepeatFlag) {
  CommandApplier a;
  Recorder r;
  Commands c;
  c.oneshot = SoundId::Beeper;
  c.oneshot_repeat = true;
  a.apply(c, 0, r, r);
  EXPECT_EQ(r.take(), (Calls{"oneshot beeper repeat"}));
  Commands h;
  h.oneshot = SoundId::Horn;
  a.apply(h, 10, r, r);
  EXPECT_EQ(r.take(), (Calls{"oneshot horn"}));
}

TEST(CommandApplier, StopOneshot) {
  CommandApplier a;
  Recorder r;
  Commands c;
  c.stop_oneshot = true;
  a.apply(c, 0, r, r);
  EXPECT_EQ(r.take(), (Calls{"stop_oneshot"}));
}

TEST(CommandApplier, LoopStartsOnlyOnTransitionAndRateGainFollowEveryTick) {
  CommandApplier a;
  Recorder r;
  Commands c;
  c.loop = LoopCmd::Idle;
  c.drive_rate = 1.0f;
  c.drive_gain = 0.7f;
  a.apply(c, 0, r, r);
  EXPECT_EQ(r.take(), (Calls{"loop idle", "rate 1.000000", "gain 0.700000"}));
  EXPECT_TRUE(a.loop_running());

  Commands keep;  // loop = Keep
  keep.drive_rate = 1.3f;
  keep.drive_gain = 0.85f;
  a.apply(keep, 10, r, r);
  EXPECT_EQ(r.take(), (Calls{"rate 1.300000", "gain 0.850000"}));

  Commands drive;
  drive.loop = LoopCmd::Drive;
  a.apply(drive, 20, r, r);
  EXPECT_EQ(r.take(), (Calls{"loop drive", "rate 1.000000", "gain 1.000000"}));
}

TEST(CommandApplier, StopEndsTheLoopAndRateGainStop) {
  CommandApplier a;
  Recorder r;
  Commands c;
  c.loop = LoopCmd::Idle;
  a.apply(c, 0, r, r);
  r.take();
  Commands stop;
  stop.loop = LoopCmd::Stop;
  a.apply(stop, 10, r, r);
  EXPECT_EQ(r.take(), (Calls{"stop_loop"}));
  EXPECT_FALSE(a.loop_running());
  a.apply(Commands{}, 20, r, r);
  EXPECT_TRUE(r.calls.empty());
}

TEST(CommandApplier, BeaconAndInteriorCarryTheTime) {
  CommandApplier a;
  Recorder r;
  Commands c;
  c.beacon = BeaconMode::FastFlash;
  c.interior_on = true;
  a.apply(c, 1234, r, r);
  EXPECT_EQ(r.take(), (Calls{"mode 2 @1234", "interior on @1234"}));
  Commands off;
  off.interior_on = false;
  a.apply(off, 2000, r, r);
  EXPECT_EQ(r.take(), (Calls{"interior off @2000"}));
}

TEST(CommandApplier, StopOneshotIsAppliedBeforeANewOneshot) {
  CommandApplier a;
  Recorder r;
  Commands c;
  c.stop_oneshot = true;
  c.oneshot = SoundId::Horn;
  a.apply(c, 0, r, r);
  EXPECT_EQ(r.take(), (Calls{"stop_oneshot", "oneshot horn"}));
}

// With the real controller: a back-left tap starts the engine, the idle loop
// is started once at the 1.2 s hand-off, and rate/gain then follow every tick.
TEST(CommandApplier, EngineStartFromControllerStartsIdleLoopOnce) {
  logic::ToyController ctrl{logic::Settings{}};
  CommandApplier a;
  Recorder r;
  ctrl.on_wake(logic::WakeReason::Motion, logic::BatteryLevel::Ok, 0);
  a.apply(ctrl.tick(0), 0, r, r);
  r.take();
  ctrl.on_tap(logic::Zone::BackLeft, 10);
  a.apply(ctrl.tick(10), 10, r, r);
  EXPECT_EQ(r.take(), (Calls{"oneshot engine_start", "interior on @10"}));

  int loop_starts = 0;
  int rate_calls = 0;
  for (uint32_t t = 20; t < 3000; t += 10) {
    a.apply(ctrl.tick(t), t, r, r);
    for (const std::string& call : r.take()) {
      if (call == "loop idle") ++loop_starts;
      if (call.rfind("rate ", 0) == 0) ++rate_calls;
    }
  }
  EXPECT_EQ(loop_starts, 1);
  // Hand-off at 1210 ms: rate is sent on that tick and every tick to 2990.
  EXPECT_EQ(rate_calls, (2990 - 1210) / 10 + 1);
  EXPECT_TRUE(a.loop_running());
}
