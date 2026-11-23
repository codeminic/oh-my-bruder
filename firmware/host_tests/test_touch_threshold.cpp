#include <gtest/gtest.h>

#include <cmath>
#include <cstring>
#include <limits>

#include "logic/touch_threshold.hpp"

using logic::Zone;

TEST(TouchThreshold, ParsesZoneIndices) {
  EXPECT_EQ(logic::parse_zone("0"), Zone::Roof);
  EXPECT_EQ(logic::parse_zone("1"), Zone::BackLeft);
  EXPECT_EQ(logic::parse_zone("2"), Zone::BackRight);
}

TEST(TouchThreshold, ParsesZoneNames) {
  EXPECT_EQ(logic::parse_zone("roof"), Zone::Roof);
  EXPECT_EQ(logic::parse_zone("left"), Zone::BackLeft);
  EXPECT_EQ(logic::parse_zone("right"), Zone::BackRight);
}

TEST(TouchThreshold, RejectsUnknownZones) {
  EXPECT_FALSE(logic::parse_zone("3").has_value());
  EXPECT_FALSE(logic::parse_zone("-1").has_value());
  EXPECT_FALSE(logic::parse_zone("01").has_value());
  EXPECT_FALSE(logic::parse_zone("Roof").has_value());
  EXPECT_FALSE(logic::parse_zone("").has_value());
  EXPECT_FALSE(logic::parse_zone(nullptr).has_value());
}

TEST(TouchThreshold, ZoneNamesRoundTrip) {
  for (Zone z : {Zone::Roof, Zone::BackLeft, Zone::BackRight}) {
    EXPECT_EQ(logic::parse_zone(logic::zone_name(z)), z);
  }
}

TEST(TouchThreshold, RatioInRangeIsKept) {
  EXPECT_FLOAT_EQ(*logic::sanitize_threshold_ratio(0.015f), 0.015f);
  EXPECT_FLOAT_EQ(*logic::sanitize_threshold_ratio(0.5f), 0.5f);
}

TEST(TouchThreshold, RatioAboveHalfIsClampedToHalf) {
  EXPECT_FLOAT_EQ(*logic::sanitize_threshold_ratio(0.51f), 0.5f);
  EXPECT_FLOAT_EQ(*logic::sanitize_threshold_ratio(3.0f), 0.5f);
  EXPECT_FLOAT_EQ(*logic::sanitize_threshold_ratio(std::numeric_limits<float>::infinity()), 0.5f);
}

TEST(TouchThreshold, NonPositiveOrNanRatioIsRejected) {
  EXPECT_FALSE(logic::sanitize_threshold_ratio(0.0f).has_value());
  EXPECT_FALSE(logic::sanitize_threshold_ratio(-0.01f).has_value());
  EXPECT_FALSE(logic::sanitize_threshold_ratio(std::nanf("")).has_value());
}

TEST(TouchThreshold, BitsRoundTripExactly) {
  for (float r : {0.015f, 0.5f, 1e-6f, 0.123456f}) {
    EXPECT_EQ(logic::threshold_from_bits(logic::threshold_to_bits(r)), r);
  }
}

TEST(TouchThreshold, BitsAreTheIeeePattern) {
  // R4: the float is stored as its u32 bit pattern; 0.5f is 0x3F000000.
  EXPECT_EQ(logic::threshold_to_bits(0.5f), 0x3F000000u);
}

TEST(TouchThreshold, NvsKeysMatchRulingR4) {
  EXPECT_STREQ(logic::kNvsNamespace, "truck");
  EXPECT_STREQ(logic::kThresholdKeys[0], "thr0");
  EXPECT_STREQ(logic::kThresholdKeys[1], "thr1");
  EXPECT_STREQ(logic::kThresholdKeys[2], "thr2");
}

TEST(TouchWakeThreshold, IsBenchmarkTimesRatioRounded) {
  EXPECT_EQ(logic::touch_wake_threshold(30000, 0.015f), std::optional<uint32_t>(450));
  EXPECT_EQ(logic::touch_wake_threshold(12345, 0.02f), std::optional<uint32_t>(247));  // 246.9
}

TEST(TouchWakeThreshold, AtLeastOne) {
  EXPECT_EQ(logic::touch_wake_threshold(10, 0.015f), std::optional<uint32_t>(1));
}

TEST(TouchWakeThreshold, LargeRatioIsClamped) {
  EXPECT_EQ(logic::touch_wake_threshold(1000, 3.0f), std::optional<uint32_t>(500));
}

TEST(TouchWakeThreshold, NoBenchmarkOrBadRatioDoesNotArm) {
  EXPECT_EQ(logic::touch_wake_threshold(0, 0.015f), std::nullopt);
  EXPECT_EQ(logic::touch_wake_threshold(30000, 0.0f), std::nullopt);
  EXPECT_EQ(logic::touch_wake_threshold(30000, -0.5f), std::nullopt);
}
