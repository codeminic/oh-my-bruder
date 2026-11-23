# Beacon Light & Sound Retrofit — Build Design

Date: 2026-11-22 · Status: approved · Builds on [goal.md](../../../goal.md) (requirements) and the pitch video in `pitch/`.

Items marked **(call)** are decisions made while writing this spec, not ones explicitly made by the owner. Challenge them freely.

Scope assumption **(call)**: this is a single unit for the owner's own family. Safety verification is careful home testing (drop test, measured loudness, the goal.md §10 checklist), not formal EN 71 certification.

---

## 1. Intent

A Bruder Tele-Crane TC 4500, a gift from the '90s with sentimental value, is now played with by the owner's 1.5-year-old daughter. The retrofit adds:

- a rotating orange light in the existing empty beacon domes
- a warm interior light in the truck cab
- toy sounds: horn, engine, siren and reverse beeper

A toddler must be able to play with it without buttons, switches or modes, and it must be safe for her. The toy itself has to survive: nothing visible changes, and the retrofit can be undone.

The pitch video (`pitch/out/oh-my-bruder-pitch.mp4`) shows the target experience:

- tap the cab roof and the horn sounds with the beacon spinning
- push the truck and the engine sound follows
- roll it backwards and it beeps

### Success
- She plays with it unprompted, and the touch zones and motion respond reliably for her, not just for an adult.
- A set of batteries lasts weeks of normal play, and the toy never drains while sitting on the shelf.
- A parent can open it, swap the batteries, and if ever needed remove the whole retrofit and restore the original toy.

### Goals (v1, the truck)
- A rotating beacon on the **truck cab**.
- A **cab interior light**.
- **Sounds:**
  - horn, siren and engine on touch
  - engine following push speed
  - reverse beeper when rolling backwards
- **Wake:** on touch or motion. **Sleep:** automatic.
- **Batteries:** 3× NiMH AA, swapped by a parent.
- **Wheel sensors:** magnets and hall sensors for reliable direction and speed.

### v2 (designed now, built after v1 works)
- A **crane-cab beacon**: a self-contained module on the turret, synced over radio.

### Non-goals
- Headlights and tail lights.
- Crane interior light.
- Sensing crank or turret rotation.
- A charging dock.
- An app. Configuration over BLE may come later and is not needed in v1.
- Charging inside the toy (NiMH is charged externally).

### Anti-goals (failure even if it "works")
- Any visible modification, or drilling or gluing on visible original surfaces.
- Exposed wires or detachable small parts. No button cells anywhere.
- Lithium-ion or LiPo chemistry.
- Loud enough to hurt held to an ear, or bright or strobing enough to bother her eyes.
- Standby drain that kills the batteries in weeks while unused.
- Unreliable triggers, where she has to hold it a particular way or it fires on its own.

---

## 2. Constraints (owner decisions)

| # | Constraint |
|---|---|
| C1 | **Reversible, no visible change.** Opening the toy through its existing screws is fine. Small screws or self-tapping holes are allowed **only on hidden inside or underside surfaces**, for example for the battery-cover latch or carrier mounts. "I don't want to tear everything apart." |
| C2 | Toddler-robust: no exposed wires and no detachable small parts. |
| C3 | Battery is **3× NiMH AA (LSD) for now**. The design must not hard-bind to NiMH, so LiFePO4 stays a drop-in option later (see §4.1). |
| C4 | The chassis has room for a hidden 3× AA compartment on the underside (owner confirmed). Exact dimensions are still to be measured. No fallback pack size is planned. |
| C5 | Wheel hall sensors are acceptable even though more invasive, as long as C1 holds (no permanent damage to the wheel or axle). |
| C6 | Near-zero standby drain, with no main switch the child has to use. |
| C7 | Volume and brightness hard-capped. |
| C8 | Hobby-buildable: hand-solderable, or a JLCPCB-assembled PCB plus 3D-printed parts. |

---

## 3. Approaches

### 3.1 Controller architecture

| Option | Verdict |
|---|---|
| **A. ESP32-S3 handles everything: touch, LEDs, audio, sleep, radio** | **Chosen.** It's the only option that does native touch, deep sleep in the tens of µA, and radio for the v2 crane module, all with one chip. |
| B. Ready-made MP3 sound module plus a separate blinker | Rejected. These modules idle at several mA, have no touch sensing, and need two separate circuits. |
| C. Small MCU plus an MP3 module | Rejected. It has more parts than A and gains nothing once A's firmware exists. |

### 3.2 Build path

