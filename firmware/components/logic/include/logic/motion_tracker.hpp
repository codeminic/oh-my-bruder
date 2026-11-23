#pragma once
#include <cstddef>
#include <cstdint>

namespace logic {

enum class Direction : uint8_t { Stopped, Forward, Backward };

struct MotionState {
  Direction direction = Direction::Stopped;
  float steps_per_s = 0;      // magnitude, averaged over the last 250 ms
  bool reversing = false;     // backward for > 300 ms; clears 500 ms after last backward step
  uint32_t last_motion_ms = 0;  // time of the last accepted step; 0 until the first one
};

// Turns decoder steps into direction/speed. A direction is accepted only after 2
// consecutive steps of the same sign with no gap of 500 ms or more between them;
// rejected steps change no accepted state (direction, speed, reversing, last_motion_ms).
class MotionTracker {
 public:
  void on_step(int8_t step, uint32_t now_ms);
  MotionState state(uint32_t now_ms) const;

 private:
  static constexpr size_t kRing = 16;
  int8_t run_sign_ = 0;
  uint32_t run_len_ = 0;
  uint32_t run_start_ms_ = 0;  // first raw step of the current same-sign run
  bool have_step_ = false;
  uint32_t last_step_ms_ = 0;  // previous raw (non-zero) step
  uint32_t accepted_start_ms_ = 0;  // start of the current accepted run (same sign, no stop gap)
  bool have_accepted_ = false;
  int8_t accepted_sign_ = 0;
  uint32_t last_accepted_ms_ = 0;
  uint32_t ring_[kRing] = {};
  size_t ring_count_ = 0;
  size_t ring_head_ = 0;  // next write slot
};

}  // namespace logic
