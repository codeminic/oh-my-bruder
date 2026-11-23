#pragma once
#include "logic/mixer.hpp"
#include "logic/toy_controller.hpp"

namespace sounds {
// 16-bit signed mono PCM at 22 050 Hz, embedded in flash.
const logic::Clip& clip(logic::SoundId id);
}  // namespace sounds
