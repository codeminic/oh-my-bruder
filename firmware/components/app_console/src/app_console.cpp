#include "app_console/app_console.hpp"

#include "commands.hpp"
#include "esp_console.h"
#include "esp_err.h"

namespace app_console {
namespace {

Context s_ctx{};

void (*const kGroups[])() = {
    register_power_commands,
    register_led_commands,
    register_audio_commands,
    register_touch_commands,
    register_accel_commands,
    register_hall_commands,
};

}  // namespace

const Context& ctx() { return s_ctx; }

void add_command(const char* name, const char* hint, const char* help, CommandFn fn) {
  esp_console_cmd_t cmd = {};
  cmd.command = name;
  cmd.help = help;
  cmd.hint = hint;
  cmd.func = fn;
  ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
}

void start(const Context& c) {
  s_ctx = c;
  esp_console_repl_t* repl = nullptr;
  esp_console_repl_config_t repl_cfg = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
  repl_cfg.prompt = "truck>";
  esp_console_dev_usb_serial_jtag_config_t dev_cfg = ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_console_new_repl_usb_serial_jtag(&dev_cfg, &repl_cfg, &repl));

  ESP_ERROR_CHECK(esp_console_register_help_command());
  for (auto group : kGroups) group();

  ESP_ERROR_CHECK(esp_console_start_repl(repl));
}

}  // namespace app_console
