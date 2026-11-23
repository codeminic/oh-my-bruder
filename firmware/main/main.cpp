#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sounds/sounds.hpp"

static const char* TAG = "truck";

extern "C" void app_main(void) {
  ESP_LOGI(TAG, "truck v0");
  sounds::init();
  ESP_LOGI(TAG, "horn clip: %u samples", (unsigned)sounds::clip(logic::SoundId::Horn).len);
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
