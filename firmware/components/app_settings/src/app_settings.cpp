#include "app_settings/app_settings.hpp"

#include "esp_log.h"
#include "logic/stored_settings.hpp"
#include "logic/touch_threshold.hpp"
#include "nvs.h"

namespace app_settings {
namespace {

const char* TAG = "settings";

logic::StoredSettings read_store() {
  logic::StoredSettings st;
  nvs_handle_t h = 0;
  const esp_err_t err = nvs_open(logic::kNvsNamespace, NVS_READONLY, &h);
  if (err != ESP_OK) {
    // ESP_ERR_NVS_NOT_FOUND: nothing saved yet.
    if (err != ESP_ERR_NVS_NOT_FOUND) ESP_LOGW(TAG, "nvs_open: %s", esp_err_to_name(err));
    return st;
  }
  for (size_t z = 0; z < logic::kNumZones; ++z) {
    uint32_t bits = 0;
    if (nvs_get_u32(h, logic::kThresholdKeys[z], &bits) == ESP_OK) st.threshold_bits[z] = bits;
  }
  uint8_t twake = 0;
  if (nvs_get_u8(h, logic::kTouchWakeKey, &twake) == ESP_OK) st.touch_wake = twake;
  nvs_close(h);
  return st;
}

}  // namespace

logic::Settings load() {
  const logic::Settings s = logic::apply_stored(logic::Settings{}, read_store());
  ESP_LOGI(TAG, "thr %.4f/%.4f/%.4f, touch wake %s, hall %s", static_cast<double>(s.touch_threshold_ratio[0]),
           static_cast<double>(s.touch_threshold_ratio[1]), static_cast<double>(s.touch_threshold_ratio[2]),
           s.touch_wake_enabled ? "on" : "off", s.hall_fitted ? "fitted" : "accel fallback");
  return s;
}

}  // namespace app_settings
