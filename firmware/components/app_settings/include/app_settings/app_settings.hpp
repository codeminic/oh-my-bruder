#pragma once
#include "logic/settings.hpp"

namespace app_settings {

// Settings{} with the values persisted in NVS (ruling R4: namespace "truck",
// thr0..thr2 and twake) applied, then clamp_to_limits. Missing or unreadable
// keys keep their defaults. nvs_flash_init() must have run.
logic::Settings load();

}  // namespace app_settings
