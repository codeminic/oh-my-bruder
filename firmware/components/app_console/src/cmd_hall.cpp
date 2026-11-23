#include <cstdio>

#include "commands.hpp"
#include "console_io.hpp"
#include "hw/clock.hpp"
#include "hw/hw.hpp"
#include "logic/motion_tracker.hpp"

namespace app_console {
namespace {

constexpr uint32_t kPollMs = 20;
constexpr uint32_t kPrintEvery = 10;  // 10 x 20 ms = 5 Hz

const char* direction_name(logic::Direction d) {
  switch (d) {
    case logic::Direction::Forward: return "Forward";
    case logic::Direction::Backward: return "Backward";
    case logic::Direction::Stopped: break;
  }
  return "Stopped";
}

int cmd_hall(int argc, char**) {
  if (argc != 1) {
    printf("usage: hall\n");
    return 1;
  }
  // Ruling R12: the console keeps its own tracker and drains the ring itself.
  // Carry-over 8: the main loop's tracker is the owner of hall edges; while this
  // command runs it steals them (the controller sees no wheel motion). Bench only.
  static logic::MotionTracker tracker;
  printf("hall: press any key to stop\n");
  uint32_t n = 0;
  run_until_key(kPollMs, [&] {
    hw::hall_poll(tracker);
    if (n++ % kPrintEvery != 0) return;
    const logic::MotionState s = tracker.state(hw::now_ms());
    printf("hall dir=%s steps_per_s=%.1f reversing=%d last_motion_ms=%u overflows=%u\n",
           direction_name(s.direction), static_cast<double>(s.steps_per_s), s.reversing ? 1 : 0,
           static_cast<unsigned>(s.last_motion_ms), static_cast<unsigned>(hw::hall_overflows()));
  });
  return 0;
}

}  // namespace

void register_hall_commands() {
  add_command("hall", nullptr, "Print the wheel MotionState at 5 Hz (any key stops). Steals the hall edges from "
              "the main loop while it runs", cmd_hall);
}

}  // namespace app_console
