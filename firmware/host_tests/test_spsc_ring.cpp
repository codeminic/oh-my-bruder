#include <gtest/gtest.h>

#include <cstdint>

#include "logic/spsc_ring.hpp"

namespace {

struct Edge {
  uint32_t t;
  uint8_t ab;
};

}  // namespace

TEST(SpscRing, EmptyPopReturnsFalse) {
  logic::SpscRing<Edge, 4> r;
  Edge e{};
  EXPECT_FALSE(r.pop(e));
  EXPECT_EQ(r.size(), 0u);
  EXPECT_EQ(r.overflows(), 0u);
}

TEST(SpscRing, PopsInPushOrder) {
  logic::SpscRing<Edge, 4> r;
  EXPECT_TRUE(r.push({10, 1}));
  EXPECT_TRUE(r.push({20, 3}));
  EXPECT_EQ(r.size(), 2u);
  Edge e{};
  ASSERT_TRUE(r.pop(e));
  EXPECT_EQ(e.t, 10u);
  EXPECT_EQ(e.ab, 1);
  ASSERT_TRUE(r.pop(e));
  EXPECT_EQ(e.t, 20u);
  EXPECT_EQ(e.ab, 3);
  EXPECT_FALSE(r.pop(e));
}

TEST(SpscRing, FullRingDropsNewestAndCountsOverflow) {
  logic::SpscRing<Edge, 4> r;
  for (uint32_t i = 0; i < 4; ++i) EXPECT_TRUE(r.push({i, 0}));
  EXPECT_FALSE(r.push({99, 0}));
  EXPECT_FALSE(r.push({100, 0}));
  EXPECT_EQ(r.overflows(), 2u);
  EXPECT_EQ(r.size(), 4u);
  Edge e{};
  for (uint32_t i = 0; i < 4; ++i) {
    ASSERT_TRUE(r.pop(e));
    EXPECT_EQ(e.t, i);  // the oldest entries survive; the dropped ones never appear
  }
  EXPECT_FALSE(r.pop(e));
}

TEST(SpscRing, WrapsAroundManyTimes) {
  logic::SpscRing<Edge, 4> r;
  Edge e{};
  for (uint32_t i = 0; i < 1000; ++i) {
    ASSERT_TRUE(r.push({i, 0}));
    ASSERT_TRUE(r.push({i + 5000, 0}));
    ASSERT_TRUE(r.pop(e));
    EXPECT_EQ(e.t, i);
    ASSERT_TRUE(r.pop(e));
    EXPECT_EQ(e.t, i + 5000);
  }
  EXPECT_EQ(r.overflows(), 0u);
}

TEST(SpscRing, SpaceFreedByPopIsReusable) {
  logic::SpscRing<Edge, 4> r;
  for (uint32_t i = 0; i < 4; ++i) r.push({i, 0});
  Edge e{};
  ASSERT_TRUE(r.pop(e));
  EXPECT_TRUE(r.push({7, 0}));
  EXPECT_EQ(r.overflows(), 0u);
}
