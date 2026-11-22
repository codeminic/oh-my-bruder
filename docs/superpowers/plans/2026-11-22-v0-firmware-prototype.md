# v0 Firmware & Breakout Prototype — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the complete truck firmware on an ESP32-S3 devkit plus breakout boards, and the bench documents that record v0's exit criteria (spec §5 v0).

**Architecture:** One ESP-IDF project in `firmware/`.
- **Logic component:** all behaviour (tap detection, wheel decoding, mixing, beacon effects, battery policy and the toy state machine) lives in a pure C++17 component, `components/logic`, with no ESP-IDF includes. It builds both as an IDF component and as a plain host library tested with GoogleTest.
- **Hardware components:** thin hardware wrappers in `components/hw` feed the logic events and carry out its commands. They're verified on the bench through a serial console.
- **Pin map:** the pin map is final for v1, so the same firmware later runs on the custom PCB.

**Tech Stack:**
- Device: ESP-IDF v5.5 in C++17, with the `espressif/led_strip` component (RMT).
- Host tests: CMake ≥ 3.20 and GoogleTest 1.15.2 via FetchContent.
- Sound pipeline: Python 3.11+ (numpy, soundfile) with pytest.

**Spec:** `docs/superpowers/specs/2026-11-22-beacon-sound-retrofit-design.md`. Read it before starting any task. Requirements: `goal.md`.

**Out of scope for this plan (separate plans later):**
- v1 main PCB, beacon ring PCB and battery board
- printed parts CAD
- v2 crane module and ESP-NOW sync
- BLE configuration

## Global Constraints

- **Platform and language:**
  - Target: ESP32-S3 with 8 MB flash. v0 board: ESP32-S3-DevKitC-1 N8. Not the XIAO.
  - C++17. No Arduino, no PlatformIO.
- **Logic:**
  - Nothing in `components/logic` may include ESP-IDF or FreeRTOS headers.
  - Time is passed in as `uint32_t now_ms`. Comparisons use unsigned difference, `now_ms - t0`, so they survive wraparound.
- **Tap:**
  - touch ≥ 40 ms and release within 1.5 s
  - contact > 1.5 s is ignored and the baseline adapts
  - the S3 raw value **rises** when touched
- **Wake:** only T1 (roof) may be a deep-sleep touch wake source. The accelerometer INT is the primary wake source.
- **Engine:** drops to idle below the drive threshold, and stops 4 s after the last wheel motion.
- **Reverse beeper:** starts after > 0.3 s moving backwards, and stops 0.5 s after reversing ends.
- **Mixer:** two layers (loop and one-shot). The loop is ducked to 40 % while a one-shot plays. A new one-shot replaces the current one.
- **Audio format:** 16-bit signed mono PCM at 22 050 Hz **(plan call:** raw PCM, not ADPCM, because 8 MB flash leaves room).
- **Beacon:**
  - rotate at 1.2 Hz with a soft tail
  - fast-flash ≤ 3 Hz
  - nothing above 3 Hz at full contrast
  - pulse for 1 s on horn
  - fade-out 2 s before sleep
- **Brightness:** beacon cap 25 % (any channel ≤ 63), interior ≤ 10 % (any channel ≤ 25). Interior warm-white mix R255 G140 B40 before scaling.
- **Volume:** a compile-time maximum. Runtime settings may only lower it.
- **Idle:** 90 s after the last tap or wheel motion → fade-out 2 s → deep sleep.
- **Battery (NiMH 3S):**
  - warn below 3300 mV
  - hard cut below 3000 mV
  - read on wake and every 60 s while awake
  - thresholds are config, not code
- **Before sleep:** every GPIO going to a part on 3V3_SW is driven low or set high-impedance and held. The hall pull-ups are on 3V3_SW.
- **Sleep budget:** ≤ 50 µA total in deep sleep, measured on the bench with breakout LEDs and regulators removed.

### Pin map (final for v1; RTC-capable pins for wake and touch)

| Signal | GPIO | Notes |
|---|---|---|
| TOUCH_T1 (roof, horn, wake) | 1 | TOUCH1 |
| TOUCH_T2 (back left, engine) | 2 | TOUCH2 |
| TOUCH_T3 (back right, siren) | 4 | TOUCH4 (GPIO3 is a strapping pin) |
| ACCEL_INT | 5 | ext0 wake, active high |
| VBAT_ADC | 6 | ADC1_CH5, 12 dB attenuation |
| I2C_SDA / I2C_SCL | 8 / 9 | LIS2DW12 at 0x19 |
| HALL_A / HALL_B | 15 / 16 | DRV5013 open-drain, 10 kΩ pull-ups to 3V3_SW |
| RAIL_EN | 17 | load switch enable, high = on |
| VBAT_SENSE_EN | 18 | low-side divider FET, high = on |
| LED_DATA | 21 | SK6812 chain: 6 ring, then 1 interior |
| I2S_BCLK / I2S_WS / I2S_DOUT | 39 / 40 / 41 | MAX98357A |
| AMP_SD | 42 | high = amp on |

## Review Focus

1. **A hand resting on a zone while pushing:** no tap, and the next real tap afterwards still works → `TapDetector.LongContactThenTapStillWorks` (Task 2).
2. **A toddler hammering one zone:** each tap restarts its sound, with no queue build-up and no stuck state → `ToyController.HammeringRoofRestartsHornEachTime` (Task 7).
3. **A spurious touch wake with no real tap** (a known S3 issue): back to sleep within 10 s instead of 90 s, so it can't drain the battery **(plan call)** → `ToyController.SpuriousTouchWakeSleepsAfter10s` (Task 7).
4. **Battery voltage dipping on audio peaks:** a single low reading must not cut power → `BatteryPolicy.SingleDipDoesNotCut` (Task 5).
5. **A magnet resting at a sensor's switching point:** jitter at standstill must not cause reverse beeps → `MotionTracker.JitterAtStandstillIsNotMotion` (Task 3).

