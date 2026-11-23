#pragma once
#include <atomic>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "logic/beacon.hpp"
#include "logic/mixer.hpp"
#include "logic/settings.hpp"

namespace app_console {

// What the commands act on. The objects must outlive the console.
struct Context {
  logic::Mixer* mixer;              // every call made under hw::audio_lock()
  logic::BeaconRenderer* beacon;    // every call made under beacon_mutex
  SemaphoreHandle_t beacon_mutex;
  const logic::Settings* settings;  // read only (vbat divider ratio)
  std::atomic<bool>* keep_awake;    // `stay on|off`; the main loop passes it to the controller
};

// Registers every command group and starts the esp_console REPL on USB-Serial-JTAG.
void start(const Context& ctx);

}  // namespace app_console
