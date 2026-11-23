#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>

#include "commands.hpp"
#include "console_io.hpp"
#include "hw/hw.hpp"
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

}  // namespace

void register_touch_commands() {
  add_command("touch", "raw | thr [<zone> <ratio>]",
              "Stream smoothed touch values at 10 Hz (any key stops), or show/save a zone's "
              "threshold ratio in NVS",
              cmd_touch);
}

}  // namespace app_console
