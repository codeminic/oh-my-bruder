#pragma once
#include "driver/gpio.h"

// Pin map, final for v1 (identical on the v0 devkit). RTC-capable pins carry
// the wake and touch signals.
namespace hw::pins {

constexpr gpio_num_t kTouchT1 = GPIO_NUM_1;    // roof, horn, wake (TOUCH1)
constexpr gpio_num_t kTouchT2 = GPIO_NUM_2;    // back left, engine (TOUCH2)
constexpr gpio_num_t kTouchT3 = GPIO_NUM_4;    // back right, siren (TOUCH4; GPIO3 is strapping)
constexpr gpio_num_t kAccelInt = GPIO_NUM_5;   // ext0 wake, active high
constexpr gpio_num_t kVbatAdc = GPIO_NUM_6;    // ADC1_CH5, 12 dB attenuation
constexpr gpio_num_t kI2cSda = GPIO_NUM_8;     // LIS2DW12 at 0x19
constexpr gpio_num_t kI2cScl = GPIO_NUM_9;
constexpr gpio_num_t kHallA = GPIO_NUM_15;     // DRV5013 open-drain, 10k pull-up to 3V3_SW
constexpr gpio_num_t kHallB = GPIO_NUM_16;
constexpr gpio_num_t kRailEn = GPIO_NUM_17;    // load switch enable, high = on
constexpr gpio_num_t kVbatSenseEn = GPIO_NUM_18;  // high-side divider switch, high = on
constexpr gpio_num_t kLedData = GPIO_NUM_21;   // SK6812 chain: 6 ring, then 1 interior
constexpr gpio_num_t kI2sBclk = GPIO_NUM_39;   // MAX98357A
constexpr gpio_num_t kI2sWs = GPIO_NUM_40;
constexpr gpio_num_t kI2sDout = GPIO_NUM_41;
constexpr gpio_num_t kAmpSd = GPIO_NUM_42;     // high = amp on

}  // namespace hw::pins
