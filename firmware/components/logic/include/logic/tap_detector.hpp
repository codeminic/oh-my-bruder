#pragma once
#include <cstdint>

namespace logic {

struct TapConfig {
  float threshold_ratio;           // touched when raw > baseline * (1 + ratio)
  float release_hysteresis = 0.6f; // released when raw < baseline * (1 + ratio * 0.6)
  uint32_t min_touch_ms = 40;
  uint32_t max_touch_ms = 1500;
};

// Capacitive tap detector for one zone. The ESP32-S3 raw value rises when touched.
class TapDetector {
 public:
  explicit TapDetector(TapConfig cfg);
  void reset(uint32_t raw);                    // sets baseline = raw (call on every wake)
  bool update(uint32_t now_ms, uint32_t raw);  // true exactly once per valid tap, on release
  bool touched() const { return touched_; }
  uint32_t baseline() const { return static_cast<uint32_t>(baseline_ + 0.5f); }

 private:
  TapConfig cfg_;
  float baseline_ = 0.0f;
  bool touched_ = false;
  uint32_t touch_start_ms_ = 0;
};

}  // namespace logic