---

### Task 1: Project scaffold, settings and host test harness

**Files:**
- Create: `firmware/CMakeLists.txt`, `firmware/sdkconfig.defaults`, `firmware/partitions.csv`, `firmware/main/CMakeLists.txt`, `firmware/main/main.cpp` (logs "truck v0" and idles)
- Create: `firmware/components/logic/CMakeLists.txt`, `firmware/components/logic/include/logic/settings.hpp`, `firmware/components/logic/src/settings.cpp`
- Create: `firmware/host_tests/CMakeLists.txt`, `firmware/host_tests/test_settings.cpp`
- Create: `firmware/README.md` (toolchain install, build/flash and host-test commands), `firmware/.gitignore` (`build/`, `host_tests/build/`, `sdkconfig`, `managed_components/`)

**Interfaces:**
- Produces, in `logic/settings.hpp`, namespace `logic`:

```cpp
enum class Zone : uint8_t { Roof = 0, BackLeft = 1, BackRight = 2 };
constexpr size_t kNumZones = 3;
constexpr float kMaxVolume = 0.5f;          // compile-time ceiling, tuned in v0 bench test
constexpr float kMaxBeaconBrightness = 0.25f;
constexpr float kMaxInteriorBrightness = 0.10f;

struct Settings {
  float volume = kMaxVolume;                    // 0..kMaxVolume
  float beacon_brightness = kMaxBeaconBrightness;
  float interior_brightness = kMaxInteriorBrightness;
  float touch_threshold_ratio[kNumZones] = {0.015f, 0.015f, 0.015f};
  uint32_t battery_warn_mv = 3300;
  uint32_t battery_cut_mv = 3000;
  float vbat_divider_ratio = 2.0f;              // 100k/100k
  bool hall_fitted = true;
  bool hall_invert = false;                     // flips forward/back
  bool touch_wake_enabled = false;              // set true only if the v0 sleep-current gate passes
  float drive_threshold_hz = 4.0f;              // quadrature steps per second
};
Settings clamp_to_limits(Settings s);           // clamps caps to their k* maxima and to >= 0
```

- [ ] **Step 1: Write the failing test** in `host_tests/test_settings.cpp`

```cpp
TEST(Settings, DefaultsAreWithinLimits) {
  logic::Settings s;
  EXPECT_FLOAT_EQ(s.volume, logic::kMaxVolume);
  EXPECT_EQ(s.battery_warn_mv, 3300u);
  EXPECT_EQ(s.battery_cut_mv, 3000u);
}
TEST(Settings, ClampCannotExceedCompileTimeCaps) {
  logic::Settings s; s.volume = 2.0f; s.beacon_brightness = 1.0f; s.interior_brightness = 0.5f;
  auto c = logic::clamp_to_limits(s);
  EXPECT_FLOAT_EQ(c.volume, logic::kMaxVolume);
  EXPECT_FLOAT_EQ(c.beacon_brightness, 0.25f);
  EXPECT_FLOAT_EQ(c.interior_brightness, 0.10f);
}
TEST(Settings, ClampAllowsLowerAndFloorsAtZero) {
  logic::Settings s; s.volume = 0.1f; s.beacon_brightness = -1.0f;
  auto c = logic::clamp_to_limits(s);
  EXPECT_FLOAT_EQ(c.volume, 0.1f);
  EXPECT_FLOAT_EQ(c.beacon_brightness, 0.0f);
}
```

- [ ] **Step 2: Set up the host harness, then run the test to verify it fails**
  - `host_tests/CMakeLists.txt` fetches GoogleTest v1.15.2, adds `../components/logic` as a subdirectory, globs `test_*.cpp` into one `host_tests` executable and calls `gtest_discover_tests`.
  - `components/logic/CMakeLists.txt` uses `if(ESP_PLATFORM) idf_component_register(SRC_DIRS src INCLUDE_DIRS include) else() add_library(logic STATIC ...) endif()`.

  Run: `cmake -S firmware/host_tests -B firmware/host_tests/build && cmake --build firmware/host_tests/build && ctest --test-dir firmware/host_tests/build`
  Expected: FAIL. `clamp_to_limits` is undefined, so the link fails.

- [ ] **Step 3: Implement `Settings clamp_to_limits(Settings)` in `src/settings.cpp`**

- [ ] **Step 4: Run the host tests**
  Expected: 3 tests PASS.

- [ ] **Step 5: Build the device firmware**
  - `sdkconfig.defaults` sets:
    - `CONFIG_IDF_TARGET="esp32s3"`
    - `CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y`
    - `CONFIG_PARTITION_TABLE_CUSTOM=y`
    - `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`
    - `CONFIG_COMPILER_CXX_EXCEPTIONS=n`
  - `partitions.csv` has nvs at 24K, phy_init at 4K and a 6M factory app.

  Run: `cd firmware && idf.py set-target esp32s3 && idf.py build`
  Expected: `Project build complete`.

- [ ] **Step 6: Commit**

```bash
git add firmware/
git commit -m "firmware: scaffold IDF project, settings, host test harness"
```

---

### Task 2: Tap detector

**Files:**
- Create: `firmware/components/logic/include/logic/tap_detector.hpp`, `src/tap_detector.cpp`
- Test: `firmware/host_tests/test_tap_detector.cpp`

**Interfaces:**
- Consumes: nothing.
- Produces:

```cpp
struct TapConfig {
  float threshold_ratio;          // touched when raw > baseline * (1 + ratio)
  float release_hysteresis = 0.6f;// released when raw < baseline * (1 + ratio * 0.6)
  uint32_t min_touch_ms = 40;
  uint32_t max_touch_ms = 1500;
};
class TapDetector {
 public:
  explicit TapDetector(TapConfig cfg);
  void reset(uint32_t raw);                    // sets baseline = raw (call on every wake)
  bool update(uint32_t now_ms, uint32_t raw);  // true exactly once per valid tap, on release
  bool touched() const;
  uint32_t baseline() const;
};
```

