#include "logic/tap_detector.hpp"

namespace logic {

namespace {
constexpr float kAlphaSlow = 1.0f / 64.0f;  // normal baseline tracking
constexpr float kAlphaFast = 1.0f / 4.0f;   // pull-down when raw is below baseline
}  // namespace

TapDetector::TapDetector(TapConfig cfg) : cfg_(cfg) {}

void TapDetector::reset(uint32_t raw) {
  baseline_ = static_cast<float>(raw);
  touched_ = false;
  touch_start_ms_ = 0;
}

bool TapDetector::update(uint32_t now_ms, uint32_t raw_u) {
  const float raw = static_cast<float>(raw_u);
  const float touch_thr = baseline_ * (1.0f + cfg_.threshold_ratio);
  const float release_thr = baseline_ * (1.0f + cfg_.threshold_ratio * cfg_.release_hysteresis);

  bool fired = false;
  if (!touched_) {
    if (raw > touch_thr) {
      touched_ = true;
      touch_start_ms_ = now_ms;
      return false;  // baseline frozen at touch onset
    }
  } else {
    const uint32_t dur = now_ms - touch_start_ms_;
    if (raw < release_thr) {
      fired = dur >= cfg_.min_touch_ms && dur <= cfg_.max_touch_ms;
      touched_ = false;
    } else if (dur > cfg_.max_touch_ms) {
      // Resting hand: let the baseline rise toward the held value. If it overtakes the
      // release threshold the contact ends above, and since dur > max it never fires.
      baseline_ += (raw - baseline_) * kAlphaSlow;
      return false;
    } else {
      return false;
    }
  }

  baseline_ += (raw - baseline_) * (raw < baseline_ ? kAlphaFast : kAlphaSlow);
  return fired;
}

}  // namespace logic
