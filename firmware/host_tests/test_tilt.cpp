#include <gtest/gtest.h>

#include <vector>

#include "logic/tilt.hpp"

using logic::AccelDirection;
using logic::TiltMonitor;
using logic::Vec3;

namespace {

// Runs update() every 10 ms over [t0, t1) with x acceleration ax; returns emitted steps.
struct Emit {
  uint32_t t;
  int8_t s;
};
std::vector<Emit> run(AccelDirection& d, float ax, uint32_t t0, uint32_t t1) {
  std::vector<Emit> out;
  for (uint32_t t = t0; t < t1; t += 10) {
    int8_t s = d.update({ax, 0, 1}, t);
    if (s) out.push_back({t, s});
  }
  return out;
}

}  // namespace

TEST(Tilt, FlatStaysPut) {
  TiltMonitor m;
  m.set_reference({0, 0, 1});
  EXPECT_FALSE(m.picked_up({0.05f, 0, 0.99f}));
}

TEST(Tilt, LiftedAndTiltedIsPickup) {
  TiltMonitor m;
  m.set_reference({0, 0, 1});
  EXPECT_TRUE(m.picked_up({0.5f, 0, 0.85f}));
}

TEST(AccelDirection, ForwardImpulseThenSteps) {
  AccelDirection d;
  d.set_reference({0, 0, 1});
  auto e = run(d, 0.3f, 1000, 1050);
  ASSERT_FALSE(e.empty());
  EXPECT_EQ(e[0].s, 1);
  EXPECT_LT(e[0].t, 1100u);
  auto more = run(d, 0.0f, 1050, 1500);
  ASSERT_GE(more.size(), 3u);
  for (size_t i = 0; i < more.size(); ++i) {
    EXPECT_EQ(more[i].s, 1);
    uint32_t prev = i == 0 ? e[0].t : more[i - 1].t;
    EXPECT_GE(more[i].t - prev, 100u);
  }
}

TEST(AccelDirection, BackwardImpulse) {
  AccelDirection d;
  d.set_reference({0, 0, 1});
  auto e = run(d, -0.3f, 0, 50);
  ASSERT_FALSE(e.empty());
  EXPECT_EQ(e[0].s, -1);
}

TEST(AccelDirection, BrakingDoesNotFlip) {
  AccelDirection d;
  d.set_reference({0, 0, 1});
  run(d, 0.3f, 0, 50);
  auto e = run(d, -0.3f, 50, 400);
  ASSERT_FALSE(e.empty());
  for (auto& x : e) EXPECT_EQ(x.s, 1);
}

TEST(AccelDirection, StopsAfter1500msQuiet) {
  AccelDirection d;
  d.set_reference({0, 0, 1});
  run(d, 0.3f, 0, 50);
  EXPECT_FALSE(run(d, 0.0f, 50, 1400).empty());
  EXPECT_TRUE(run(d, 0.0f, 1600, 3000).empty());
  // A fresh impulse after standstill can set a new direction.
  auto e = run(d, -0.3f, 3000, 3050);
  ASSERT_FALSE(e.empty());
  EXPECT_EQ(e[0].s, -1);
}
