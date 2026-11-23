#pragma once
#include <cstdint>

namespace logic {

// Gray-code quadrature decoder. Forward is 00 -> 01 -> 11 -> 10 -> 00 (a is the high bit).
class QuadratureDecoder {
 public:
  explicit QuadratureDecoder(bool invert) : invert_(invert) {}
  // +1 forward, -1 backward, 0 for no change or an invalid (skipped) transition.
  // The first call only latches the state and returns 0.
  int8_t on_edge(bool a, bool b);

 private:
  bool invert_;
  bool have_prev_ = false;
  uint8_t prev_pos_ = 0;  // position in the Gray cycle, 0..3
};

}  // namespace logic