- **Baseline tracking:**
  - while not touched: EMA with α = 1/64 per sample
  - while touched for > `max_touch_ms`: the same EMA, so a resting hand becomes the baseline
  - any sample below the baseline pulls the baseline down immediately (α = 1/4), so lifting a resting hand re-arms quickly

- [ ] **Step 1: Write the failing tests.** The helper `feed(det, t0, t1, raw, step_ms=10)` feeds a constant value.

```cpp
// baseline 10000, threshold 1.5% -> touched above 10150
TEST(TapDetector, ShortTapFiresOnRelease)            // 100 ms at 10400 then 10000 -> exactly one true, on release sample
TEST(TapDetector, TooShortIsIgnored)                 // 20 ms at 10400 -> no true
TEST(TapDetector, LongContactIsIgnored)              // 2000 ms at 10400 -> no true during or after
TEST(TapDetector, LongContactThenTapStillWorks)      // 5000 ms at 10400, release 500 ms, then 100 ms tap -> one true
TEST(TapDetector, SlowDriftIsNotATouch)              // raw ramps 10000 -> 11000 over 60 s -> no true, touched() never true
TEST(TapDetector, BelowThresholdIsNotATouch)         // 100 ms at 10100 -> no true
TEST(TapDetector, ExactlyAtMinAndMaxBoundaries)      // 40 ms -> true; 1500 ms -> true; 1510 ms -> false
TEST(TapDetector, SurvivesMillisWraparound)          // start at now_ms = 0xFFFFFF00, 100 ms tap -> one true
```

- [ ] **Step 2: Run the tests to verify they fail**
  Run: `cmake --build firmware/host_tests/build && ctest --test-dir firmware/host_tests/build -R TapDetector`
  Expected: FAIL (build error, `TapDetector` not declared).

- [ ] **Step 3: Implement `TapDetector`**

- [ ] **Step 4: Run the tests**
  Expected: 8 PASS.

- [ ] **Step 5: Commit**

```bash
git add firmware/components/logic firmware/host_tests
git commit -m "logic: tap detector with baseline tracking"
```

---

### Task 3: Wheel quadrature decoder and motion tracker

**Files:**
- Create: `logic/quadrature.hpp`, `src/quadrature.cpp`, `logic/motion_tracker.hpp`, `src/motion_tracker.cpp`
- Test: `host_tests/test_quadrature.cpp`, `host_tests/test_motion_tracker.cpp`

**Interfaces:**
- Produces:

```cpp
class QuadratureDecoder {
 public:
  explicit QuadratureDecoder(bool invert);
  int8_t on_edge(bool a, bool b);   // Gray-code step: +1 forward, -1 backward, 0 invalid/no change
};
enum class Direction : uint8_t { Stopped, Forward, Backward };
struct MotionState {
  Direction direction = Direction::Stopped;
  float steps_per_s = 0;      // magnitude, averaged over the last 250 ms
  bool reversing = false;     // backward for > 300 ms; clears 500 ms after last backward step
  uint32_t last_motion_ms = 0;
};
class MotionTracker {
 public:
  void on_step(int8_t step, uint32_t now_ms);
  MotionState state(uint32_t now_ms) const;   // Stopped once no step for 500 ms
};
```

- **Jitter rule:** a direction is accepted only after 2 consecutive steps of the same sign. Alternating +1/−1 steps produce no motion and do not update `last_motion_ms`.
- **Gray sequence:** forward is 00→01→11→10→00. `invert` flips the sign.

- [ ] **Step 1: Write the failing tests**

```cpp
TEST(Quadrature, ForwardSequenceGivesPlusOne)        // 00,01,11,10,00 -> +1 x4
TEST(Quadrature, BackwardSequenceGivesMinusOne)
TEST(Quadrature, SkippedStateIsZero)                  // 00 -> 11 -> 0
TEST(Quadrature, InvertFlipsSign)
TEST(MotionTracker, SteadyForwardIsForwardWithSpeed)  // +1 every 50 ms for 1 s -> Forward, steps_per_s in [18,22]
TEST(MotionTracker, ReversingAfter300ms)              // -1 every 50 ms: at 250 ms reversing=false, at 350 ms reversing=true
TEST(MotionTracker, ReversingClears500msAfterLastStep)// stop stepping at t; t+450 -> true; t+550 -> false
TEST(MotionTracker, StoppedAfter500msWithoutSteps)
TEST(MotionTracker, JitterAtStandstillIsNotMotion)    // alternating +1/-1 every 20 ms for 3 s -> Stopped, reversing false, last_motion_ms unchanged (0)
TEST(MotionTracker, ForwardStepCancelsReversing)      // reversing, then 2 forward steps -> reversing false, Forward
```

- [ ] **Step 2: Run the tests to verify they fail**
  Run: `ctest --test-dir firmware/host_tests/build -R "Quadrature|MotionTracker"` (after building)
  Expected: FAIL.

- [ ] **Step 3: Implement `QuadratureDecoder` and `MotionTracker`**
  Speed: count accepted steps whose timestamp is within the last 250 ms, divided by 0.25 s. A 16-entry timestamp ring buffer is enough.

- [ ] **Step 4: Run the tests**
  Expected: 10 PASS.

- [ ] **Step 5: Commit**

```bash
git add firmware/components/logic firmware/host_tests
git commit -m "logic: quadrature decoder and motion tracker"
```

---

### Task 4: Tilt monitor and accelerometer direction fallback

**Files:**
- Create: `logic/tilt.hpp`, `src/tilt.cpp`
- Test: `host_tests/test_tilt.cpp`

