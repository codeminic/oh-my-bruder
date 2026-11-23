#include <cstdio>
#include <cstring>

#include "commands.hpp"
#include "hw/clock.hpp"

namespace app_console {
namespace {

struct ModeName {
  const char* name;
  logic::BeaconMode mode;
};

constexpr ModeName kModes[] = {
    {"off", logic::BeaconMode::Off},     {"rotate", logic::BeaconMode::Rotate},
    {"flash", logic::BeaconMode::FastFlash}, {"pulse", logic::BeaconMode::Pulse},
    {"dim", logic::BeaconMode::Dim},     {"fade", logic::BeaconMode::FadeOut},
};

int cmd_led(int argc, char** argv) {
  if (argc == 2) {
    for (const auto& m : kModes) {
      if (strcmp(argv[1], m.name) == 0) {
        xSemaphoreTake(ctx().beacon_mutex, portMAX_DELAY);
        ctx().beacon->set_mode(m.mode, hw::now_ms());
        xSemaphoreGive(ctx().beacon_mutex);
        printf("led=%s\n", m.name);
        return 0;
      }
    }
  }
  printf("usage: led off|rotate|flash|pulse|dim|fade\n");
  return 1;
}

int cmd_interior(int argc, char** argv) {
  const bool on = argc == 2 && strcmp(argv[1], "on") == 0;
  const bool off = argc == 2 && strcmp(argv[1], "off") == 0;
  if (!on && !off) {
    printf("usage: interior on|off\n");
    return 1;
  }
  xSemaphoreTake(ctx().beacon_mutex, portMAX_DELAY);
  ctx().beacon->set_interior(on, hw::now_ms());
  xSemaphoreGive(ctx().beacon_mutex);
  printf("interior=%s\n", argv[1]);
  return 0;
}

}  // namespace

void register_led_commands() {
  add_command("led", "off|rotate|flash|pulse|dim|fade", "Set the beacon mode", cmd_led);
  add_command("interior", "on|off", "Fade the interior light in or out", cmd_interior);
}

}  // namespace app_console
