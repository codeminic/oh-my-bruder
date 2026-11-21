# Bruder Tele-Crane TC 4500 – Beacon Light & Sound Retrofit Concept

## 1. Context

A vintage Bruder Tele-Crane TC 4500 toy truck (1980s, originally a childhood gift) is now used by a 1.5-year-old. The goal is a **minimally invasive** retrofit that adds:

1. **Light in the existing rotating beacons** – the orange, transparent plastic domes are currently empty.
2. **A horn / sound module** that can play several different sounds.

The original Bruder light/sound modules do not fit this model, so the electronics are custom-built. A custom PCB and 3D-printed parts are acceptable. Firmware (if any) will be developed with AI assistance.

This document describes requirements and architecture. Component names are **examples only** and are not binding decisions.

---

## 2. Scope

### In scope
- Light effect (rotating / flashing orange) in the beacon on the **truck cab**
- Light effect in the beacon on the **crane cab** *(optional, see section 7)*
- Sound module with multiple sounds (e.g. horn, engine, reverse beeper, siren)
- Battery, charging or battery swap, controls, enclosure/mounting
- **Nice to have:** interior light in the truck cab (driver's cabin)

### Out of scope (possible later extensions)
- Headlights, tail lights, crane cab interior light
- Crank / turret rotation sensing
- Charging dock with display

---

## 3. Constraints

| # | Constraint | Rationale |
|---|---|---|
| C1 | **Minimally invasive**: no visible modifications; reuse existing cavities, openings and screw bosses; avoid drilling and gluing on original parts; retrofit should ideally be **reversible** | Sentimental value of the original toy |
| C2 | **Toddler-robust**: no exposed wires, no detachable small parts | User is 1.5 years old; choking and breakage hazard |
| C3 | **Safe battery chemistry**, no unprotected Li-ion/LiPo | Fire risk in a children's toy |
| C4 | Battery either **swappable** (standard cells) or **safely rechargeable** in the toy | Usability |
| C5 | **Near-zero standby drain** | Toy sits unused most of the time |
| C6 | Operable by a toddler without modes or a power switch | Usability |
| C7 | Limited volume and brightness | Toddlers hold toys to their ears and eyes |
| C8 | Simple to build and maintain | Hobby project |

---

## 4. Functional requirements

### 4.1 Beacon light
- Orange light inside the existing transparent domes; domes stay original
- Effect: rotating (several LEDs in a ring, sequentially lit) or flashing (single LED)
- LED carrier is a small round PCB or 3D-printed insert sitting **under** the dome, fixed without glue on the original if possible (clamped, press-fit or using the existing dome mount)
- Wiring routed internally through existing openings
- Brightness capped

### 4.2 Truck cab interior light (nice to have)
- Warm white light inside the driver's cabin, visible through the windows
- Behaviour: on while the toy is awake, or dimmed / blinking in sync with sounds (e.g. "driver turns on the light" when the engine starts)
- Single small LED mounted invisibly at the cab ceiling or behind the dashboard; fed from the same switched LED rail / data line as the truck cab beacon (short wiring, the beacon sits directly on the cab roof)
- Low brightness, diffuse (no point light visible from outside)

### 4.3 Sound
- Several sounds, e.g. horn, engine start/idle, reverse beeper, siren/warning signal
- Sounds stored on the device (flash or micro-SD)
- Hard volume cap
- Speaker placed in an existing cavity; candidate: behind the perforated silver "engine block" on the chassis side (acts as a speaker grille without modification)

### 4.4 Triggers
**No mechanical push buttons.** Interaction is via:
- **Capacitive touch** zones behind the original plastic shell (primary, see 4.4.1)
- Motion (picking up / pushing the toy, see 4.5)

#### 4.4.1 Capacitive touch
- **Principle:** an electrode (copper foil / copper tape or a small flex PCB) is placed on the **inside** of the plastic shell. A finger on the outside changes the electrode's capacitance; no hole, no moving part, nothing visible.
- **Feasibility:** works through typical toy plastic (~2–3 mm ABS). Also works in battery-powered devices without earth connection, with somewhat lower sensitivity → use generously sized electrodes (e.g. ≥ 15×15 mm). To be verified on the actual shell.
- **Candidate zones:**
  - Truck cab roof around the beacon base → horn ("press the beacon")
  - Cab side / door → other sounds
  - Crane cab roof → beacon / siren *(only if turret electronics exist)*
- **Implementation options:**
  - MCU with built-in touch peripheral (e.g. ESP32-S3; ESP32-C3 has none), optionally with wake-from-deep-sleep on touch
  - Dedicated low-power touch controller IC (single or multi-channel) whose output wakes the MCU
- **Pitfalls and mitigations:**
  - Child holds the toy at the touch zone → place zones where hands do not rest while pushing; react to **taps** (touch + release) rather than long contact; long continuous contact is ignored
  - Saliva, wet hands, humidity → automatic baseline recalibration, hysteresis, debouncing
  - Touch wake increases sleep current → measure; alternatively wake by motion and enable touch only while awake
  - Keep electrode traces short and away from LED data lines and the speaker

### 4.5 Motion and direction detection (optional)
Purpose: engine sound when the toy is pushed, reverse beeper when it moves backwards.

| Approach | Principle | Invasiveness | Reliability | Status |
|---|---|---|---|---|
| **A. Accelerometer heuristic** | At standstill, store gravity vector as reference (compensates tilt). Direction of the first acceleration impulse after standstill defines the travel direction until the next standstill; negative impulses during travel are treated as braking | **None** – sensor sits on the main PCB, also used for wake-up | Moderate: shaking, lifting, dropping or back-and-forth pushing can cause false reverse beeps | **Baseline** |
| B. Wheel sensor (quadrature) | Small magnets inside one wheel hub + two offset hall sensors on the chassis; switching order gives direction, pulse rate gives speed (e.g. engine pitch follows speed) | **Significantly higher** – magnets in the wheel, sensors and wiring at the axle | High | **Feasibility to be checked** (space at axle, mounting without drilling, reversibility) |

Notes:
- Integrating acceleration to velocity is not viable (drift within seconds).
- A gyroscope does not help with linear direction.
- Firmware should debounce and accept occasional misdetection; for a toy this is acceptable.
- PCB may reserve two optional hall inputs so that B can be retrofitted without a redesign.

### 4.6 Power behaviour
- Wakes on interaction, sleeps automatically after inactivity (e.g. 1–2 min)
- No user-operated main switch needed for the child

---

## 5. System architecture

```mermaid
flowchart LR
  BAT[Battery<br/>+ protection / charger] --> PWR[Power conversion<br/>always-on + switched rail]
  PWR --> CTRL[Controller<br/>MCU or sound module]
  IN[Triggers<br/>button / motion] --> CTRL
  CTRL --> SND[Amplifier + speaker]
  CTRL --> BCN1[Beacon LEDs<br/>truck cab]
  CTRL -.nice to have.-> CAB[Interior light<br/>truck cab]
  CTRL -.optional.-> LINK[Turret link]
  LINK -.-> BCN2[Beacon LEDs<br/>crane cab]
```

### Placement principle
- One compact main module (battery + electronics + speaker) in an **existing cavity** of the chassis or truck cab, held by a 3D-printed carrier that clamps or screws into existing bosses.
- Only thin internal wires to the beacon(s).
- Nothing visible from the outside except the light itself and, if chosen, a button.

### Controller options

| Option | Description | Pros | Cons |
|---|---|---|---|
| **A. Microcontroller + audio amp** (e.g. ESP32-class MCU + I2S amp) | MCU drives LEDs, plays sounds, handles sleep and triggers | Full flexibility (effects, multiple triggers, deep sleep, later extensions, configuration via BLE) | Firmware needed |
| **B. Ready-made sound module** (MP3 player module with SD card and trigger inputs) + simple LED blinker | Sound module plays files on button press; separate blink/rotation circuit | Little or no firmware | Higher standby current unless power-switched; less flexible; two separate circuits |
| C. Small MCU + ready-made sound module | MCU controls power, LEDs and triggers; module plays sounds | Simple firmware, easy sound handling | More parts than A |

---

## 6. Interaction concept (toddler-proof)

| Element | Function | Notes |
|---|---|---|
| **Touch zone at the truck cab beacon** | Tap the cab roof / beacon area → horn + beacon | Natural target for a toddler; invisible electrode inside the roof; no mechanical button |
| **Further touch zones** *(optional)* | e.g. cab door → engine, other side → siren | One zone per sound is easiest for a toddler to learn |
| **Motion wake** | Picking up / pushing → beacon on, engine sound | Low-power accelerometer; also the most reliable wake source |
| **Additional sounds** | Different zones, or repeated taps on one zone cycle through sounds | No buttons needed |
| **Auto sleep** | Off after 1–2 min of inactivity | |
| **Hidden parent switch** *(optional)* | Transport / silent mode | Recessed under the chassis |

---

## 7. Crane cab beacon (optional)

The crane cab sits on the rotating superstructure. Options to light its beacon:

| Option | Description | Invasiveness | Notes |
|---|---|---|---|
| **A. Self-contained beacon module** | Small separate module in the crane cab with its own cell and LED; synchronised by radio or running independently | **Lowest** – nothing crosses the pivot | Second battery to charge/swap |
| B. Slip ring | Capsule slip ring through the pivot | Requires drilling the pivot | Single battery, unlimited rotation |
| C. Cable loop | Flexible cable | Low | Only viable if the turret has a mechanical stop; risk of tearing with a toddler |
| D. Inductive power through the pivot | Coil pair + radio link | Moderate | Contactless but complex |

**Recommendation given C1:** start with the truck cab beacon only; if the crane cab beacon is added, option A is the least invasive.

---

## 8. Power concept

### 8.1 Battery options

| Option | Nominal | Pros | Cons | Verdict |
|---|---|---|---|---|
| **LiFePO4 single cell** (14500 / 18650) | 3.2 V | Very stable chemistry, low fire risk; rechargeable in the toy via USB-C | Needs a LiFePO4-specific charger (3.6 V CV) and LiFePO4 protection thresholds; standard Li-ion chargers (4.2 V) must not be used; requires a charging port | **Preferred if in-toy charging is wanted** |
| **NiMH 3× AA or 3× AAA** (low self-discharge) | 3.6 V | Lithium-free, swappable, charged externally, no charging electronics in the toy | Battery compartment needed; cells must be swapped | **Preferred if minimal electronics is wanted** |
| Sodium-ion 18650 | 3.0 V | Lithium-free, lower fire risk | Niche availability, variable quality, wide voltage range, few suitable chargers | Rejected for now |
| Standard Li-ion / LiPo | 3.7 V | High energy density | Higher fire risk | Excluded (C3) |

Note for C1: NiMH avoids a charging port in the toy; LiFePO4 avoids opening a battery compartment. A charging port can be placed recessed under the chassis.

### 8.2 Power rails
- **Always-on**: controller in deep sleep + wake source; target a few tens of µA.
- **Switched**: LEDs and audio amplifier, fully disconnected in sleep (load switch).
- Known leakage sources: addressable LEDs (~0.5–1 mA each when dark), audio amp idle current, ready-made MP3 modules (several mA idle), voltage dividers.

### 8.3 Runtime estimate (rough)

| Item | Assumption | Approx. power |
|---|---|---|
| Controller active | ~20 mA @ 3.3 V | ~0.07 W |
| Beacon LEDs (1 beacon, 4–6 LEDs, rotating) | avg ~10–20 mA | ~0.05–0.1 W |
| Truck cab interior light (nice to have) | 1 LED, dimmed, ~5 mA | ~0.02 W |
| Audio, intermittent | average | ~0.05–0.1 W |
| Conversion losses | ~10–15 % | ~0.03 W |
| **Total while playing** | | **~0.2–0.3 W** |

| Battery | Energy | Active play time |
|---|---|---|
| LiFePO4 18650 (~1.5 Ah) | ~4.8 Wh | ~15–25 h |
| LiFePO4 14500 (~0.6 Ah) | ~1.9 Wh | ~6–10 h |
| 3× NiMH AA (~2 Ah) | ~7.2 Wh | ~25–35 h |
| 3× NiMH AAA (~0.8 Ah) | ~2.9 Wh | ~10–14 h |

**Standby target:** ~20–30 µA → on these cells, self-discharge dominates; effectively months to years.

---

## 9. Mechanical integration (minimally invasive)

- Inspect and measure available cavities: truck cab interior, chassis between the axles, behind the engine block, under the dome mounts.
- 3D-printed carriers that clamp or screw into **existing** screw bosses; no new holes in visible parts.
- Wires routed through existing gaps (e.g. dome mount opening, cab-to-chassis interface).
- Speaker behind an existing perforated part.
- Battery compartment / charging port on the **underside**, not visible in normal play.
- All modifications documented so the toy can be restored to original state.

---

## 10. Safety checklist

- [ ] Battery compartment opens only with a tool (screw)
- [ ] No button cells anywhere
- [ ] Chemistry-specific charger and protection, if rechargeable in the toy
- [ ] Fuse or PTC on the battery output
- [ ] Domes, electrodes and covers secured; nothing detachable
- [ ] No exposed wires; all wiring inside the shell, strain-relieved
- [ ] Volume hard-capped
- [ ] LED brightness capped; no harsh strobe
- [ ] PCB conformal coating (saliva, spills)
- [ ] Drop test before handing it over

---

## 11. Example component candidates (non-binding)

| Function | Example candidates | Selection criteria |
|---|---|---|
| Controller | ESP32-class MCU module (e.g. ESP32-S3 or ESP32-C3) | Deep sleep current, flash for sounds, BLE for configuration |
| Ready-made sound module (option B/C) | MP3 player module with micro-SD and trigger inputs | Idle current, trigger inputs, volume control |
| Audio amp (option A) | I2S class-D mono amp (e.g. MAX98357A) | Shutdown pin, output power |
| Speaker | 20–40 mm, 4–8 Ω | Fits cavity, loudness |
| Beacon LEDs | Small addressable LEDs (e.g. SK6812/WS2812 in 2020 package) or plain orange/amber LEDs | Size, effect (rotation vs. flash), current |
| Cab interior light (nice to have) | One warm-white addressable LED (same type as beacon, chained) or a plain warm-white LED on a PWM pin | Size, diffuse light, low current |
| Motion sensor (optional) | Low-power accelerometer with wake-up interrupt (e.g. LIS2DW12, LIS3DH) | µA standby |
| Touch sensing | MCU with built-in touch (e.g. ESP32-S3) or a dedicated low-power capacitive touch controller IC | Number of channels, sleep current, wake capability, auto-calibration |
| Touch electrodes | Copper tape / copper foil or small flex PCB, glued to the **inside** of the shell (or held by a 3D-printed insert) | Size, adhesion, reversibility |
| LiFePO4 charger (if used) | CN3058E, MCP73123 or similar | 3.6 V CV, USB-C input, NTC support |
| Cell protection (if used) | 1S protection IC with LiFePO4 thresholds + dual MOSFET | Not Li-ion parts such as DW01 |
| Regulator | Low-Iq buck-boost (e.g. TPS63802 class) | Quiescent current, input range |
| Load switch | e.g. TPS22918 class | True disconnect |

---

## 12. Open questions

1. Battery: NiMH swappable or LiFePO4 rechargeable via USB-C?
2. Is the crane cab beacon part of v1? Is the truck cab interior light part of v1?
3. Touch: which zones, and does touch work reliably through the actual shell (test with copper tape and a dev board)?
3a. Is the accelerometer heuristic good enough for the reverse beeper, or is a wheel sensor needed? If so: is it mechanically feasible at the axle without permanent modification?
4. Which sounds, and how does the child select them (one zone per sound vs. tap-to-cycle)?
5. Controller option A, B or C?
6. Is any drilling acceptable at all (e.g. a hidden hole underneath), or strictly reversible?

## 13. Suggested next steps

1. Measure available cavities and the dome mounts; photos with a ruler. Check the space around one axle / wheel hub for a possible wheel sensor.
2. Decide the open questions.
3. Touch feasibility test: copper tape inside the cab roof + ESP32-S3 dev board; check sensitivity, false triggers while holding the toy, and sleep current with touch wake.
4. Breadboard prototype: controller + amp + speaker + beacon LEDs; measure sleep and active current.
5. Design the beacon LED insert, touch electrodes and main module carrier (3D print), then the PCB.
6. Safety checklist and drop test before giving it to the child.
