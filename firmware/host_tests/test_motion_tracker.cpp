#include <gtest/gtest.h>

#include "logic/motion_tracker.hpp"

using logic::Direction;
using logic::MotionTracker;

namespace {

// Steps every period_ms over [t0, t1] inclusive.
void run(MotionTracker& m, int8_t step, uint32_t t0, uint32_t t1, uint32_t period_ms) {
  for (uint32_t t = t0; t <= t1; t += period_ms) m.on_step(step, t);
}

}  // namespace

TEST(MotionTracker, SteadyForwardIsForwardWithSpeed) {
  MotionTracker m;
  run(m, 1, 0, 1000, 50);
  auto s = m.state(1000);
  EXPECT_EQ(s.direction, Direction::Forward);
  EXPECT_GE(s.steps_per_s, 18.0f);
  EXPECT_LE(s.steps_per_s, 22.0f);
  EXPECT_FALSE(s.reversing);
  EXPECT_GT(s.last_motion_ms, 0u);
}

TEST(MotionTracker, ReversingAfter300ms) {
  MotionTracker m;
  run(m, -1, 0, 250, 50);
  auto s = m.state(250);
  EXPECT_EQ(s.direction, Direction::Backward);
  EXPECT_FALSE(s.reversing);
  m.on_step(-1, 300);
  EXPECT_TRUE(m.state(350).reversing);
}

TEST(MotionTracker, ReversingClears500msAfterLastStep) {
  MotionTracker m;
  run(m, -1, 0, 1000, 50);
  EXPECT_TRUE(m.state(1450).reversing);
  EXPECT_FALSE(m.state(1550).reversing);
}

TEST(MotionTracker, StoppedAfter500msWithoutSteps) {
  MotionTracker m;
  run(m, 1, 0, 500, 50);
  EXPECT_EQ(m.state(700).direction, Direction::Forward);
  auto s = m.state(1100);
  EXPECT_EQ(s.direction, Direction::Stopped);
  EXPECT_EQ(s.steps_per_s, 0.0f);
}

TEST(MotionTracker, JitterAtStandstillIsNotMotion) {
  MotionTracker m;
  int8_t step = 1;
  for (uint32_t t = 0; t <= 3000; t += 20) {
    m.on_step(step, t);
    step = static_cast<int8_t>(-step);
  }
  auto s = m.state(3000);
  EXPECT_EQ(s.direction, Direction::Stopped);
  EXPECT_FALSE(s.reversing);
  EXPECT_EQ(s.last_motion_ms, 0u);
  EXPECT_EQ(s.steps_per_s, 0.0f);
}

TEST(MotionTracker, ForwardStepCancelsReversing) {
  MotionTracker m;
  run(m, -1, 0, 500, 50);
  EXPECT_TRUE(m.state(500).reversing);
  m.on_step(1, 550);
  m.on_step(1, 600);
  auto s = m.state(600);
  EXPECT_FALSE(s.reversing);
  EXPECT_EQ(s.direction, Direction::Forward);
}

TEST(MotionTracker, ZeroStepIsNoOp) {
  MotionTracker m;
  m.on_step(0, 100);
  auto s = m.state(100);
  EXPECT_EQ(s.direction, Direction::Stopped);
  EXPECT_EQ(s.last_motion_ms, 0u);
}

TEST(MotionTracker, ReversingNeedsFreshBackwardTimeAfterPause) {
  MotionTracker m;
  run(m, -1, 0, 1000, 50);
  EXPECT_TRUE(m.state(1000).reversing);
  m.on_step(-1, 4000);
  m.on_step(-1, 4050);
  EXPECT_FALSE(m.state(4050).reversing);
  run(m, -1, 4100, 4300, 50);
  EXPECT_FALSE(m.state(4300).reversing);
  m.on_step(-1, 4350);
  EXPECT_TRUE(m.state(4350).reversing);
}

TEST(MotionTracker, SingleStrayStepDoesNotBreakReversing) {
  MotionTracker m;
  run(m, -1, 0, 500, 50);
  EXPECT_TRUE(m.state(500).reversing);
  m.on_step(1, 550);
  EXPECT_TRUE(m.state(550).reversing);
  run(m, -1, 600, 800, 50);
  auto s = m.state(800);
  EXPECT_TRUE(s.reversing);
  EXPECT_EQ(s.direction, Direction::Backward);
}

TEST(MotionTracker, IsolatedSameSignStepsFarApartAreNotMotion) {
  MotionTracker m;
  m.on_step(1, 0);
  m.on_step(1, 60000);
  auto s = m.state(60000);
  EXPECT_EQ(s.direction, Direction::Stopped);
  EXPECT_EQ(s.last_motion_ms, 0u);
}

TEST(MotionTracker, SurvivesMillisWraparound) {
  MotionTracker m;
  const uint32_t t0 = 0xFFFFFF00u;
  for (uint32_t i = 0; i <= 20; ++i) m.on_step(-1, t0 + i * 50);  // crosses the wrap at i=6
  const uint32_t now = t0 + 20 * 50;
  auto s = m.state(now);
  EXPECT_EQ(s.direction, Direction::Backward);
  EXPECT_TRUE(s.reversing);
  EXPECT_GE(s.steps_per_s, 18.0f);
  EXPECT_LE(s.steps_per_s, 22.0f);
  EXPECT_EQ(m.state(now + 600).direction, Direction::Stopped);
}
