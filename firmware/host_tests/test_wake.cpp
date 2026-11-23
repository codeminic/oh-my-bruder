#include <gtest/gtest.h>

#include "logic/wake.hpp"

using logic::WakeReason;
using logic::WakeSource;
using logic::wake_reason_from;

TEST(Wake, Ext0IsMotion) { EXPECT_EQ(wake_reason_from(WakeSource::Ext0), WakeReason::Motion); }
TEST(Wake, TouchpadIsTouch) {
  EXPECT_EQ(wake_reason_from(WakeSource::Touchpad), WakeReason::Touch);
}
TEST(Wake, AnythingElseIsColdBoot) {
  EXPECT_EQ(wake_reason_from(WakeSource::Other), WakeReason::ColdBoot);
}
