#pragma once
#include <cstdint>

#include "esp_timer.h"

namespace hw {

// The one clock every logic call uses. Wraps after about 49 days; logic
// compares with unsigned differences, so that is harmless.
inline uint32_t now_ms() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

}  // namespace hw
