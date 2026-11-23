#include <gtest/gtest.h>

#include "logic/battery.hpp"
#include "logic/settings.hpp"

using logic::BatteryLevel;
using logic::BatteryPolicy;
using logic::Settings;
using logic::vbat_mv_from_adc;

namespace {
void feed(BatteryPolicy& p, uint32_t mv, int n) {
  for (int i = 0; i < n; ++i) p.on_reading(mv);
}
}  // namespace

TEST(BatteryPolicy, DividerConversion) {
  EXPECT_EQ(vbat_mv_from_adc(1800, 2.0f), 3600u);
  EXPECT_EQ(vbat_mv_from_adc(1001, 2.5f), 2503u);  // 2502.5 rounds to nearest
}

TEST(BatteryPolicy, HealthyIsOk) {
  BatteryPolicy p{Settings{}};
  for (int i = 0; i < 3; ++i) EXPECT_EQ(p.on_reading(3900), BatteryLevel::Ok);
  EXPECT_EQ(p.level(), BatteryLevel::Ok);
}

TEST(BatteryPolicy, ThreeLowReadingsIsLow) {
  BatteryPolicy p{Settings{}};
  EXPECT_EQ(p.on_reading(3250), BatteryLevel::Ok);
  EXPECT_EQ(p.on_reading(3250), BatteryLevel::Ok);
  EXPECT_EQ(p.on_reading(3250), BatteryLevel::Low);
  EXPECT_EQ(p.level(), BatteryLevel::Low);
}

TEST(BatteryPolicy, ThreeVeryLowIsCut) {
  BatteryPolicy p{Settings{}};
  EXPECT_EQ(p.on_reading(2950), BatteryLevel::Ok);
  EXPECT_EQ(p.on_reading(2950), BatteryLevel::Ok);
  EXPECT_EQ(p.on_reading(2950), BatteryLevel::Cut);
}

TEST(BatteryPolicy, SingleDipDoesNotCut) {
  BatteryPolicy p{Settings{}};
  EXPECT_EQ(p.on_reading(3900), BatteryLevel::Ok);
  EXPECT_EQ(p.on_reading(2900), BatteryLevel::Ok);
  EXPECT_EQ(p.on_reading(3900), BatteryLevel::Ok);
  EXPECT_EQ(p.on_reading(3900), BatteryLevel::Ok);
}

TEST(BatteryPolicy, RecoveryNeedsHysteresis) {
  BatteryPolicy p{Settings{}};
  feed(p, 3250, 3);
  ASSERT_EQ(p.level(), BatteryLevel::Low);
  feed(p, 3350, 3);
  EXPECT_EQ(p.level(), BatteryLevel::Low);
  feed(p, 3450, 2);
  EXPECT_EQ(p.level(), BatteryLevel::Low);
  EXPECT_EQ(p.on_reading(3450), BatteryLevel::Ok);
}

TEST(BatteryPolicy, ClassifyOnceUsesThresholds) {
  BatteryPolicy p{Settings{}};
  EXPECT_EQ(p.classify_once(3299), BatteryLevel::Low);
  EXPECT_EQ(p.classify_once(2999), BatteryLevel::Cut);
  EXPECT_EQ(p.classify_once(3300), BatteryLevel::Ok);
}

TEST(BatteryPolicy, LowToCutAfterThreeCutReadings) {
  BatteryPolicy p{Settings{}};
  feed(p, 3250, 3);
  ASSERT_EQ(p.level(), BatteryLevel::Low);
  feed(p, 2950, 2);
  EXPECT_EQ(p.level(), BatteryLevel::Low);
  EXPECT_EQ(p.on_reading(2950), BatteryLevel::Cut);
}

TEST(BatteryPolicy, CutRecoversToOkAfterThreeHighReadings) {
  BatteryPolicy p{Settings{}};
  feed(p, 2950, 3);
  ASSERT_EQ(p.level(), BatteryLevel::Cut);
  feed(p, 3500, 2);
  EXPECT_EQ(p.level(), BatteryLevel::Cut);
  EXPECT_EQ(p.on_reading(3500), BatteryLevel::Ok);
}

TEST(BatteryPolicy, CutDoesNotImproveToLowOnWarnBandReadings) {
  BatteryPolicy p{Settings{}};
  feed(p, 2950, 3);
  feed(p, 3250, 5);
  EXPECT_EQ(p.level(), BatteryLevel::Cut);
}

TEST(BatteryPolicy, InterruptedStreakResets) {
  BatteryPolicy p{Settings{}};
  feed(p, 3250, 2);
  p.on_reading(3900);
  feed(p, 3250, 2);
  EXPECT_EQ(p.level(), BatteryLevel::Ok);
  p.on_reading(3250);
  EXPECT_EQ(p.level(), BatteryLevel::Low);
}

TEST(BatteryPolicy, MixedLowAndCutReadingsGoLowFirst) {
  BatteryPolicy p{Settings{}};
  p.on_reading(3250);
  p.on_reading(3250);
  EXPECT_EQ(p.on_reading(2950), BatteryLevel::Low);  // 3 below warn, only 1 below cut
}

TEST(BatteryPolicy, UsesCopiedThresholds) {
  Settings s;
  s.battery_warn_mv = 3500;
  s.battery_cut_mv = 3200;
  BatteryPolicy p{s};
  feed(p, 3400, 3);
  EXPECT_EQ(p.level(), BatteryLevel::Low);
  EXPECT_EQ(p.classify_once(3100), BatteryLevel::Cut);
}
