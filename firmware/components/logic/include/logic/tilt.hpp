#pragma once
#include <cstdint>

namespace logic {

struct Vec3 {
  float x, y, z;  // in g; chassis +x = forward
};

// Detects the truck being lifted/tilted away from its standstill gravity reference.
class TiltMonitor {
 public:
  void set_reference(Vec3 g);
  // True when the angle between a and the reference is greater than 25 degrees.
  bool picked_up(Vec3 a) const;

 private:
  Vec3 ref_{0, 0, 1};
};

// Direction fallback when no hall sensors are fitted. The first x impulse after
// standstill fixes the direction; it holds until 1.5 s pass with no impulse.
class AccelDirection {
 public:
  void set_reference(Vec3 g) { ref_ = g; }
  // +1 / -1 at most every 100 ms while moving, otherwise 0. Called every 10 ms.
  int8_t update(Vec3 a, uint32_t now_ms);

 private:
  Vec3 ref_{0, 0, 1};
  bool moving_ = false;
  int8_t dir_ = 0;
  uint32_t last_impulse_ms_ = 0;
  uint32_t last_emit_ms_ = 0;
};

}  // namespace logic
