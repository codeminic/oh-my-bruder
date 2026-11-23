# v0 wiring: breakouts to ESP32-S3-DevKitC-1 N8

The pin map is the v1 PCB map, so firmware is the same on both. Source of truth
in code: `firmware/components/hw/include/hw/pins.hpp`.

## Power

```
3× NiMH AA ── VBAT ──┬── TPS63802-class buck-boost ── 3V3 (always on) ──┬── devkit 3V3 pin
                     │                                                   ├── LIS2DW12 VDD
                     │                                                   └── load switch VIN
                     │                                       load switch VOUT ── 3V3_SW
                     │
                     └── battery sense (below)

Battery sense, switched on the high side (ruling R11):

  VBAT ──┬──────────── P-FET source
         └── 100k ──┬─ P-FET gate          (pull-up: P-FET off by default)
                    └─ N-FET drain
                       N-FET source ── GND
                       N-FET gate ──┬── GPIO18 (VBAT_SENSE_EN, high = on)
                                    └── 100k ── GND
  P-FET drain ── 100k ──●── 100k ── GND
                        ├── GPIO6 (VBAT_ADC)
                        └── ≤ 4.7 nF ── GND   (optional)
```

- Power the devkit through its **3V3 pin** from the buck-boost, not through USB
  5 V, when measuring anything. USB stays connected for the console only on the
  bench.
- **Load switch** (TPS22918 class, true disconnect): VIN = always-on 3V3,
  ON = GPIO17 (RAIL_EN, high = on), VOUT = 3V3_SW. Fit a 100 kΩ pull-down on ON
  unless the breakout has one, so the rail stays off through reset and boot.
- **Battery divider, switched on the high side (ruling R11):** 100 kΩ / 100 kΩ
  from VBAT to GND, ratio 2.0 (`Settings::vbat_divider_ratio`), mid-point to
  GPIO6 (ADC1_CH5, read at 12 dB attenuation). With the switch off, GPIO6 is
  tied to GND through the bottom 100 kΩ, so it never sees VBAT and the divider
  draws nothing.
  - **P-FET** in series with the top resistor: source at VBAT, drain to the top
    100 kΩ, 100 kΩ pull-up from gate to VBAT (off by default). It must turn on
    fully at the 3.0 V hard cut, so pick |Vgs(th)| well below 3.0 V
    (AO3401 / DMG2305 class).
  - **N-FET** (2N7002 class) pulls the P-FET gate low: drain to the P-FET gate,
    source to GND, gate to GPIO18 (VBAT_SENSE_EN). It stays active high, so
    high = divider on and the firmware doesn't change. Fit a 100 kΩ gate
    pull-down so the divider is off through reset and boot.
  - **Node capacitor (optional):** the divider's source impedance is 50 kΩ, and
    the firmware waits 2 ms after switching on. A cap at the node has to settle
    inside that, so keep it at **4.7 nF or less** (τ ≈ 0.24 ms, more than 8τ in
    2 ms). 100 nF would give τ = 5 ms and read about 1/3 low after 2 ms.
  - **Bench check:** `v0-validation.md` V9-1b.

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
| VBAT_SENSE_EN | 18 | N-FET gate (drives the high-side P-FET) | – | high = divider on |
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
