#include <cstdio>
#include <cstring>

#include "commands.hpp"
#include "hw/hw.hpp"

namespace app_console {
namespace {

int cmd_accel(int argc, char** argv) {
  if (argc == 2 && strcmp(argv[1], "clear") == 0) {
    hw::accel_clear_int();
  } else if (argc != 1) {
    printf("usage: accel [clear]\n");
    return 1;
  }
  const logic::Vec3 a = hw::accel_read();
  printf("accel x=%.3f y=%.3f z=%.3f g int=%d\n", static_cast<double>(a.x),
         static_cast<double>(a.y), static_cast<double>(a.z), hw::accel_int_pending() ? 1 : 0);
  return 0;
}

}  // namespace

void register_accel_commands() {
  add_command("accel", "[clear]",
              "Print the acceleration in g and the INT1 level; 'clear' releases the latch first",
              cmd_accel);
}

}  // namespace app_console