**Interfaces:**
- Produces:

```cpp
struct Vec3 { float x, y, z; };          // in g; chassis +x = forward
class TiltMonitor {
 public:
  void set_reference(Vec3 g);            // gravity at standstill, captured on wake
  bool picked_up(Vec3 a) const;          // angle between a and reference > 25 deg (plan call)
};
class AccelDirection {                   // used only when Settings::hall_fitted == false
 public:
  void set_reference(Vec3 g);
  // first impulse along x after standstill (|ax - ref.x| > 0.15 g) fixes direction until
  // 1.5 s without impulse; returns a step-like signal for MotionTracker
  int8_t update(Vec3 a, uint32_t now_ms);   // +1 / -1 at most every 100 ms while moving, else 0
};
```

- [ ] **Step 1: Write the failing tests**

```cpp
TEST(Tilt, FlatStaysPut)                     // ref (0,0,1), a (0.05,0,0.99) -> false
TEST(Tilt, LiftedAndTiltedIsPickup)          // ref (0,0,1), a (0.5,0,0.85) -> true (~30 deg)
TEST(AccelDirection, ForwardImpulseThenSteps)// a.x = +0.3 for 50 ms -> +1 within 100 ms, then +1 every 100 ms
TEST(AccelDirection, BackwardImpulse)        // a.x = -0.3 -> -1
TEST(AccelDirection, BrakingDoesNotFlip)     // forward, then a.x = -0.3 -> still +1
TEST(AccelDirection, StopsAfter1500msQuiet)
```

- [ ] **Step 2: Run the tests to verify they fail**
  Expected: FAIL.
- [ ] **Step 3: Implement `TiltMonitor` and `AccelDirection`**
- [ ] **Step 4: Run the tests**
  Expected: 6 PASS.
- [ ] **Step 5: Commit**
  Commit message: `logic: tilt monitor and accel direction fallback`.

---

### Task 5: Battery policy

**Files:**
- Create: `logic/battery.hpp`, `src/battery.cpp`
- Test: `host_tests/test_battery.cpp`

**Interfaces:**
- Consumes: `Settings` (Task 1).
- Produces:

```cpp
enum class BatteryLevel : uint8_t { Ok, Low, Cut };
uint32_t vbat_mv_from_adc(uint32_t adc_mv, float divider_ratio);
class BatteryPolicy {
 public:
  explicit BatteryPolicy(const Settings& s);
  BatteryLevel on_reading(uint32_t vbat_mv);   // Low/Cut only after 3 consecutive readings below threshold;
                                               // back to Ok only after 3 consecutive readings >= warn + 100 mV
  BatteryLevel level() const;
  BatteryLevel classify_once(uint32_t vbat_mv) const; // unfiltered, for the single reading on wake
};
```

- [ ] **Step 1: Write the failing tests**

```cpp
TEST(BatteryPolicy, DividerConversion)       // vbat_mv_from_adc(1800, 2.0f) == 3600
TEST(BatteryPolicy, HealthyIsOk)             // 3 x 3900 -> Ok
TEST(BatteryPolicy, ThreeLowReadingsIsLow)   // 3 x 3250 -> Low (after 3rd only)
TEST(BatteryPolicy, ThreeVeryLowIsCut)       // 3 x 2950 -> Cut
TEST(BatteryPolicy, SingleDipDoesNotCut)     // 3900, 2900, 3900, 3900 -> Ok throughout
TEST(BatteryPolicy, RecoveryNeedsHysteresis) // Low, then 3 x 3350 -> still Low; 3 x 3450 -> Ok
TEST(BatteryPolicy, ClassifyOnceUsesThresholds) // 3299 -> Low, 2999 -> Cut, 3300 -> Ok
```

- [ ] **Step 2: Run the tests to verify they fail**
- [ ] **Step 3: Implement**
- [ ] **Step 4: Run the tests**
  Expected: 7 PASS.
- [ ] **Step 5: Commit**
  Commit message: `logic: battery policy with debounce`.

---

### Task 6: Mixer and beacon renderer

These ship together. Both are pure "render a buffer" units that the hardware drivers call, and a reviewer checks both against the same caps from Global Constraints.

**Files:**
- Create: `logic/mixer.hpp`, `src/mixer.cpp`, `logic/beacon.hpp`, `src/beacon.cpp`
- Test: `host_tests/test_mixer.cpp`, `host_tests/test_beacon.cpp`

**Interfaces:**
- Produces:

```cpp
struct Clip { const int16_t* data; size_t len; };   // 22050 Hz mono
class Mixer {
 public:
  void set_volume(float v);                  // clamped to [0, kMaxVolume]
  void play_loop(const Clip& c, float rate = 1.0f);
  void set_loop_rate(float rate);            // clamped to [0.5, 2.0]; linear interpolation
  void set_loop_gain(float g);               // clamped to [0, 1]; default 1
  void stop_loop();
  void play_oneshot(const Clip& c, bool repeat = false); // replaces any current one-shot
  void stop_oneshot();
  bool oneshot_active() const;
  void render(int16_t* out, size_t n);       // mono; loop * (oneshot ? 0.4 : 1) + oneshot, * volume, saturating
};

constexpr size_t kRingPixels = 6, kNumPixels = 7;  // index 6 = interior
struct Rgb { uint8_t r, g, b; };
enum class BeaconMode : uint8_t { Off, Rotate, FastFlash, Pulse, Dim, FadeOut };
class BeaconRenderer {
 public:
  BeaconRenderer(float beacon_cap, float interior_cap);
  void set_mode(BeaconMode m, uint32_t now_ms);   // Pulse lasts 1 s then reverts to Rotate; FadeOut lasts 2 s then Off
  void set_interior(bool on, uint32_t now_ms);    // 500 ms linear fade either way
  BeaconMode mode(uint32_t now_ms) const;
  void render(uint32_t now_ms, Rgb out[kNumPixels]);
};
```

