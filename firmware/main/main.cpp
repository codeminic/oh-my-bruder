#include <atomic>

#include "app_console/app_console.hpp"
#include "app_settings/app_settings.hpp"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hw/clock.hpp"
#include "hw/hw.hpp"
#include "logic/beacon.hpp"
#include "logic/command_applier.hpp"
#include "logic/mixer.hpp"
#include "logic/settings.hpp"
#include "logic/truck_loop.hpp"
#include "nvs_flash.h"
#include "sounds/sounds.hpp"

static const char* TAG = "truck";

// v0 main loop: boot -> ToyController (through logic::TruckLoop) every 10 ms,
// Commands applied to the mixer, beacon and rails, deep sleep on `sleep`.
// The console keeps running for bench work on the same objects.
namespace {

constexpr uint32_t kTickMs = 10;
constexpr uint32_t kLedEveryTicks = 2;  // LEDs rendered every 20 ms

// Every Mixer call under hw::audio_lock() (carry-over 10).
class HwMixer : public logic::MixerPort {
 public:
  explicit HwMixer(logic::Mixer& m) : m_(m) {}
  void play_oneshot(logic::SoundId s, bool repeat) override {
    hw::audio_lock();
    m_.play_oneshot(sounds::clip(s), repeat);
    hw::audio_unlock();
  }
  void stop_oneshot() override {
    hw::audio_lock();
    m_.stop_oneshot();
    hw::audio_unlock();
  }
  void play_loop(logic::SoundId s) override {
    hw::audio_lock();
    m_.play_loop(sounds::clip(s));
    hw::audio_unlock();
  }
  void stop_loop() override {
    hw::audio_lock();
    m_.stop_loop();
    hw::audio_unlock();
  }
  void set_loop_rate(float r) override {
    hw::audio_lock();
    m_.set_loop_rate(r);
    hw::audio_unlock();
  }
  void set_loop_gain(float g) override {
    hw::audio_lock();
    m_.set_loop_gain(g);
    hw::audio_unlock();
  }

 private:
  logic::Mixer& m_;
};

// Every BeaconRenderer call under the mutex the console shares (carry-over 11).
class HwBeacon : public logic::BeaconPort {
 public:
  HwBeacon(logic::BeaconRenderer& b, SemaphoreHandle_t mutex) : b_(b), mutex_(mutex) {}
  void set_mode(logic::BeaconMode m, uint32_t now_ms) override {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    b_.set_mode(m, now_ms);
    xSemaphoreGive(mutex_);
  }
  void set_interior(bool on, uint32_t now_ms) override {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    b_.set_interior(on, now_ms);
    xSemaphoreGive(mutex_);
  }

 private:
  logic::BeaconRenderer& b_;
  SemaphoreHandle_t mutex_;
};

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

void read_touch(uint32_t out[logic::kNumZones]) {
  for (size_t z = 0; z < logic::kNumZones; ++z) out[z] = hw::touch_read_raw(static_cast<logic::Zone>(z));
}

// Statics: they outlive app_main's loop and the console uses them.
logic::Settings s_settings;
logic::Mixer s_mixer;
std::atomic<bool> s_keep_awake{false};  // console `stay`, RAM only

}  // namespace

extern "C" void app_main(void) {
  ESP_LOGI(TAG, "truck v0");
  nvs_init();
  s_settings = app_settings::load();  // NVS (R4) then clamp_to_limits
  sounds::init();

  // Carry-over 2: holds drop with the pins low as GPIO; nothing is clocked
  // until rails_set(true) (led_init/audio_init leave their pins unrouted).
  hw::power_init();
  hw::release_pin_holds();
  hw::led_init();
  s_mixer.set_volume(s_settings.volume);  // before audio_init: no render task yet, no lock needed
  hw::audio_init(s_mixer);
  hw::touch_init();
  hw::accel_init();  // always-on 3V3; logs and continues if absent

  static logic::BeaconRenderer beacon(s_settings.beacon_brightness, s_settings.interior_brightness);
  SemaphoreHandle_t beacon_mutex = xSemaphoreCreateMutex();
  configASSERT(beacon_mutex);
  // Carry-over 9: the controller is built from the NVS-loaded Settings.
  static logic::TruckLoop loop(s_settings);
  logic::CommandApplier applier;
  HwMixer mixer_port(s_mixer);
  HwBeacon beacon_port(beacon, beacon_mutex);

  {
    logic::BootInputs in{};
    in.reason = hw::wake_reason();
    in.vbat_mv = hw::read_vbat_mv(s_settings.vbat_divider_ratio);
    read_touch(in.touch_raw);
    in.accel = hw::accel_read();
    ESP_LOGI(TAG, "wake reason %d, vbat %u mV", static_cast<int>(in.reason), (unsigned)in.vbat_mv);
    loop.boot(in, hw::now_ms());
  }

  app_console::start({&s_mixer, &beacon, beacon_mutex, &s_settings, &s_keep_awake});

  bool hall_ready = false;
  logic::Rgb px[logic::kNumPixels];
  uint32_t tick_n = 0;
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    // Carry-over 8: this tracker is the single owner of hall edges.
    if (hall_ready) hw::hall_poll(loop.tracker());
    // Read after hall_poll so no drained edge is timestamped later than now.
    const uint32_t now = hw::now_ms();

    logic::TickInputs in{};
    read_touch(in.touch_raw);
    in.accel = hw::accel_read();
    if (loop.battery_due(now)) in.vbat_mv = hw::read_vbat_mv(s_settings.vbat_divider_ratio);

    loop.set_keep_awake(s_keep_awake.load());
    const logic::Commands c = loop.tick(in, now);

    if (c.rails_on) {
      hw::rails_set(true);  // routes LED/I2S and resyncs the hall decoder
      hw::audio_set_amp(true);
      if (s_settings.hall_fitted && !hall_ready) {
        hw::hall_init(s_settings.hall_invert);  // after the rail: pull-ups are on 3V3_SW
        hall_ready = true;
      }
    }
    applier.apply(c, now, mixer_port, beacon_port);
    if (c.sleep) hw::enter_deep_sleep(s_settings.touch_wake_enabled, s_settings.touch_threshold_ratio[0]);

    if (tick_n++ % kLedEveryTicks == 0) {
      xSemaphoreTake(beacon_mutex, portMAX_DELAY);
      beacon.render(now, px);
      xSemaphoreGive(beacon_mutex);
      hw::led_show(px);
    }
    vTaskDelayUntil(&last, pdMS_TO_TICKS(kTickMs));
  }
}
