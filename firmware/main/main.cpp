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
#include "sounds/sounds.hpp"

static const char* TAG = "truck";

// v0 bench harness: hardware up, rail on, console running, beacon rendered
// every 20 ms so the led/interior commands are visible. Task 11 replaces this
// with the ToyController loop.
namespace {
logic::Settings s_settings = logic::clamp_to_limits(logic::Settings{});
logic::Mixer s_mixer;
logic::BeaconRenderer s_beacon(s_settings.beacon_brightness, s_settings.interior_brightness);
}  // namespace

extern "C" void app_main(void) {
  ESP_LOGI(TAG, "truck v0");
  sounds::init();
  hw::power_init();
  hw::led_init();
  hw::audio_init(s_mixer);  // amp stays shut down until audio_set_amp(true)

  hw::rails_set(true);
  hw::audio_set_amp(true);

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