- **Beacon colours:**
  - amber base (255, 100, 0)
  - Rotate: the head at 70 % of the cap, then the tail at 35 %, 12 % and 0 for the following pixels
  - Pulse: the same rotation at 100 % of the cap
  - Dim: all ring pixels at 30 % of the cap, static
  - FastFlash: all ring pixels on or off at 3 Hz with a 50 % duty cycle
- **Interior:** (255, 140, 40) × interior cap.

- [ ] **Step 1: Write the failing tests**

```cpp
TEST(Mixer, SilentWhenIdle)                     // render 256 -> all 0
TEST(Mixer, OneshotPlaysScaledThenSilence)      // clip {1000 x 100}, volume 0.5 -> 100 x 500, then 0
TEST(Mixer, LoopWrapsWithoutGap)                // 10-sample ramp clip, render 25 at rate 1 -> exact repeating ramp * volume
TEST(Mixer, RateTwoSkipsEverySecondSample)
TEST(Mixer, LoopGainScalesLoopOnly)           // loop gain 0.5 halves loop, oneshot unchanged
TEST(Mixer, LoopDuckedTo40PercentDuringOneshot) // loop const 1000, oneshot const 0 -> 1000*0.4*vol
TEST(Mixer, NewOneshotReplacesCurrent)
TEST(Mixer, RepeatingOneshotLoopsUntilStopped)
TEST(Mixer, NeverExceedsCapOnFullScaleInput)    // loop and oneshot at 32767, set_volume(1.0) -> |out| <= 32767*kMaxVolume*1.4 and no wrap (saturates)
TEST(Beacon, NoChannelExceedsCaps)              // every mode, t = 0..5000 step 7 -> ring channels <= 63, interior <= 25
TEST(Beacon, RotateHeadAdvancesAt1_2Hz)         // head pixel at t=0 is 0; at t = 1000/(1.2*6) ms is 1
TEST(Beacon, FastFlashNeverFasterThan3Hz)       // on->off->on period >= 333 ms
TEST(Beacon, PulseRevertsToRotateAfter1s)
TEST(Beacon, FadeOutReachesOffAt2s)             // t+2000 -> all zero, mode Off
TEST(Beacon, InteriorFadesIn500ms)              // t+0 -> 0, t+500 -> (25, 14, 4)
```

- [ ] **Step 2: Run the tests to verify they fail**
- [ ] **Step 3: Implement `Mixer` and `BeaconRenderer`**
  Mixer rate uses a Q16.16 phase accumulator. Beacon rotation uses the continuous phase `now_ms * 1.2 / 1000 * 6` pixels, with the tail derived from the fractional distance.
- [ ] **Step 4: Run the tests**
  Expected: 15 PASS.
- [ ] **Step 5: Commit**
  Commit message: `logic: two-layer mixer and beacon renderer with caps`.

---

### Task 7: Toy controller (state machine)

**Files:**
- Create: `logic/toy_controller.hpp`, `src/toy_controller.cpp`
- Test: `host_tests/test_toy_controller.cpp`

**Interfaces:**
- Consumes:
  - `Settings`, `Zone` (Task 1)
  - `MotionState`, `Direction` (Task 3)
  - `BatteryLevel` (Task 5)
  - `BeaconMode` (Task 6)
- Produces:

```cpp
enum class SoundId : uint8_t { Horn, EngineStart, EngineIdle, EngineDrive, Siren, Beeper, Sleepy };
enum class WakeReason : uint8_t { ColdBoot, Motion, Touch };
enum class LoopCmd : uint8_t { Keep, Idle, Drive, Stop };
struct Commands {
  std::optional<SoundId> oneshot;  bool oneshot_repeat = false;  bool stop_oneshot = false;
  LoopCmd loop = LoopCmd::Keep;    float drive_rate = 1.0f;  float drive_gain = 1.0f;
  std::optional<BeaconMode> beacon;
  std::optional<bool> interior_on;
  bool rails_on = false;           // request 3V3_SW on (first tick after wake)
  bool sleep = false;              // hardware layer must enter deep sleep
};
enum class ToyState : uint8_t { Awake, LowBattery, FadingOut, Asleep };
class ToyController {
 public:
  explicit ToyController(const Settings& s);
  void on_wake(WakeReason r, BatteryLevel b, uint32_t now_ms);
  void on_tap(Zone z, uint32_t now_ms);
  void on_motion(const MotionState& m, uint32_t now_ms);   // called every tick with the latest state
  void on_pickup(uint32_t now_ms);
  void on_battery(BatteryLevel b, uint32_t now_ms);
  Commands tick(uint32_t now_ms);                          // drains pending commands
  ToyState state() const;
};
```

**Behaviour (from the spec; the plan calls are marked):**
- **Waking:**
  - `on_wake` with `Cut` → `sleep` on the next tick and nothing else.
  - With `Low` → `Sleepy` one-shot, `Dim` beacon, then `sleep` after 5 s.
  - Otherwise → `rails_on`, `Rotate` and interior on. ColdBoot (from the off switch) does the same, with no sound.
- **Taps:**
  - Roof → `Horn` plus `Pulse`.
  - BackLeft → `EngineStart`, then `LoopCmd::Idle` once the start one-shot finishes. **(Plan call:** the controller emits `Idle` 1200 ms after the tap, matching the length of the `EngineStart` clip from Task 8.) Interior on.
  - BackRight → `Siren` plus `FastFlash`, then `Rotate` after 3 s.
