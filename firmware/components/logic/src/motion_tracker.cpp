#include "logic/motion_tracker.hpp"

namespace logic {

namespace {
constexpr uint32_t kStopMs = 500;
constexpr uint32_t kSpeedWindowMs = 250;
constexpr uint32_t kReverseMs = 300;
}  // namespace

void MotionTracker::on_step(int8_t step, uint32_t now_ms) {
  if (step == 0) return;
  const int8_t sign = step > 0 ? 1 : -1;
  if (have_step_ && now_ms - last_step_ms_ >= kStopMs) run_sign_ = 0;  // gap: start a new run
  have_step_ = true;
  last_step_ms_ = now_ms;
  if (sign == run_sign_) {
    ++run_len_;
  } else {
    run_sign_ = sign;
    run_len_ = 1;
    run_start_ms_ = now_ms;
  }
  if (run_len_ < 2) return;  // not yet accepted

  if (!have_accepted_ || sign != accepted_sign_ || now_ms - last_accepted_ms_ >= kStopMs) {
    accepted_start_ms_ = run_start_ms_;  // new accepted run begins at its first raw step
  }
  have_accepted_ = true;
  accepted_sign_ = sign;
  last_accepted_ms_ = now_ms;
  ring_[ring_head_] = now_ms;
  ring_head_ = (ring_head_ + 1) % kRing;
  if (ring_count_ < kRing) ++ring_count_;
}

MotionState MotionTracker::state(uint32_t now_ms) const {
  MotionState s;
  if (!have_accepted_) return s;
  s.last_motion_ms = last_accepted_ms_;
  if (now_ms - last_accepted_ms_ >= kStopMs) return s;

  s.direction = accepted_sign_ > 0 ? Direction::Forward : Direction::Backward;
  size_t n = 0;
  for (size_t i = 0; i < ring_count_; ++i) {
    if (now_ms - ring_[i] < kSpeedWindowMs) ++n;
  }
  s.steps_per_s = static_cast<float>(n) / 0.25f;
  s.reversing = accepted_sign_ < 0 && now_ms - accepted_start_ms_ > kReverseMs;
  return s;
}

}  // namespace logic
