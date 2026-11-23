#include <atomic>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "hw/hw.hpp"
#include "hw/pins.hpp"
#include "logic/quadrature.hpp"
#include "logic/spsc_ring.hpp"
#include "pin_routing.hpp"
#include "soc/gpio_reg.h"
#include "soc/soc.h"

namespace hw {
namespace {

const char* TAG = "hw.hall";

// Ruling R12: the ISR must not touch MotionTracker (not ISR-safe). It only
// records the pin levels and the time; hall_poll() does the decoding.
struct HallEdge {
  uint32_t t_ms;
  uint8_t ab;      // bit 1 = HALL_A, bit 0 = HALL_B
  bool resync;     // restart the decoder and latch this state (init, rail on)
};

// 128 entries: at the 5 Hz console print rate (polled every 20 ms) and the
// main loop's 10 ms tick this is far beyond any push speed.
constexpr size_t kRingSize = 128;
static_assert(pins::kHallA < 32 && pins::kHallB < 32, "both hall pins must be in GPIO_IN_REG");

logic::SpscRing<HallEdge, kRingSize> s_ring;  // .bss is DRAM, so the ISR can use it
logic::QuadratureDecoder s_decoder(false);    // consumer side only
bool s_invert = false;
SemaphoreHandle_t s_consumer = nullptr;       // serialises hall_poll callers
std::atomic<bool> s_ready{false};
// True between hall_detach_pins() and hall_attach_pins(): the pin interrupts are
// off, so the calling task may act as the ring's producer. Task context only.
std::atomic<bool> s_detached{false};

[[gnu::always_inline]] inline uint8_t read_ab() {
  const uint32_t in = REG_READ(GPIO_IN_REG);  // one read: a and b are coherent
  return static_cast<uint8_t>((((in >> pins::kHallA) & 1u) << 1) | ((in >> pins::kHallB) & 1u));
}

[[gnu::always_inline]] inline uint32_t isr_now_ms() {
  // esp_timer_get_time is in IRAM and the 64-bit divide is in ROM, so this is
  // safe with the flash cache disabled (hw/clock.hpp's now_ms is not IRAM).
  return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

void IRAM_ATTR hall_isr(void*) {
  s_ring.push({isr_now_ms(), read_ab(), false});
}

void input_any_edge(gpio_num_t pin) {
  const gpio_config_t cfg = {
      .pin_bit_mask = 1ULL << pin,
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,      // 10 kΩ pull-ups on 3V3_SW
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_ANYEDGE,
  };
  ESP_ERROR_CHECK(gpio_config(&cfg));
}

}  // namespace

namespace detail {

void hall_detach_pins() {
  if (!s_ready.load() || s_detached.load()) return;
  ESP_ERROR_CHECK(gpio_intr_disable(pins::kHallA));
  ESP_ERROR_CHECK(gpio_intr_disable(pins::kHallB));
  s_detached.store(true);
}

void hall_attach_pins() {
  // Only after a matching detach: then both pin interrupts are off, so this
  // task is the only producer for the moment and may push the resync sample.
  // A second attach (e.g. `rail on` while on) returns here and never races the ISR.
  if (!s_ready.load() || !s_detached.load()) return;
  s_ring.push({isr_now_ms(), read_ab(), true});
  ESP_ERROR_CHECK(gpio_set_intr_type(pins::kHallA, GPIO_INTR_ANYEDGE));
  ESP_ERROR_CHECK(gpio_set_intr_type(pins::kHallB, GPIO_INTR_ANYEDGE));
  ESP_ERROR_CHECK(gpio_intr_enable(pins::kHallA));
  ESP_ERROR_CHECK(gpio_intr_enable(pins::kHallB));
  s_detached.store(false);
}

}  // namespace detail

void hall_init(bool invert) {
  if (s_ready.load()) return;
  s_invert = invert;
  s_decoder = logic::QuadratureDecoder(invert);
  s_consumer = xSemaphoreCreateMutex();
  configASSERT(s_consumer);

  input_any_edge(pins::kHallA);
  input_any_edge(pins::kHallB);
  ESP_ERROR_CHECK(gpio_intr_disable(pins::kHallA));
  ESP_ERROR_CHECK(gpio_intr_disable(pins::kHallB));

  const esp_err_t err = gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
  if (err == ESP_ERR_INVALID_STATE) {
    ESP_LOGW(TAG, "GPIO ISR service already installed; it must have been installed IRAM-safe");
  } else {
    ESP_ERROR_CHECK(err);
  }
  ESP_ERROR_CHECK(gpio_isr_handler_add(pins::kHallA, hall_isr, nullptr));
  ESP_ERROR_CHECK(gpio_isr_handler_add(pins::kHallB, hall_isr, nullptr));

  // Latch the current levels so the first real edge already counts.
  s_ring.push({isr_now_ms(), read_ab(), true});
  s_ready.store(true);
  ESP_ERROR_CHECK(gpio_intr_enable(pins::kHallA));
  ESP_ERROR_CHECK(gpio_intr_enable(pins::kHallB));
  ESP_LOGI(TAG, "hall on GPIO%d/%d, invert=%d", pins::kHallA, pins::kHallB, invert);
}

void hall_poll(logic::MotionTracker& tracker) {
  if (!s_ready.load()) return;
  xSemaphoreTake(s_consumer, portMAX_DELAY);
  HallEdge e{};
  while (s_ring.pop(e)) {
    const bool a = (e.ab & 2u) != 0;
    const bool b = (e.ab & 1u) != 0;
    if (e.resync) {
      s_decoder = logic::QuadratureDecoder(s_invert);
      s_decoder.on_edge(a, b);  // first call only latches
      continue;
    }
    const int8_t step = s_decoder.on_edge(a, b);
    if (step != 0) tracker.on_step(step, e.t_ms);
  }
  xSemaphoreGive(s_consumer);
}

uint32_t hall_overflows() { return s_ring.overflows(); }

}  // namespace hw