| Option | Trade-off |
|---|---|
| Custom PCB from day one | Smallest, but every mistake costs a respin, and it gets laid out before touch and cavities are verified. |
| Off-the-shelf breakouts only | No PCB work, but bulky and full of wires, and the breakouts' LEDs and regulators leak hundreds of µA, which drains the AAs in weeks. |
| **Staged: v0 breakouts → v1 custom PCB** | **Chosen by the owner.** v0 proves touch through the real shell, the hall sensors, loudness and the firmware. The PCB is then laid out from measured cavities. Firmware is shared because the pin mapping is identical (this needs a full-pin S3 devkit in v0, see §5). |

---

## 4. System design

```
 3×NiMH AA ─ PTC ─ rev-pol FET ─┬─ VBAT_SENSE (switched divider) ─► ADC
  (battery board,               │
   2-pin JST-PH)                ▼
                         Buck-boost 3.3 V (low Iq) ── always-on 3V3
                                │
           ┌────────────────────┼───────────────────────────────┐
           ▼                    ▼                               ▼
      ESP32-S3-MINI-1     Accelerometer (INT→RTC GPIO)     Load switch ─► 3V3_SW
      · touch pads ◄── copper electrodes (roof / door L / door R)  │
      · RMT ─► LED data ────────────────────────────────────────── ├─► SK6812 ring (6) + interior LED
      · I²S ─► MAX98357A ─► speaker                                ├─► MAX98357A VDD (+ SD pin)
      · GPIO ◄── 2× hall latch (axle) ◄─────────────────────────── └─► Hall sensors VDD
      · ESP-NOW ⇢ (v2) crane-cab module
```

### 4.1 Power — NiMH now, chemistry-agnostic main board
- **The battery board is a separate small board or holder** in the underside compartment. It connects to the main board through one 2-pin keyed connector (JST-PH or similar), and contains:
  - the cell holder
  - the PTC fuse
  - reverse-polarity protection
- **The main board accepts 1.8–5.5 V** on VBAT through a low-Iq buck-boost (TPS63802 class, Iq ~11 µA) giving 3.3 V. That range covers:
  - 3× NiMH: 3.0–4.2 V
  - 1× LiFePO4: 2.5–3.65 V
  - 2× NiMH for the v2 crane module
- **Chemistry lives outside the main board.**
  - The low-voltage cutoff and fuel-gauge curve are **firmware config** (NiMH 3S: warn at 3.3 V, hard cut at 3.0 V, i.e. 1.0 V/cell).
  - A future LiFePO4 option is a new battery board carrying a LiFePO4 charger (3.6 V CV), 1S LiFePO4 protection and USB-C. The main board does not change.
- **Battery sense:** a divider on **VBAT**, switched on its **high side**: a P-FET in series with the top resistor, driven by an N-FET from VBAT_SENSE_EN (high = on). With the switch off, GPIO6 never sees VBAT and the divider draws nothing in sleep. (Ruling R11: a low-side switch would leave GPIO6 pulled up to VBAT through the top resistor, injecting current through the clamp diode above ~3.6 V.) An optional node capacitor on GPIO6 must stay at **≤ 4.7 nF** so the node settles inside the 2 ms enable window. It's read on wake and every 60 s while awake. (3V3_SW is regulated and can't be used for this.)
- **Off switch (owner decision):** a full power cut, always accessible without tools. A slide switch in the battery line, mounted in the **printed battery cover** and operated from outside.
  - It disconnects the battery from everything, so the toy draws 0 µA. It's for transport, quiet time and storage.
  - **Toddler-proof (call):** the actuator sits recessed below the cover surface and is stiff, so it needs a pen tip or fingernail. It's on the underside only, captive in the cover, with nothing that can come off.
  - The switch is wired to the battery board, so the cover gets a short, strain-relieved lead or spring contacts. It must survive the cover being opened for battery swaps.
  - Firmware needs nothing special: switching back on is a normal cold boot into AWAKE, with a short beacon sweep as a "hello".
- **Switched rail 3V3_SW:** a load switch with true disconnect (TPS22918 class) feeds the LEDs, amp and hall sensors. Addressable LEDs leak about 0.5–1 mA each when dark, so they **must** be fully unpowered in sleep.

### 4.2 Sleep budget (target ≤ 50 µA total, measured in v0)

| Item | Target |
|---|---|
| ESP32-S3 deep sleep with RTC wake | ~8–10 µA |
| Touch wake in deep sleep | **unknown, measure in v0** (see §4.3) |
| Accelerometer in wake-on-motion mode | ~1–2 µA |
| Buck-boost Iq | ~11 µA |
| Load switch, divider, leakage | < 2 µA |

