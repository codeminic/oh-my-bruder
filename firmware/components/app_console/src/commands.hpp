#pragma once
#include "app_console/app_console.hpp"

// Internal to app_console. To add a command: write its handler in the group's
// cmd_*.cpp and add one add_command() line to that group's register function.
// To add a group: create cmd_<group>.cpp with a register function, declare it
// here and list it in kGroups in app_console.cpp.
namespace app_console {

using CommandFn = int (*)(int argc, char** argv);
void add_command(const char* name, const char* hint, const char* help, CommandFn fn);
const Context& ctx();

void register_power_commands();  // vbat, rail, stay
void register_led_commands();    // led, interior
void register_audio_commands();  // play, loop
void register_touch_commands();  // touch raw, touch thr, twake
void register_accel_commands();  // accel
void register_hall_commands();   // hall

}  // namespace app_console
