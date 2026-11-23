#include <cstdint>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "hw/hw.hpp"
#include "hw/pins.hpp"
#include "pin_routing.hpp"

// LIS2DW12 driver. Register addresses and bit positions follow the ST
// LIS2DW12 datasheet, "Register mapping" and "Register description" sections
// (each register is cited by its name and address below).

namespace hw {
namespace {

const char* TAG = "hw.accel";

constexpr uint16_t kAddress = 0x19;  // SA0 high
constexpr uint32_t kI2cHz = 400000;
constexpr int kXferTimeoutMs = 50;

// --- Register addresses ("Register mapping") ---
constexpr uint8_t kRegWhoAmI = 0x0F;      // WHO_AM_I (0Fh)
constexpr uint8_t kRegCtrl1 = 0x20;       // CTRL1 (20h)
constexpr uint8_t kRegCtrl2 = 0x21;       // CTRL2 (21h)
constexpr uint8_t kRegCtrl3 = 0x22;       // CTRL3 (22h)
constexpr uint8_t kRegCtrl4Int1 = 0x23;   // CTRL4_INT1_PAD_CTRL (23h)
constexpr uint8_t kRegCtrl6 = 0x25;       // CTRL6 (25h)
constexpr uint8_t kRegStatus = 0x27;      // STATUS (27h)
constexpr uint8_t kRegOutXL = 0x28;       // OUT_X_L (28h) .. OUT_Z_H (2Dh)
constexpr uint8_t kRegWakeUpThs = 0x34;   // WAKE_UP_THS (34h)
constexpr uint8_t kRegWakeUpDur = 0x35;   // WAKE_UP_DUR (35h)
constexpr uint8_t kRegAllIntSrc = 0x3B;   // ALL_INT_SRC (3Bh)
constexpr uint8_t kRegCtrl7 = 0x3F;       // CTRL7 (3Fh)

constexpr uint8_t kWhoAmIValue = 0x44;    // WHO_AM_I: fixed device ID

// CTRL2 (21h): SOFT_RESET is bit 6 (self-clearing); BDU bit 3; IF_ADD_INC bit 2.
constexpr uint8_t kCtrl2SoftReset = 1u << 6;
constexpr uint8_t kCtrl2Bdu = 1u << 3;
constexpr uint8_t kCtrl2IfAddInc = 1u << 2;
constexpr uint8_t kCtrl2Value = kCtrl2Bdu | kCtrl2IfAddInc;

// CTRL1 (20h): ODR[3:0] bits 7:4, MODE[1:0] bits 3:2, LP_MODE[1:0] bits 1:0.
// ODR = 0010 -> 12.5 Hz; MODE = 00 -> low-power; LP_MODE = 00 -> low-power
// mode 1 (12-bit, lowest current).
constexpr uint8_t kCtrl1Odr12Hz5 = 0b0010u << 4;
constexpr uint8_t kCtrl1ModeLowPower = 0b00u << 2;
constexpr uint8_t kCtrl1LpMode1 = 0b00u;
constexpr uint8_t kCtrl1Value = kCtrl1Odr12Hz5 | kCtrl1ModeLowPower | kCtrl1LpMode1;  // 0x20

// CTRL3 (22h): PP_OD bit 5 (0 = push-pull), LIR bit 4 (latched interrupts),
// H_LACTIVE bit 3 (0 = active high).
constexpr uint8_t kCtrl3Lir = 1u << 4;
constexpr uint8_t kCtrl3Value = kCtrl3Lir;  // push-pull, active high, latched: 0x10

// CTRL4_INT1_PAD_CTRL (23h): INT1_WU bit 5 routes wake-up to INT1.
constexpr uint8_t kCtrl4Int1Wu = 1u << 5;

// CTRL6 (25h): BW_FILT bits 7:6 = 00 (ODR/2), FS bits 5:4 = 00 (+-2 g),
// FDS bit 3 = 0 (low-pass path to the outputs), LOW_NOISE bit 2 = 0.
constexpr uint8_t kCtrl6Value = 0x00;

// WAKE_UP_THS (34h): WK_THS bits 5:0, 1 LSB = FS/64 = 31.25 mg at +-2 g.
// 2 LSB = 62.5 mg. SINGLE_DOUBLE_TAP (bit 7) and SLEEP_ON (bit 6) stay 0.
constexpr uint8_t kWakeUpThsLsb = 2;
// WAKE_UP_DUR (35h): WAKE_DUR = 0 (one ODR sample over threshold is enough),
// STATIONARY = 0, SLEEP_DUR = 0.
constexpr uint8_t kWakeUpDurValue = 0x00;

// STATUS (27h): DRDY bit 0, set when a new X/Y/Z sample is available.
constexpr uint8_t kStatusDrdy = 1u << 0;

// CTRL7 (3Fh): INTERRUPTS_ENABLE bit 5.
constexpr uint8_t kCtrl7InterruptsEnable = 1u << 5;

// "Mechanical characteristics", sensitivity So at FS +-2 g: 0.244 mg/digit in
// 14-bit (0.976 mg/digit in 12-bit LP mode 1). The output registers are
// left-justified, so per 16-bit LSB it is 0.244 / 4 = 0.061 mg in both modes.
constexpr float kGPerLsb16 = 0.244e-3f / 4.0f;

constexpr int kSoftResetPolls = 10;
constexpr uint32_t kSoftResetPollUs = 1000;
// First sample at 12.5 Hz arrives after one ODR period (80 ms) plus turn-on time.
// Without it, the boot accel_read() returns zeros and logic has no gravity
// reference until the first plausible tick sample.
constexpr int kDrdyPolls = 40;
constexpr uint32_t kDrdyPollUs = 5000;  // 40 x 5 ms = 200 ms

i2c_master_bus_handle_t s_bus = nullptr;
i2c_master_dev_handle_t s_dev = nullptr;

esp_err_t write_reg(uint8_t reg, uint8_t value) {
  const uint8_t buf[2] = {reg, value};
  return i2c_master_transmit(s_dev, buf, sizeof buf, kXferTimeoutMs);
}

esp_err_t read_regs(uint8_t reg, uint8_t* out, size_t n) {
  return i2c_master_transmit_receive(s_dev, &reg, 1, out, n, kXferTimeoutMs);
}

void configure_int_pin() {
  const gpio_config_t cfg = {
      .pin_bit_mask = 1ULL << pins::kAccelInt,
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,      // INT1 is push-pull from the sensor
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,         // ext0 wake is armed by enter_deep_sleep
  };
  ESP_ERROR_CHECK(gpio_config(&cfg));
}

esp_err_t configure_sensor() {
  esp_err_t err = write_reg(kRegCtrl2, kCtrl2SoftReset);
  if (err != ESP_OK) return err;
  bool reset_done = false;
  for (int i = 0; i < kSoftResetPolls && !reset_done; ++i) {
    esp_rom_delay_us(kSoftResetPollUs);
    uint8_t ctrl2 = kCtrl2SoftReset;
    reset_done = read_regs(kRegCtrl2, &ctrl2, 1) == ESP_OK && !(ctrl2 & kCtrl2SoftReset);
  }
  if (!reset_done) {
    ESP_LOGW(TAG, "SOFT_RESET did not clear within %d ms; configuring anyway",
             kSoftResetPolls * static_cast<int>(kSoftResetPollUs / 1000));
  }
  struct RegValue {
    uint8_t reg;
    uint8_t value;
  };
  const RegValue kSequence[] = {
      {kRegCtrl2, kCtrl2Value},
      {kRegCtrl6, kCtrl6Value},
      {kRegCtrl3, kCtrl3Value},
      {kRegWakeUpDur, kWakeUpDurValue},
      {kRegWakeUpThs, kWakeUpThsLsb},
      {kRegCtrl4Int1, kCtrl4Int1Wu},
      {kRegCtrl7, kCtrl7InterruptsEnable},
      {kRegCtrl1, kCtrl1Value},  // last: starts sampling with everything set
  };
  for (const RegValue& rv : kSequence) {
    err = write_reg(rv.reg, rv.value);
    if (err != ESP_OK) return err;
  }
  return ESP_OK;
}

// Polls STATUS.DRDY so the first accel_read() after init returns a real sample.
void wait_first_sample() {
  for (int i = 0; i < kDrdyPolls; ++i) {
    esp_rom_delay_us(kDrdyPollUs);
    uint8_t status = 0;
    if (read_regs(kRegStatus, &status, 1) == ESP_OK && (status & kStatusDrdy)) return;
  }
  ESP_LOGW(TAG, "no sample (STATUS.DRDY) within %d ms",
           kDrdyPolls * static_cast<int>(kDrdyPollUs / 1000));
}

}  // namespace

void accel_init() {
  if (s_bus) return;
  configure_int_pin();

  i2c_master_bus_config_t bus_cfg = {};
  bus_cfg.i2c_port = I2C_NUM_0;
  bus_cfg.sda_io_num = pins::kI2cSda;
  bus_cfg.scl_io_num = pins::kI2cScl;
  bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
  bus_cfg.glitch_ignore_cnt = 7;
  bus_cfg.flags.enable_internal_pullup = false;  // breakout pull-ups to always-on 3V3
  ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &s_bus));

  i2c_device_config_t dev_cfg = {};
  dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  dev_cfg.device_address = kAddress;
  dev_cfg.scl_speed_hz = kI2cHz;
  ESP_ERROR_CHECK(i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev));

  uint8_t id = 0;
  const esp_err_t id_err = read_regs(kRegWhoAmI, &id, 1);
  if (id_err != ESP_OK || id != kWhoAmIValue) {
    // The sensor may be missing on the bench: report it and carry on.
    ESP_LOGE(TAG, "WHO_AM_I: %s, read 0x%02x, expected 0x%02x", esp_err_to_name(id_err), id,
             kWhoAmIValue);
  }
  const esp_err_t cfg_err = configure_sensor();
  if (cfg_err != ESP_OK) {
    ESP_LOGE(TAG, "configuration failed: %s", esp_err_to_name(cfg_err));
    return;
  }
  wait_first_sample();
  accel_clear_int();
  ESP_LOGI(TAG, "LIS2DW12: 12.5 Hz LP, +-2 g, wake-up 2 LSB on INT1 (latched)");
}

