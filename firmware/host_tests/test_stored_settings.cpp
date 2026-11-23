#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "logic/stored_settings.hpp"
#include "logic/touch_threshold.hpp"

using logic::apply_stored;
using logic::Settings;
using logic::StoredSettings;
using logic::threshold_to_bits;

TEST(StoredSettings, KeyNameMatchesRulingR4) { EXPECT_STREQ(logic::kTouchWakeKey, "twake"); }

TEST(StoredSettings, NothingStoredKeepsDefaults) {
  const Settings s = apply_stored(Settings{}, StoredSettings{});
  for (float r : s.touch_threshold_ratio) EXPECT_FLOAT_EQ(r, 0.015f);
  EXPECT_FALSE(s.touch_wake_enabled);
}

TEST(StoredSettings, AppliesStoredThresholdsPerZone) {
  StoredSettings st;
  st.threshold_bits[0] = threshold_to_bits(0.02f);
  st.threshold_bits[2] = threshold_to_bits(0.05f);
  const Settings s = apply_stored(Settings{}, st);
  EXPECT_FLOAT_EQ(s.touch_threshold_ratio[0], 0.02f);
  EXPECT_FLOAT_EQ(s.touch_threshold_ratio[1], 0.015f);
  EXPECT_FLOAT_EQ(s.touch_threshold_ratio[2], 0.05f);
}

TEST(StoredSettings, GarbageThresholdKeepsBaseAndLargeOneIsClamped) {
  StoredSettings st;
  st.threshold_bits[0] = threshold_to_bits(std::numeric_limits<float>::quiet_NaN());
  st.threshold_bits[1] = threshold_to_bits(-0.1f);
  st.threshold_bits[2] = threshold_to_bits(3.0f);
  const Settings s = apply_stored(Settings{}, st);
  EXPECT_FLOAT_EQ(s.touch_threshold_ratio[0], 0.015f);
  EXPECT_FLOAT_EQ(s.touch_threshold_ratio[1], 0.015f);
  EXPECT_FLOAT_EQ(s.touch_threshold_ratio[2], logic::kMaxThresholdRatio);
}

TEST(StoredSettings, TouchWakeNonZeroIsOnZeroIsOff) {
  StoredSettings st;
  st.touch_wake = 1;
  EXPECT_TRUE(apply_stored(Settings{}, st).touch_wake_enabled);
  st.touch_wake = 7;
  EXPECT_TRUE(apply_stored(Settings{}, st).touch_wake_enabled);
  Settings base;
  base.touch_wake_enabled = true;
  st.touch_wake = 0;
  EXPECT_FALSE(apply_stored(base, st).touch_wake_enabled);
}

TEST(StoredSettings, ResultIsClampedToLimits) {
  Settings base;
  base.volume = 2.0f;
  base.beacon_brightness = 1.0f;
  const Settings s = apply_stored(base, StoredSettings{});
  EXPECT_FLOAT_EQ(s.volume, logic::kMaxVolume);
  EXPECT_FLOAT_EQ(s.beacon_brightness, logic::kMaxBeaconBrightness);
}