On 2000 mAh LSD NiMH this works out to years. Self-discharge dominates.

### 4.3 Touch
- **Electrodes:** copper foil, at least 15×15 mm, on the inside of the shell. Each is held by a printed insert where possible, or by the foil's own adhesive, which peels off cleanly. A short shielded or twisted lead runs to the main board.
- **v1 zones.** The owner decided that all zones sit on the **top or back of the cab**, where hands that push the truck by its sides and doors don't rest. Which sound goes on which zone is **(call)**:

| Zone | Location | Sound | Light |
|---|---|---|---|
| T1 | Truck cab roof, around the beacon | **Horn** (double honk) | Beacon pulse brighter for 1 s |
| T2 | Cab back wall, left half | **Engine start** → idle loop | Interior light on |
| T3 | Cab back wall, right half | **Siren** (3 s) | Beacon in fast-flash mode while it plays |

- **Crosstalk fallback:** T2 and T3 share a small wall. If v0 shows they trigger each other, they merge into one back-wall zone that steps through engine → siren → horn on each tap.

- **Tap detection:** touch ≥ 40 ms, then release within 1.5 s, counts as a tap. Contact longer than 1.5 s is ignored and the baseline adapts, so a hand resting on a zone does nothing.
- **Robustness:**
  - baseline recalibration on every wake and drift tracking while awake
  - hysteresis
  - per-zone thresholds stored in NVS and set by a calibration routine run from serial in v0
- **Wake from touch:** the ESP32-S3 can wake from deep sleep on **only one** touch pad. That pad is T1. The S3's touch reading rises when touched, which is the opposite of the classic ESP32, so the threshold logic must follow the S3 convention. The sleep current of touch wake depends on the measurement interval. **The v0 gate:**
  - If total sleep current **with** T1 touch wake stays ≤ 50 µA (the v1 exit criterion), wake on T1 too.
  - Otherwise wake on motion only. Touch is active while awake, and picking up the toy to tap it wakes it anyway.

### 4.4 Motion: accelerometer and wheel hall sensors
- **The accelerometer** (LIS2DW12 or LIS3DH class) stays always on in low-power wake-on-motion mode. Its INT pin goes to an RTC GPIO, so it is the **primary wake source**. While awake it also detects lifting and shaking: a big tilt change means "picked up" and does not trigger the engine sound.
- **Wheel sensing (v1, owner decision):**
  - Magnets go into one rear wheel hub. 4 magnets of 3×2 mm with alternating poles is the starting point (call).
  - The magnets sit in a **3D-printed insert that press-fits into the hub cavity**. No glue on the original wheel, and the hub must be measured first.
  - Two bipolar hall **latches** (DRV5013 class) sit on a printed bracket clipped or screwed to a hidden chassis surface next to the wheel. They're offset by **½ a magnet pitch** (plus any whole number of pitches). With alternating poles, one electrical cycle spans two magnets, so this gives 90° quadrature.
  - The order of the two outputs gives **direction**. The edge rate gives **wheel speed**.
- **Hall power:** the sensors **and their pull-ups** run from 3V3_SW, so they're off in sleep. They are not wake sources; the accelerometer catches the first push.
- **Fallback:** if the hall sensors are not fitted, a firmware flag enables the accelerometer heuristic from goal.md §4.5A instead.
- **Behaviour:**
  - The engine drive sound's pitch and volume follow wheel speed. It drops to idle below a threshold and stops 4 s after the last motion.
  - The reverse beeper plays while moving backwards for more than 0.3 s, and stops 0.5 s after reversing ends.

### 4.5 Audio
- **Amp:** a MAX98357A (I²S, mono) with its SD pin wired to a GPIO for shutdown, powered from 3V3_SW. The GAIN pin is strapped to the **lowest gain**.
- **Speaker:** 8 Ω, 0.5–1 W, 20–28 mm, mounted behind the perforated silver engine block in a printed baffle or cup, which matters for bass and loudness.
- **Volume cap, two layers:**
  - Hardware: lowest gain strap, plus an optional series resistor fitted after the v0 loudness test.
  - Firmware: a max digital level that is not configurable at runtime.
  - **Target:** within EN 71-1 hand-held toy limits. The builder must verify the current figures; the working target is ≤ 75 dB(A) at 50 cm.
