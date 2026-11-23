#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>

#include "commands.hpp"
#include "console_io.hpp"
#include "hw/hw.hpp"
#include "logic/stored_settings.hpp"
#include "logic/touch_threshold.hpp"
#include "nvs.h"

namespace app_console {
namespace {

constexpr uint32_t kRawPeriodMs = 100;  // 10 Hz
constexpr logic::Zone kZones[] = {logic::Zone::Roof, logic::Zone::BackLeft, logic::Zone::BackRight};

int usage() {
  printf("usage: touch raw | touch thr [<zone> <ratio>]  (zone 0-2|roof|left|right, ratio (0,0.5])\n");
  return 1;
}

int touch_raw() {
  printf("touch (smoothed): press any key to stop\n");
  run_until_key(kRawPeriodMs, [] {
    printf("touch (smoothed) roof=%u left=%u right=%u\n",
           static_cast<unsigned>(hw::touch_read_raw(logic::Zone::Roof)),
           static_cast<unsigned>(hw::touch_read_raw(logic::Zone::BackLeft)),
           static_cast<unsigned>(hw::touch_read_raw(logic::Zone::BackRight)));
  });
  return 0;
}

// Stored value for a zone, or nullopt if the key is missing or holds garbage.
std::optional<float> stored_ratio(nvs_handle_t h, logic::Zone z) {
  uint32_t bits = 0;
  if (nvs_get_u32(h, logic::kThresholdKeys[static_cast<size_t>(z)], &bits) != ESP_OK) {
    return std::nullopt;
  }
  return logic::sanitize_threshold_ratio(logic::threshold_from_bits(bits));
}

int touch_thr_show() {
  nvs_handle_t h = 0;
  const bool open = nvs_open(logic::kNvsNamespace, NVS_READONLY, &h) == ESP_OK;
  for (logic::Zone z : kZones) {
    const size_t i = static_cast<size_t>(z);
    const std::optional<float> r = open ? stored_ratio(h, z) : std::nullopt;
    const float shown = r ? *r : ctx().settings->touch_threshold_ratio[i];
    printf("%s %s=%.4f (%s)\n", logic::kThresholdKeys[i], logic::zone_name(z),
           static_cast<double>(shown), r ? "nvs" : "default");
  }
  if (open) nvs_close(h);
  return 0;
}

int touch_thr_set(const char* zone_arg, const char* ratio_arg) {
  const std::optional<logic::Zone> z = logic::parse_zone(zone_arg);
  char* end = nullptr;
  const float parsed = strtof(ratio_arg, &end);
  const std::optional<float> ratio =
      (end != ratio_arg && *end == '\0') ? logic::sanitize_threshold_ratio(parsed) : std::nullopt;
  if (!z || !ratio) return usage();

  const size_t i = static_cast<size_t>(*z);
  nvs_handle_t h = 0;
  esp_err_t err = nvs_open(logic::kNvsNamespace, NVS_READWRITE, &h);
  if (err == ESP_OK) {
    err = nvs_set_u32(h, logic::kThresholdKeys[i], logic::threshold_to_bits(*ratio));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
  }
  if (err != ESP_OK) {
    printf("touch thr: NVS write failed: %s\n", esp_err_to_name(err));
    return 1;
  }
  printf("%s %s=%.4f saved\n", logic::kThresholdKeys[i], logic::zone_name(*z),
         static_cast<double>(*ratio));
  return 0;
}

int cmd_touch(int argc, char** argv) {
  if (argc == 2 && strcmp(argv[1], "raw") == 0) return touch_raw();
  if (argc == 2 && strcmp(argv[1], "thr") == 0) return touch_thr_show();
  if (argc == 4 && strcmp(argv[1], "thr") == 0) return touch_thr_set(argv[2], argv[3]);
  return usage();
}

int twake_usage() {
  printf("usage: twake [on|off]\n");
  return 1;
}

int twake_show() {
  nvs_handle_t h = 0;
  uint8_t v = 0;
  const bool open = nvs_open(logic::kNvsNamespace, NVS_READONLY, &h) == ESP_OK;
  const bool stored = open && nvs_get_u8(h, logic::kTouchWakeKey, &v) == ESP_OK;
  if (open) nvs_close(h);
  const bool on = stored ? v != 0 : ctx().settings->touch_wake_enabled;
  printf("%s=%s (%s), running with %s\n", logic::kTouchWakeKey, on ? "on" : "off",
         stored ? "nvs" : "default", ctx().settings->touch_wake_enabled ? "on" : "off");
  return 0;
}

int twake_set(bool on) {
  nvs_handle_t h = 0;
  esp_err_t err = nvs_open(logic::kNvsNamespace, NVS_READWRITE, &h);
  if (err == ESP_OK) {
    err = nvs_set_u8(h, logic::kTouchWakeKey, on ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
  }
  if (err != ESP_OK) {
    printf("twake: NVS write failed: %s\n", esp_err_to_name(err));
    return 1;
  }
  printf("%s=%s saved (takes effect from the next boot or wake)\n", logic::kTouchWakeKey,
         on ? "on" : "off");
  return 0;
}

int cmd_twake(int argc, char** argv) {
  if (argc == 1) return twake_show();
  if (argc == 2 && strcmp(argv[1], "on") == 0) return twake_set(true);
  if (argc == 2 && strcmp(argv[1], "off") == 0) return twake_set(false);
  return twake_usage();
}

}  // namespace

void register_touch_commands() {
  add_command("touch", "raw | thr [<zone> <ratio>]",
              "Stream smoothed touch values at 10 Hz (any key stops), or show/save a zone's "
              "threshold ratio in NVS",
              cmd_touch);
  add_command("twake", "[on|off]",
              "Show, or save in NVS, whether the roof pad (TOUCH1) wakes the truck from deep sleep",
              cmd_twake);
}

}  // namespace app_console
