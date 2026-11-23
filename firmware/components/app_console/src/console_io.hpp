#pragma once
#include <cstdint>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Internal to app_console: lets a command stream output until the user
// presses any key on the console.
namespace app_console {

// Puts the console's stdin into non-blocking mode for its lifetime. On
// destruction it swallows the rest of what was typed (so a stray Enter does not
// reach the prompt) and restores blocking mode.
class KeyWatch {
 public:
  KeyWatch();
  ~KeyWatch();
  KeyWatch(const KeyWatch&) = delete;
  KeyWatch& operator=(const KeyWatch&) = delete;
  bool pressed();  // true once any byte has arrived

 private:
  int fd_;
  int saved_flags_;
  bool pressed_ = false;
};

// Calls tick() every period_ms until a key arrives.
template <typename F>
void run_until_key(uint32_t period_ms, F&& tick) {
  KeyWatch keys;
  TickType_t last = xTaskGetTickCount();
  while (!keys.pressed()) {
    tick();
    vTaskDelayUntil(&last, pdMS_TO_TICKS(period_ms));
  }
}

}  // namespace app_console
