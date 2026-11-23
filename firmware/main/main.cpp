#include "app_console/app_console.hpp"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hw/clock.hpp"
#include "hw/hw.hpp"
#include "logic/beacon.hpp"
#include "logic/mixer.hpp"
#include "logic/settings.hpp"
#include "nvs_flash.h"
#include "sounds/sounds.hpp"

static const char* TAG = "truck";

// v0 bench harness: hardware up, rail on, console running, beacon rendered
// every 20 ms so the led/interior commands are visible. Task 11 replaces this
// with the ToyController loop.
namespace {
logic::Settings s_settings = logic::clamp_to_limits(logic::Settings{});
logic::Mixer s_mixer;
logic::BeaconRenderer s_beacon(s_settings.beacon_brightness, s_settings.interior_brightness);

// Once at boot. A full partition or a layout from a newer NVS version cannot
// be used as is, so it is erased and initialised again.
void nvs_init() {
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_LOGW(TAG, "NVS: %s, erasing", esp_err_to_name(err));
    ESP_ERROR_CHECK(nvs_flash_erase());
    err = nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);
}
}  // namespace

extern "C" void app_main(void) {
  ESP_LOGI(TAG, "truck v0");
  nvs_init();
  sounds::init();
  hw::power_init();
  hw::led_init();
  hw::audio_init(s_mixer);  // amp stays shut down until audio_set_amp(true)

  hw::rails_set(true);
  hw::audio_set_amp(true);

  hw::touch_init();
  hw::accel_init();                    // always-on 3V3; logs and continues if absent
  hw::hall_init(s_settings.hall_invert);  // after the rail: pull-ups are on 3V3_SW

  SemaphoreHandle_t beacon_mutex = xSemaphoreCreateMutex();
  configASSERT(beacon_mutex);
  app_console::start({&s_mixer, &s_beacon, beacon_mutex, &s_settings});

  logic::Rgb px[logic::kNumPixels];
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    xSemaphoreTake(beacon_mutex, portMAX_DELAY);
    s_beacon.render(hw::now_ms(), px);
    xSemaphoreGive(beacon_mutex);
    hw::led_show(px);
    vTaskDelayUntil(&last, pdMS_TO_TICKS(20));
  }
}
