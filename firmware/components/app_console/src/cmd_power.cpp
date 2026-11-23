#include <cstdio>
#include <cstring>

#include "commands.hpp"
#include "hw/hw.hpp"

namespace app_console {
namespace {

int cmd_vbat(int, char**) {
  const uint32_t mv = hw::read_vbat_mv(ctx().settings->vbat_divider_ratio);
  printf("vbat=%umV\n", static_cast<unsigned>(mv));
  return 0;
}

int cmd_rail(int argc, char** argv) {
  if (argc == 2 && strcmp(argv[1], "on") == 0) {
    hw::release_pin_holds();
    hw::rails_set(true);
    hw::audio_set_amp(true);
  } else if (argc == 2 && strcmp(argv[1], "off") == 0) {
    hw::audio_set_amp(false);
    hw::rails_set(false);  // drives and holds the 3V3_SW pins low first
  } else {
    printf("usage: rail on|off\n");
    return 1;
  }
  printf("rail=%s\n", argv[1]);
  return 0;
}

int cmd_stay(int argc, char** argv) {
  if (argc == 2 && strcmp(argv[1], "on") == 0) {
    ctx().keep_awake->store(true);
  } else if (argc == 2 && strcmp(argv[1], "off") == 0) {
    ctx().keep_awake->store(false);
  } else if (argc != 1) {
    printf("usage: stay [on|off]\n");
    return 1;
  }
  const bool on = ctx().keep_awake->load();
  printf("stay=%s (%s)\n", on ? "on" : "off",
         on ? "no idle fade or sleep until `stay off` or reset"
            : "fades and sleeps after 90 s without a tap or wheel motion");
  return 0;
}

}  // namespace

void register_power_commands() {
  add_command("vbat", nullptr, "Read the battery voltage", cmd_vbat);
  add_command("rail", "on|off", "Switch 3V3_SW (and the amp) on or off", cmd_rail);
  add_command("stay", "[on|off]",
              "Bench keep-awake (RAM only, off after reset): on stops the 90 s idle fade and "
              "sleep; a battery cut still sleeps",
              cmd_stay);
}

}  // namespace app_console