- **Sounds.** The owner decided they don't need to match the pitch video. The source is open: synthesized, self-recorded, or CC0/royalty-free libraries, as long as the licence allows use in the toy. `pitch/audio.py` is an optional starting point only. The engine loop must loop seamlessly and suit being pitch-shifted.
  - Format: 16-bit mono WAV or IMA-ADPCM at 22.05 kHz, stored in a flash partition. An 8 MB flash module gives plenty of space.
  - A small script `firmware/tools/make_sounds.py` converts source files (normalise, trim, resample, encode) into the flash image.
- **Mixer:** two channels.
  - A **loop layer** for engine idle or drive, pitch-shifted by resampling.
  - A **one-shot layer** for the horn, siren and beeper, ducking the loop to 40 %.
  - A new one-shot interrupts the current one. The same zone tapped again restarts it.

### 4.6 Light
- **Beacon:** a ring of **6× SK6812 in a 2020 package** on a round PCB, about 14 mm across (sized to the dome mount after measuring). It sits **under** the original dome, held by a printed collar that clamps into the existing dome mount.
- **Interior light (call):** one more **SK6812 2020 RGB**, the same part as the ring, at the end of the same data chain and driven to a warm-white mix (about R255 G140 B40, tuned in v0). Warm-white addressable LEDs are RGBW/WWA parts with a 4-byte format and can't share a 3-byte RGB chain. It sits behind the dashboard or under the cab ceiling. It's diffused by a printed light pipe or diffuser, with no point light visible from outside.
- **Effects:**
  - **rotate (default):** a 1.2 Hz sweep with a soft tail
  - **fast-flash:** during the siren, at ≤ 3 Hz
  - **pulse:** on the horn
  - **fade-out:** before sleep
- **No harsh strobe:** never above 3 Hz at full contrast.
- **Brightness cap:**
  - firmware global max (start at 25 %, tune in v0)
  - the interior light at ≤ 10 %
- **Supply:** the LEDs run from 3V3_SW. SK6812 parts are typically specified for 3.5 V minimum, so v0 must verify their colour and stability at 3.3 V. If they fail, power the LED rail from switched VBAT. A fresh pack at about 4.3 V puts the data-high threshold at about 3.0 V, so the PCB **always** has a level shifter footprint (single-gate 74AHCT1G125 class, powered from the LED rail) on the data line. It's fitted when the LEDs run from VBAT.

### 4.7 Firmware
- **Stack (owner decision): C++ on ESP-IDF 5.x**, Espressif's official framework, built with `idf.py` and the official VS Code ESP-IDF extension. No Arduino layer and no PlatformIO, whose official ESP32 platform lags Espressif's releases. The repo layout is `firmware/`, one IDF project with components per subsystem (power, touch, motion, audio, light, link). The v2 crane module is a second IDF project in the same tree, sharing the link component.
  - **Rejected:** C# on nanoFramework (interpreted, too slow for real-time audio, adds runtime start-up delay after every wake, S3 touch support unclear) and Rust (works through esp-idf-hal, but needs Espressif's own Xtensa toolchain and has far fewer examples to draw on).
- **States:**
  - **SLEEP:** 3V3_SW off, amp shut down. Wake sources are the accelerometer INT, plus T1 touch if the v0 gate allows it.
    - **No back-powering:** before 3V3_SW turns off, every GPIO going to an unpowered part (LED data, I²S BCLK/LRCLK/DIN, amp SD, hall inputs, the sense FET) is driven low or set high-impedance and latched with RTC/GPIO hold. Otherwise current leaks through the parts' protection diodes and breaks the sleep budget.
  - **WAKE:**
    1. Recalibrate touch, power up 3V3_SW, read the battery.
    2. If the battery is low, play a short "sleepy" tone, show a dim beacon, and go back to sleep after 5 s.
  - **AWAKE:**
    - The beacon rotates and the interior light fades in.
    - Touch and motion drive the sounds.
    - Waking by motion with wheel movement starts the engine sound. Waking by a pick-up (tilt only) starts the beacon only.
  - **IDLE TIMEOUT:** 90 s after the last touch or wheel motion, fade out over 2 s, then go to SLEEP.
- **Config:** a header file plus NVS overrides:
  - battery chemistry thresholds
  - brightness and volume caps (not exceeding the compile-time maximums)
  - touch thresholds
  - hall fitted yes/no
  - crane link on/off
- **Debug:** a serial console in v0 for calibration and current measurements.
- **Crane sync (v2):** while awake, the main module broadcasts the beacon phase and mode over **ESP-NOW** every 250 ms.