- **Driving:**
  - Forward or backward with `steps_per_s ≥ drive_threshold_hz` → `Drive` with `drive_rate = clamp(1.0 + 0.04*(steps_per_s - threshold), 1.0, 1.6)` and `drive_gain = 0.7 + 0.5*(drive_rate - 1.0)` (0.7 to 1.0), so both pitch and volume follow speed as the spec requires **(plan call)**. `Idle` sets `drive_gain = 0.7`.
  - Moving below the threshold → `Idle`.
  - 4 s after `last_motion_ms` → `Stop`.
  - The first motion after a motion wake starts the engine with `EngineStart` → `Idle`/`Drive`.
- **Reverse beeper:** `reversing` rising → `Beeper` with `oneshot_repeat=true`. Falling → `stop_oneshot`.
- **Pick-up:** `on_pickup` refreshes nothing except the spurious-wake guard, and never starts the engine.
- **Idle timeout:** 90 s after the last tap or `last_motion_ms` → `FadeOut`, then `sleep` 2 s later. Any tap during the fade cancels it and goes back to `Rotate`.
- **Spurious-wake guard (plan call):** after a `Touch` wake with no tap and no motion within 10 s → `FadeOut` → `sleep`.
- **Battery while awake:** `Cut` → immediate `sleep`. `Low` → no change until the next wake.

- [ ] **Step 1: Write the failing tests.** Helper `run(ctrl, from, to, step=10)` collects every `Commands`.

```cpp
TEST(ToyController, CutBatteryOnWakeSleepsImmediately)
TEST(ToyController, LowBatteryOnWakeIsSleepyThenSleepsAfter5s)   // Sleepy + Dim; sleep at >= 5000, not before
TEST(ToyController, MotionWakeTurnsOnRailsBeaconInterior)
TEST(ToyController, ColdBootIsSilent)                            // no oneshot in first 2 s
TEST(ToyController, RoofTapHornAndPulse)
TEST(ToyController, HammeringRoofRestartsHornEachTime)           // 10 taps 150 ms apart -> 10 Horn commands, state Awake
TEST(ToyController, BackLeftStartsEngineThenIdle)                // EngineStart at tap, Idle at +1200
TEST(ToyController, BackRightSirenFastFlashThenRotate)           // Rotate at +3000
TEST(ToyController, DriveRateFollowsSpeed)                       // 4 -> 1.0/0.7; 9 -> 1.2/0.8; 40 -> 1.6/1.0 (rate/gain)
TEST(ToyController, EngineStops4sAfterLastMotion)
TEST(ToyController, ReverseStartsAndStopsBeeper)
TEST(ToyController, PickupDoesNotStartEngine)
TEST(ToyController, IdleTimeoutFadesThenSleeps)                  // FadeOut at 90 000, sleep at 92 000
TEST(ToyController, TapDuringFadeCancelsSleep)
TEST(ToyController, SpuriousTouchWakeSleepsAfter10s)             // Touch wake, nothing else -> FadeOut at 10 000, sleep at 12 000
TEST(ToyController, CutWhileAwakeSleepsImmediately)
```

- [ ] **Step 2: Run the tests to verify they fail**
- [ ] **Step 3: Implement `ToyController`**
- [ ] **Step 4: Run the full host suite**
  Run: `ctest --test-dir firmware/host_tests/build`
  Expected: all PASS (about 64 tests).
- [ ] **Step 5: Commit**
  Commit message: `logic: toy controller state machine`.

---

### Task 8: Sound asset pipeline and placeholder sounds

**Files:**
- Create: `firmware/tools/make_sounds.py`, `firmware/tools/test_make_sounds.py`, `firmware/tools/gen_placeholder_sounds.py`, `firmware/tools/requirements.txt` (numpy, soundfile, pytest)
- Create: `firmware/sounds/src/` (WAV sources), `firmware/sounds/LICENSES.md` (source and licence per file)
- Create: `firmware/components/sounds/CMakeLists.txt`, `include/sounds/sounds.hpp`, `src/sounds.cpp`
- Generated, committed: `firmware/components/sounds/pcm/*.pcm`

**Interfaces:**
- Consumes: `logic::Clip`, `logic::SoundId` (Tasks 6 and 7).
- Produces: `const logic::Clip& sounds::clip(logic::SoundId id);`, mapping each `SoundId` to its embedded `.pcm`, linked via `EMBED_FILES`.
- **CLI:** `make_sounds.py SRC_DIR OUT_DIR`. For each `<name>.wav` in `SRC_DIR`:
  1. down-mix to mono
  2. resample to 22 050 Hz
  3. trim leading and trailing silence below −50 dBFS, except files whose name starts with `engine_idle` or `engine_drive`, which are loops and are not trimmed
  4. peak-normalise to −1 dBFS
  5. write `<name>.pcm` as s16le
- **Required names:** `horn`, `engine_start`, `engine_idle`, `engine_drive`, `siren`, `beeper`, `sleepy`. The script fails if any is missing.

- [ ] **Step 1: Write the failing tests** in `test_make_sounds.py`

```python
def test_resamples_and_downmixes(tmp_path):   # 44.1 kHz stereo 1 s sine -> 22050 samples mono
def test_peak_is_minus_1_dbfs(tmp_path):      # max abs == round(32767 * 10**(-1/20)) +- 1
def test_trims_silence_but_not_loops(tmp_path): # 0.5 s silence + 0.5 s tone: horn trimmed to ~0.5 s, engine_idle keeps 1.0 s
def test_missing_required_sound_fails(tmp_path):  # SystemExit with the missing name in the message
```

- [ ] **Step 2: Run the tests to verify they fail**
  Run: `python -m pytest firmware/tools -q`
  Expected: FAIL (module missing).
- [ ] **Step 3: Implement `make_sounds.py`**
  Use `numpy` FFT or polyphase resampling. No scipy dependency.
- [ ] **Step 4: Run the tests**
  Expected: 4 PASS.