logic::Vec3 accel_read() {
  uint8_t b[6] = {};
  if (!s_dev || read_regs(kRegOutXL, b, sizeof b) != ESP_OK) return {0.0f, 0.0f, 0.0f};
  auto axis = [&](int i) {
    const int16_t raw = static_cast<int16_t>(static_cast<uint16_t>(b[2 * i]) |
                                             (static_cast<uint16_t>(b[2 * i + 1]) << 8));
    return static_cast<float>(raw) * kGPerLsb16;
  };
  return {axis(0), axis(1), axis(2)};
}

void accel_clear_int() {
  // ALL_INT_SRC (3Bh): reading it resets all latched interrupt flags at once.
  uint8_t src = 0;
  if (s_dev) (void)read_regs(kRegAllIntSrc, &src, 1);
}

bool accel_int_pending() { return gpio_get_level(pins::kAccelInt) != 0; }

namespace detail {

void accel_park_bus_pins() {
  // Carry-over 5: the LIS2DW12 stays powered in deep sleep and so do the
  // breakout pull-ups (always-on 3V3). Hand SDA/SCL back from the I2C
  // peripheral as plain inputs without internal pulls and hold them: the bus
  // idles high on the external pull-ups, nothing drives it low and nothing floats.
  const gpio_config_t cfg = {
      .pin_bit_mask = (1ULL << pins::kI2cSda) | (1ULL << pins::kI2cScl),
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  ESP_ERROR_CHECK(gpio_config(&cfg));
  ESP_ERROR_CHECK(gpio_hold_en(pins::kI2cSda));
  ESP_ERROR_CHECK(gpio_hold_en(pins::kI2cScl));
}

}  // namespace detail
}  // namespace hw