### 4.8 Crane-cab module (v2, design for now)
- **Hardware:**
  - a self-contained board in the crane cab: ESP32-C3 (or S3), its own LIS2DW12, and a 6-LED ring under the crane dome
  - 2× NiMH AAA, or 3× if space allows, through the same buck-boost family
  - nothing crosses the turret pivot
- **Behaviour:**
  1. Waking on its own accelerometer: the turret moves whenever the truck is played with.
  2. Then it listens for ESP-NOW for 2 s.
  3. If the main module is heard, it locks to its beacon phase and mode.
  4. If not, it runs its own rotation, and sleeps after 60 s without motion.
- **Main board impact in v1:** none. The radio is on-chip and the protocol is reserved.

### 4.9 Mechanical integration
- **Cavities to measure first:**
  - truck cab interior
  - dome mounts (truck and crane)
  - the space behind the engine block
  - the chassis underside between the axles (battery compartment)
  - one rear wheel hub and its axle surroundings (hall sensors)
  - the crane cab interior (v2)

  Photos with a ruler, plus calliper measurements, go in `hardware/measurements.md`.
- **Printed parts (PETG or ABS):**
  - beacon collar
  - interior light diffuser
  - speaker cup
  - main-module carrier, clamping or screwing into existing bosses
  - battery compartment with a screw-locked cover (one hidden screw) carrying the recessed off switch
  - hall-sensor bracket
  - wheel-hub magnet insert
- **Wiring:**
  - thin silicone wire, strain-relieved at both ends
  - routed through existing gaps (the dome-mount opening, the cab-to-chassis interface)
  - **connectors at the main board** so each subassembly can be removed
- **Restoration log:** `hardware/restoration.md` records every opened screw, added screw hole and adhered electrode.
- **Conformal coating** on the main board and LED boards (saliva and spills).

---

## 5. Stages and acceptance

### v0: breakout prototype (bench, then in the toy)
- **Parts:**
  - ESP32-S3-DevKitC-1 (N8 variant), or another board that brings out all needed RTC and touch GPIOs. The XIAO ESP32-S3 has only 11 GPIOs, and the design needs about 16.
  - MAX98357A breakout and speaker
  - LIS2DW12 or LIS3DH breakout
  - 2× DRV5013 and magnets
  - an SK6812 2020 ring
  - copper foil
  - a TPS63802-class breakout
- **Pin mapping:** identical to the planned v1 PCB.
- **Exit criteria:**
  1. All three touch zones trigger reliably **through the actual shell**, and holding or pushing the truck causes no false triggers (10-minute play session).
  2. Hall direction and speed are correct over 20 forward/back pushes, and the magnet insert and bracket fit without damage.
  3. Loudness is within the target from §4.5, measured at 50 cm.
  4. The beacon looks right through the original dome at the capped brightness.
  5. Deep-sleep current is measured **with breakout LEDs and regulators removed or bypassed**. This answers the touch-wake gate in §4.3.
  6. The firmware state machine from §4.7 runs end to end.

### v1: custom main PCB and printed parts, installed
- **Main PCB:**
  - ESP32-S3-MINI-1 (8 MB flash)
  - buck-boost, load switch, MAX98357A, accelerometer
  - connectors for battery, speaker, LED chain, hall sensors and the three electrodes
  - shaped to the measured carrier, JLCPCB-assembled
- **Also:** a small beacon LED ring PCB and the battery board (holder, PTC, reverse-polarity FET).
- **Exit criteria:**
  1. Sleep current ≤ 50 µA.
  2. Everything in the safety checklist in goal.md §10 passes, including the drop test (1 m onto hard floor, 5 orientations).
  3. A one-week family play test with no false triggers that bother anyone and no battery change needed.

### v2: crane-cab module
- **Acceptance:** wakes with play, syncs within 2 s, and battery life is at least on par with the truck.

---

## 6. Left to the builder
- Exact part numbers and alternates within the classes named here, and checking that the stock is actually available.
- The pin assignment. It must use RTC-capable GPIOs for the accelerometer INT and the touch pads, and keep touch traces away from the LED data and speaker lines.
- The PCB outline and layout, set once the measurements exist.
- All CAD for the printed parts.
- Magnet count and pitch after measuring the hub.
- Firmware module structure and the test approach.
- Exact sound timings and envelopes, within the behaviour above.

## 7. Risks to retire in v0
1. Touch sensitivity through roughly 2–3 mm of ABS, with no ground reference, in a toddler's hands.
2. Touch-wake sleep current on the ESP32-S3.
3. Whether the hub cavity takes a magnet insert without permanent change.
4. Speaker loudness and quality behind the engine block.
5. SK6812 behaviour at 3.3 V.
