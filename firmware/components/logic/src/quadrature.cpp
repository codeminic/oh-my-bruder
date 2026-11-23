#include "logic/quadrature.hpp"

namespace logic {

int8_t QuadratureDecoder::on_edge(bool a, bool b) {
  // (a,b) = 00, 01, 11, 10 -> cycle position 0, 1, 2, 3
  static const uint8_t kPos[4] = {0, 1, 3, 2};  // indexed by (a << 1) | b
  const uint8_t pos = kPos[(a ? 2 : 0) | (b ? 1 : 0)];
  if (!have_prev_) {
    have_prev_ = true;
    prev_pos_ = pos;
    return 0;
  }
  const uint8_t diff = static_cast<uint8_t>((pos - prev_pos_) & 3);
  prev_pos_ = pos;
  int8_t step = 0;
  if (diff == 1) step = 1;
  else if (diff == 3) step = -1;
  return invert_ ? static_cast<int8_t>(-step) : step;
}

}  // namespace logic
