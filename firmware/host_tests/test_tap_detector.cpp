#include <gtest/gtest.h>

#include "logic/tap_detector.hpp"

namespace {

// Feeds a constant raw value over [t0, t1) at step_ms; returns number of `true` results.
int feed(logic::TapDetector& det, uint32_t t0, uint32_t t1, uint32_t raw, uint32_t step_ms = 10) {
  int fired = 0;
  for (uint32_t t = t0; static_cast<uint32_t>(t - t0) < static_cast<uint32_t>(t1 - t0); t += step_ms) {
    if (det.update(t, raw)) ++fired;
  }
  return fired;
}

logic::TapDetector make() {
  logic::TapDetector d(logic::TapConfig{0.015f});
  d.reset(10000);
  return d;
}

}  // namespace

TEST(TapDetector, ShortTapFiresOnRelease) {
  auto d = make();
  EXPECT_EQ(feed(d, 0, 100, 10400), 0);  // no fire while held
  EXPECT_TRUE(d.touched());
  EXPECT_TRUE(d.update(100, 10000));     // fires on the release sample
  EXPECT_FALSE(d.touched());
  EXPECT_EQ(feed(d, 110, 500, 10000), 0);
}

TEST(TapDetector, TooShortIsIgnored) {
  auto d = make();
  EXPECT_EQ(feed(d, 0, 20, 10400), 0);
  EXPECT_FALSE(d.update(20, 10000));
}

TEST(TapDetector, LongContactIsIgnored) {
  auto d = make();
  EXPECT_EQ(feed(d, 0, 2000, 10400), 0);
  EXPECT_EQ(feed(d, 2000, 3000, 10000), 0);
}

TEST(TapDetector, LongContactThenTapStillWorks) {
  auto d = make();
  EXPECT_EQ(feed(d, 0, 5000, 10400), 0);
  EXPECT_EQ(feed(d, 5000, 5500, 10000), 0);
  EXPECT_EQ(feed(d, 5500, 5600, 10400), 0);
  EXPECT_TRUE(d.update(5600, 10000));
}

TEST(TapDetector, SlowDriftIsNotATouch) {
  auto d = make();
  uint32_t t = 0;
  for (int i = 0; i < 6000; ++i, t += 10) {
    uint32_t raw = 10000 + static_cast<uint32_t>(i * 1000 / 6000);
    EXPECT_FALSE(d.update(t, raw));
    ASSERT_FALSE(d.touched());
  }
}

TEST(TapDetector, BelowThresholdIsNotATouch) {
  auto d = make();
  EXPECT_EQ(feed(d, 0, 100, 10100), 0);
  EXPECT_FALSE(d.touched());
  EXPECT_FALSE(d.update(100, 10000));
}

TEST(TapDetector, ExactlyAtMinAndMaxBoundaries) {
  {
    auto d = make();
    EXPECT_EQ(feed(d, 0, 40, 10400), 0);
    EXPECT_TRUE(d.update(40, 10000));
  }
  {
    auto d = make();
    EXPECT_EQ(feed(d, 0, 1500, 10400), 0);
    EXPECT_TRUE(d.update(1500, 10000));
  }
  {
    auto d = make();
    EXPECT_EQ(feed(d, 0, 1510, 10400), 0);
    EXPECT_FALSE(d.update(1510, 10000));
  }
}

TEST(TapDetector, SurvivesMillisWraparound) {
  auto d = make();
  const uint32_t t0 = 0xFFFFFFC0u;
  EXPECT_EQ(feed(d, t0, t0 + 100, 10400), 0);
  EXPECT_TRUE(d.update(t0 + 100, 10000));
}
