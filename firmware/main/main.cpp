#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "truck";

extern "C" void app_main(void) {
  ESP_LOGI(TAG, "truck v0");
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
