#include "logic/tilt.hpp"

#include <cmath>

namespace logic {

namespace {
constexpr float kPickupCos = 0.906307787f;  // cos(25 deg)
constexpr float kImpulseG = 0.15f;
constexpr uint32_t kQuietMs = 1500;
constexpr uint32_t kStepPeriodMs = 100;

float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
}  // namespace

void TiltMonitor::set_reference(Vec3 g) { ref_ = g; }

bool TiltMonitor::picked_up(Vec3 a) const {
  float na = std::sqrt(dot(a, a));
  float nr = std::sqrt(dot(ref_, ref_));
  if (na <= 0.0f || nr <= 0.0f) return false;  // no usable direction
  return dot(a, ref_) / (na * nr) < kPickupCos;
}

int8_t AccelDirection::update(Vec3 a, uint32_t now_ms) {
  float dx = a.x - ref_.x;
  bool impulse = std::fabs(dx) > kImpulseG;
  if (moving_ && !impulse && now_ms - last_impulse_ms_ >= kQuietMs) moving_ = false;
  if (impulse) {
    last_impulse_ms_ = now_ms;
    if (!moving_) {
      moving_ = true;
      dir_ = dx > 0 ? 1 : -1;
      last_emit_ms_ = now_ms;
      return dir_;
    }
  }
  if (moving_ && now_ms - last_emit_ms_ >= kStepPeriodMs) {
    last_emit_ms_ = now_ms;
    return dir_;
  }
  return 0;
}

}  // namespace logic
