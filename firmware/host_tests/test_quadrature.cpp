#include <gtest/gtest.h>

#include "logic/quadrature.hpp"

namespace {

// Feeds (a, b) states; the first call only latches the state.
int8_t step_to(logic::QuadratureDecoder& q, int state) {
  return q.on_edge((state & 2) != 0, (state & 1) != 0);
}

}  // namespace

TEST(Quadrature, ForwardSequenceGivesPlusOne) {
  logic::QuadratureDecoder q(false);
  EXPECT_EQ(step_to(q, 0b00), 0);
  EXPECT_EQ(step_to(q, 0b01), 1);
  EXPECT_EQ(step_to(q, 0b11), 1);
  EXPECT_EQ(step_to(q, 0b10), 1);
  EXPECT_EQ(step_to(q, 0b00), 1);
}

TEST(Quadrature, BackwardSequenceGivesMinusOne) {
  logic::QuadratureDecoder q(false);
  EXPECT_EQ(step_to(q, 0b00), 0);
  EXPECT_EQ(step_to(q, 0b10), -1);
  EXPECT_EQ(step_to(q, 0b11), -1);
  EXPECT_EQ(step_to(q, 0b01), -1);
  EXPECT_EQ(step_to(q, 0b00), -1);
}

TEST(Quadrature, SkippedStateIsZero) {
  logic::QuadratureDecoder q(false);
  step_to(q, 0b00);
  EXPECT_EQ(step_to(q, 0b11), 0);
}

TEST(Quadrature, InvertFlipsSign) {
  logic::QuadratureDecoder q(true);
  EXPECT_EQ(step_to(q, 0b00), 0);
  EXPECT_EQ(step_to(q, 0b01), -1);
  EXPECT_EQ(step_to(q, 0b00), 1);
}