- [ ] **Step 5: Write `gen_placeholder_sounds.py`**
  It imports `pitch/audio.py` and writes the seven required WAVs to `firmware/sounds/src/`:
  - `horn` = `double_honk()`
  - `engine_start` = `engine(1.2, ..., crank=0.5)`, which defines the 1200 ms used in Task 7
  - `engine_idle` = a 2.0 s engine at a constant 28 Hz, cut at a zero crossing so it loops seamlessly
  - `engine_drive` = the same at 40 Hz
  - `siren` = `siren(3.0)`
  - `beeper` = one 0.7 s beep cycle
  - `sleepy` = a descending `blip(660, 330, 0.4)`

  Record them in `LICENSES.md` as "synthesized, own work". Then run it and `make_sounds.py firmware/sounds/src firmware/components/sounds/pcm`.
- [ ] **Step 6: Implement the `sounds` component**
  It uses the `EMBED_FILES` symbols `_binary_<name>_pcm_start/_end`. Run `idf.py build`.
  Expected: build completes, and the app size reported by `idf.py size` is < 6 MB.
- [ ] **Step 7: Commit**
  Commit message: `sounds: asset pipeline, placeholder sounds, embedded component`.

---

### Task 9: Hardware layer — power, battery ADC, LEDs, audio out

**Files:**
- Create: `firmware/components/hw/CMakeLists.txt` (REQUIRES logic, sounds, driver, esp_adc, `espressif/led_strip` via `idf_component.yml`)
- Create: `hw/include/hw/pins.hpp` (the pin map table above as `constexpr gpio_num_t`), `hw/src/power.cpp`, `hw/src/led_out.cpp`, `hw/src/audio_out.cpp`, `hw/include/hw/hw.hpp`
- Create: `firmware/components/app_console/` (esp_console REPL over USB-Serial-JTAG), with commands added per task
- Create: `hardware/v0-wiring.md` (breakout-to-devkit wiring table using the pin map; MAX98357A GAIN pin strapped for the lowest gain, SD to GPIO42; 10 kΩ hall pull-ups to the switched rail; 100k/100k divider with an N-FET on GPIO18)

**Interfaces:**
- Consumes: `logic::Mixer`, `logic::BeaconRenderer`, `logic::Rgb`, `sounds::clip` (Tasks 6 and 8).
- Produces, in `hw.hpp`, namespace `hw`:

```cpp
void power_init();
void rails_set(bool on);                 // RAIL_EN; on: wait 5 ms; off: call prepare_pins_for_rail_off() first
void prepare_pins_for_rail_off();        // LED_DATA, I2S x3, AMP_SD low + gpio_hold_en; HALL_A/B input no-pull
void release_pin_holds();                // on wake, before rails_set(true)
uint32_t read_vbat_mv(float divider_ratio); // VBAT_SENSE_EN high, 2 ms, 8-sample average, EN low
void led_init();  void led_show(const logic::Rgb px[logic::kNumPixels]);   // RMT, GRB order
void audio_init(logic::Mixer& mixer);    // I2S std 22050 Hz mono 16-bit; task pulls mixer.render(256)
void audio_set_amp(bool on);             // AMP_SD
```

- **Console commands:**
  - `vbat`: prints `vbat=<mv>mV`
  - `rail on|off`
  - `led <off|rotate|flash|pulse|dim|fade>` and `interior on|off`
  - `play <horn|engine_start|siren|beeper|sleepy>` and `loop <idle|drive|stop> [rate]`

- [ ] **Step 1: Implement `power.cpp` and the `vbat`/`rail` commands; flash and verify**
  Run: `idf.py -p <port> flash monitor`, then type `vbat` with the bench supply at 3.60 V.
  Expected: `vbat=3600mV ±60`.
- [ ] **Step 2: Implement `led_out.cpp` and the `led`/`interior` commands; verify with the SK6812 ring on 3V3_SW**
  Expected:
  - `led rotate` sweeps about 1.2 revolutions per second
  - `led flash` blinks about 3 times per second
  - `interior on` fades warm white in

  Record the colour and stability at 3.3 V in `hardware/v0-validation.md` (spec risk 5).
- [ ] **Step 3: Implement `audio_out.cpp` and the `play`/`loop` commands; verify**
  Expected: each `play` sounds once, `loop drive 1.4` plays a higher-pitched loop, and a `play horn` during the loop ducks it audibly.
- [ ] **Step 4: Run the host suite and the device build**
  Run: `ctest --test-dir firmware/host_tests/build && cd firmware && idf.py build`
  Expected: all PASS, build complete.
- [ ] **Step 5: Commit**
  Commit message: `hw: power rails, battery ADC, LED and audio output with console`.

---

### Task 10: Hardware layer — touch, accelerometer and hall inputs

**Files:**
- Create: `hw/src/touch_in.cpp`, `hw/src/accel_lis2dw12.cpp`, `hw/src/hall_in.cpp`; extend `hw.hpp`

**Interfaces:**
- Consumes: `logic::TapDetector`, `QuadratureDecoder`, `MotionTracker`, `Vec3`, `Zone`, `Settings`.
- Produces:

```cpp
void touch_init();                                   // TOUCH1, TOUCH2, TOUCH4; FSM timer mode
uint32_t touch_read_raw(logic::Zone z);
void accel_init();                                   // LIS2DW12: ODR 12.5 Hz low-power, FS +-2 g,
                                                     // wake-up threshold 2 LSB (62.5 mg), INT1 = wake-up, latched
logic::Vec3 accel_read();
void accel_clear_int();
void hall_init(logic::MotionTracker& tracker, bool invert); // any-edge ISR on both pins -> decoder -> tracker.on_step
```

- **Console commands:**
  - `touch raw` streams all three raw values at 10 Hz until a key is pressed.
  - `touch thr <zone> <ratio>` saves to NVS.
  - `accel` prints a Vec3.
  - `hall` prints `MotionState` at 5 Hz.

