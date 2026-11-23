#pragma once
#include <cstdint>

#include "logic/toy_controller.hpp"

namespace logic {

// What woke the chip, as the hardware layer reports it (esp_sleep wake-up cause).
enum class WakeSource : uint8_t { Ext0, Touchpad, Other };

// Ext0 (ACCEL_INT) -> Motion, Touchpad (TOUCH1) -> Touch, anything else
// (power-on, reset, flash) -> ColdBoot.
WakeReason wake_reason_from(WakeSource s);

}  // namespace logic
