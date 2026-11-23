#include <gtest/gtest.h>

#include "logic/settings.hpp"

TEST(Settings, DefaultsAreWithinLimits) {
  logic::Settings s;
  EXPECT_FLOAT_EQ(s.volume, logic::kMaxVolume);
  EXPECT_EQ(s.battery_warn_mv, 3300u);
  EXPECT_EQ(s.battery_cut_mv, 3000u);
}
TEST(Settings, ClampCannotExceedCompileTimeCaps) {
  logic::Settings s; s.volume = 2.0f; s.beacon_brightness = 1.0f; s.interior_brightness = 0.5f;
  auto c = logic::clamp_to_limits(s);
  EXPECT_FLOAT_EQ(c.volume, logic::kMaxVolume);
  EXPECT_FLOAT_EQ(c.beacon_brightness, 0.25f);
  EXPECT_FLOAT_EQ(c.interior_brightness, 0.10f);
}
TEST(Settings, ClampAllowsLowerAndFloorsAtZero) {
  logic::Settings s; s.volume = 0.1f; s.beacon_brightness = -1.0f;
  auto c = logic::clamp_to_limits(s);
  EXPECT_FLOAT_EQ(c.volume, 0.1f);
  EXPECT_FLOAT_EQ(c.beacon_brightness, 0.0f);
}
