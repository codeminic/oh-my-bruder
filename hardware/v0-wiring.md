# v0 wiring: breakouts to ESP32-S3-DevKitC-1 N8

The pin map is the v1 PCB map, so firmware is the same on both. Source of truth
in code: `firmware/components/hw/include/hw/pins.hpp`.

## Power

```
3× NiMH AA ── VBAT ──┬── TPS63802-class buck-boost ── 3V3 (always on) ──┬── devkit 3V3 pin
                     │                                                   ├── LIS2DW12 VDD
                     │                                                   └── load switch VIN
                     │                                       load switch VOUT ── 3V3_SW
                     └── 100k ──●── 100k ── N-FET drain; source ── GND
                                └── GPIO6 (VBAT_ADC)          gate ── GPIO18
```

- Power the devkit through its **3V3 pin** from the buck-boost, not through USB
  5 V, when measuring anything. USB stays connected for the console only on the
  bench.
- **Load switch** (TPS22918 class, true disconnect): VIN = always-on 3V3,
  ON = GPIO17 (RAIL_EN, high = on), VOUT = 3V3_SW. Fit a 100 kΩ pull-down on ON
  unless the breakout has one, so the rail stays off through reset and boot.
- **Battery divider:** 100 kΩ / 100 kΩ from VBAT, ratio 2.0
  (`Settings::vbat_divider_ratio`). The low side goes through an N-FET
  (2N7002 / AO3400 class) whose gate is GPIO18 (VBAT_SENSE_EN, high = on). Fit
  a 100 kΩ gate pull-down so the divider is off through reset. GPIO6 is
  ADC1_CH5, read at 12 dB attenuation.
  - **Check on the bench:** with the FET off, GPIO6 is pulled to VBAT through
    the top 100 kΩ. Above about 3.6 V that drives a few µA into the pin's clamp
    diode. See the note in `v0-validation.md` (V9-1b).

## Signals

| Signal | Devkit GPIO | Goes to | Powered from | Notes |
|---|---|---|---|---|
| TOUCH_T1 (roof, horn, wake) | 1 | copper foil, roof | – | TOUCH1, short single wire |
| TOUCH_T2 (back left, engine) | 2 | copper foil, back left | – | TOUCH2 |
| TOUCH_T3 (back right, siren) | 4 | copper foil, back right | – | TOUCH4 (GPIO3 is a strapping pin, unused) |
| ACCEL_INT | 5 | LIS2DW12 INT1 | 3V3 | ext0 wake, active high |
| VBAT_ADC | 6 | divider mid-point | – | ADC1_CH5 |
| I2C_SDA | 8 | LIS2DW12 SDA | 3V3 | breakout pull-ups to always-on 3V3 |
| I2C_SCL | 9 | LIS2DW12 SCL | 3V3 | address 0x19 (SA0 high) |
| HALL_A | 15 | DRV5013 #1 OUT | 3V3_SW | open-drain, **10 kΩ pull-up to 3V3_SW** |
| HALL_B | 16 | DRV5013 #2 OUT | 3V3_SW | open-drain, **10 kΩ pull-up to 3V3_SW** |
| RAIL_EN | 17 | load switch ON | 3V3 | high = 3V3_SW on |
| VBAT_SENSE_EN | 18 | divider N-FET gate | – | high = divider on |
| LED_DATA | 21 | SK6812 ring DIN | 3V3_SW | 330 Ω series resistor at the devkit end |
| I2S_BCLK | 39 | MAX98357A BCLK | 3V3_SW | |
| I2S_WS | 40 | MAX98357A LRC | 3V3_SW | |
| I2S_DOUT | 41 | MAX98357A DIN | 3V3_SW | |
| AMP_SD | 42 | MAX98357A SD | 3V3_SW | high = amp on (selects the left slot; firmware sends the sample in both) |

GPIO19/20 are the devkit's native USB (console). GPIO39–42 are the JTAG pins;
the firmware uses the built-in USB-Serial-JTAG, so they are free for I²S.

## Parts on 3V3_SW

- **SK6812 2020 chain:** 6 ring pixels, then the interior pixel (ring DOUT to
  interior DIN), GRB order. VDD = 3V3_SW, 100 nF at each pixel or per board.
  At 3.3 V the SK6812 is below its 3.5 V spec; v0 checks colour and stability
  (spec risk 5, `v0-validation.md` V9-5).
- **MAX98357A:** VIN = 3V3_SW, GND, BCLK/LRC/DIN as above, SD to GPIO42.
  **GAIN strapped for the lowest gain (3 dB): GAIN to VIN through 100 kΩ.**
  (Breakout default with GAIN open is 9 dB.) Speaker 8 Ω on the output pair.
- **2× DRV5013:** VCC = 3V3_SW, OUT to GPIO15/16, each with a 10 kΩ pull-up to
  3V3_SW (not to the always-on 3V3, so the pull-ups draw nothing in sleep).

## Before the rail goes off

The firmware (`hw::prepare_pins_for_rail_off`) drives LED_DATA, the three I²S
pins and AMP_SD low and holds them, and sets HALL_A/B to input with no pull.
Nothing may back-power a 3V3_SW part through its inputs.

## Bench-only parts

Remove for the deep-sleep measurement (Task 11): the devkit power LED, the
breakouts' power LEDs and regulators, and the USB connection (power through
3V3).