- [ ] **Step 1: Implement touch and the console commands; calibrate through the real shell**
  Fit the copper foil electrodes inside the cab roof and back wall. Run `touch raw`.
  Expected: an untouched baseline that's stable within ±0.5 %, and a finger on the outside raising the value by at least 2× the ratio set.
  Record the per-zone raw values and the chosen ratios in `hardware/v0-validation.md`.
- [ ] **Step 2: Check crosstalk between T2 and T3**
  Touch T2 only and watch the T3 rise.
  Expected: T3 rises by < 50 % of its threshold. If not, record it, and plan the merged back-wall zone from spec §4.3 as a follow-up.
- [ ] **Step 3: Implement the accelerometer; verify**
  Expected: `accel` at rest reads about (0, 0, 1) g, and a nudge sets INT1 (GPIO5 reads high).
- [ ] **Step 4: Implement the hall input; verify**
  Expected: 20 forward pushes report Forward, 20 backward pushes report Backward with reversing true, and the speed rises with push speed.
  Record the results and the magnet and bracket fit (spec risk 3).
- [ ] **Step 5: Commit**
  Commit message: `hw: touch, accelerometer and hall inputs`.

---

### Task 11: Main loop, sleep and wake integration

**Files:**
- Modify: `firmware/main/main.cpp`
- Create: `hw/src/sleep.cpp`; extend `hw.hpp`
- Create: `firmware/components/app_settings/` (NVS load into `Settings`, then `clamp_to_limits`)

**Interfaces:**
- Consumes: everything above.
- Produces:

```cpp
logic::WakeReason hw::wake_reason();       // ext0 -> Motion, touchpad -> Touch, else ColdBoot
[[noreturn]] void hw::enter_deep_sleep(bool touch_wake);
// order: audio_set_amp(false); prepare_pins_for_rail_off(); rails_set(false); accel_clear_int();
// esp_sleep_enable_ext0_wakeup(GPIO5, 1); if touch_wake: touch_pad_sleep_channel_enable(TOUCH1) +
// esp_sleep_enable_touchpad_wakeup(); gpio_deep_sleep_hold_en(); esp_deep_sleep_start();
```

- **Main loop:** a 10 ms tick. Each tick it:
  1. updates the three `TapDetector`s, which feed `on_tap`
  2. feeds `on_motion` with the tracker state, or the `AccelDirection` steps when `!hall_fitted`
  3. checks `TiltMonitor`, which feeds `on_pickup`
  4. reads the battery every 60 s and feeds `on_battery`
  5. applies `Commands` to the mixer, beacon and rails, using `sounds::clip`
  6. renders the LEDs every 20 ms
  7. calls `enter_deep_sleep(settings.touch_wake_enabled)` when `sleep` is set

  On boot:
  1. `release_pin_holds()`
  2. a single `read_vbat_mv` → `classify_once` → `on_wake(wake_reason(), level, now)`
  3. reset each `TapDetector` to its current raw value
  4. set the tilt reference

- [ ] **Step 1: Implement and flash; run the play-through on the bench**
  Expected sequence:
  - a nudge wakes it with the beacon and interior light
  - a roof tap honks
  - a back-left tap starts the engine, then idle
  - a back-right tap plays the siren with fast flash
  - pushing changes the engine pitch, and rolling backwards beeps
  - 90 s untouched → fade-out → sleep
  - a nudge wakes it again
- [ ] **Step 2: Measure deep-sleep current, with touch wake off then on**
  Remove the devkit's power LED and USB-UART path, or power through 3V3 with USB disconnected, and remove the breakout LEDs and regulators. Use a µA meter (µCurrent, PPK2 or similar) in series.
  Expected: ≤ 50 µA total with touch wake **on** → set `touch_wake_enabled` default `true`. Otherwise leave it `false`.
  Record both numbers in `hardware/v0-validation.md` (spec risk 2).
- [ ] **Step 3: Simulate a low battery on the bench supply**
  Expected:
  - at 3.25 V: the sleepy tone and a dim beacon, then sleep after 5 s
  - at 2.95 V: no rails, straight back to sleep
- [ ] **Step 4: Commit**
  Commit message: `firmware: main loop with sleep/wake integration`.

---

### Task 12: v0 validation record and toy fit

**Files:**
- Create/complete: `hardware/v0-validation.md`, with one section per spec §5 v0 exit criterion, each with result, numbers, date and photos
- Create: `hardware/measurements.md`, recording every cavity listed in spec §4.9 with calliper values and photo references
- Create: `hardware/restoration.md`, listing every opened screw, added hole and adhered electrode, as they happen

- [ ] **Step 1: Measure cavities and record them in `measurements.md`**
  Truck cab, dome mounts, behind the engine block, the underside battery area, the rear wheel hub and axle, and the crane cab.
- [ ] **Step 2: Loudness check**
  With the speaker behind the engine block, measure at 50 cm (phone SPL app, A-weighted) for horn and siren at `kMaxVolume`.
  Expected: ≤ 75 dB(A). Look up the current EN 71-1 hand-held toy limit and record it. If loudness is over, lower `kMaxVolume`, re-run the host tests and record the new value (spec risk 4).
- [ ] **Step 3: Beacon check through the original dome at the capped brightness**
  Expected: clearly visible indoors, not glaring at 30 cm. Adjust `kMaxBeaconBrightness` if needed and record it.
- [ ] **Step 4: 10-minute play session in the toy**
  An adult pushes, lifts and grips the truck by its sides, plus a session with the child if appropriate.
  Expected: no false taps, and all three zones respond. Record the counts.
- [ ] **Step 5: Mark each exit criterion in `v0-validation.md` as pass or fail**
  List the follow-ups for the v1 PCB plan: pin map confirmed, LED supply choice, touch wake choice, `kMaxVolume`, and the crosstalk result.
- [ ] **Step 6: Commit**
  Commit message: `hardware: v0 validation, measurements, restoration log`.
