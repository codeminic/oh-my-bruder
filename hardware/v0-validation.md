# v0 validation log

Bench and flash steps from the v0 firmware plan. Implementation subagents
cannot reach hardware (ruling R5), so each step is recorded here as
**PENDING-BENCH** for the owner. Fill in the result field, then change the
status to PASS or FAIL.

Wiring: `hardware/v0-wiring.md`.

## Setup (once per firmware build)

```sh
. ~/esp/esp-idf/export.sh
cd firmware
idf.py -p <port> flash monitor
```

The console prompt is `truck>`. `help` lists the commands.

From Task 11 on, the firmware runs the toy: after boot it wakes (3V3_SW and
amp on, beacon rotating, interior light on), and after 90 s with no tap and no
wheel motion it fades out and goes to deep sleep, which also drops the USB
console.

**Run `stay on` first** for every console check (all of Task 9 and 10, and
the Task 11 entries that say so). It keeps the toy awake with no idle fade or
sleep until `stay off` or a reset (RAM only; a battery cut still sleeps).
`stay` alone prints the state. If the board did fall asleep, nudge it awake
and reopen `idf.py monitor`; to reflash a sleeping board, hold BOOT and press
RESET. The console `hall` command takes the wheel edges away from the main
loop while it runs, so the toy sees no wheel motion then.

---

## Task 9: power, battery ADC, LEDs, audio out

### V9-1 Battery reading — PENDING-BENCH
- Setup: bench supply on VBAT at **3.60 V**.
- Command: `vbat`
- Expected: `vbat=3600mV` ±60 mV (3540–3660).
- Result:

### V9-1b Battery sense off — PENDING-BENCH
Added by the Task 9 implementer, not in the plan. Checks the high-side switch
(ruling R11).
- Setup: bench supply at 4.20 V. Do not run `vbat`, so VBAT_SENSE_EN stays low.
- Measure: the voltage on GPIO6, and the current into the divider (meter in
  series with the P-FET source, or the drop across the top 100 kΩ).
- Expected: GPIO6 at about 0 V, and the divider drawing about 0 µA (leakage only).
- Then: run `vbat` and check it still reads 4200 mV ±60 mV.
- Result:

### V9-2 Beacon rotate — PENDING-BENCH
- Setup: SK6812 ring on 3V3_SW.
- Command: `led rotate`
- Expected: one lit pixel with a soft tail sweeps the ring at about 1.2
  revolutions per second (12 revolutions in 10 s).
- Result:

### V9-3 Beacon fast flash — PENDING-BENCH
- Command: `led flash`
- Expected: blinks about 3 times per second, never faster.
- Result:

### V9-4 Interior light — PENDING-BENCH
- Command: `interior on`, then after 2 s `interior off`
- Expected: the interior pixel fades in to warm white over about 0.5 s, and
  fades out the same way.
- Result:

### V9-5 SK6812 at 3.3 V (spec risk 5) — PENDING-BENCH
- Setup: 3V3_SW at 3.3 V (check with a meter on the ring's VDD).
- Commands: `stay on` (otherwise the idle fade overrides the mode after 90 s),
  then `led rotate`, `led flash`, `led dim`, `interior on`, a few minutes each.
- Expected: amber beacon and warm-white interior with the right hue, no
  flicker, wrong colours or dropped pixels.
- Result (colour):
- Result (stability):
- Decision (keep 3V3_SW, or LED rail from switched VBAT + level shifter):

### V9-6 Other beacon modes — PENDING-BENCH
- Commands: `led pulse`, `led dim`, `led fade`, `led off`
- Expected: pulse lasts about 1 s then returns to rotate; dim is a low steady
  beacon; fade goes to dark over about 2 s; off is dark.
- Result:

### V9-7 One-shots — PENDING-BENCH
- Commands: `play horn`, `play engine_start`, `play siren`, `play beeper`, `play sleepy`
- Expected: each plays once and stops, with no clicks at start or end.
- Result:

### V9-8 Engine loop and rate — PENDING-BENCH
- Commands: `loop idle`, then `loop drive`, then `loop drive 1.4`, then `loop stop`
- Expected: idle and drive loop without an audible gap; `loop drive 1.4` is
  clearly higher pitched; `loop stop` silences it.
- Result:

### V9-9 Ducking — PENDING-BENCH
- Commands: `loop drive 1.4`, then `play horn` while it runs
- Expected: the loop drops audibly (to 40 %) while the horn plays, then
  returns to its level.
- Result:

### V9-10 Rail off and on — PENDING-BENCH
Added by the Task 9 implementer, not in the plan.
- Commands: `led rotate`, `loop idle`, then `rail off`
- Expected: LEDs dark and silent. With a meter: 3V3_SW at 0 V, and GPIO21,
  39, 40, 41, 42 at 0 V.
- Then: `rail on`
- Expected: the beacon rotates and the loop plays again without a reboot.
- Result:

---

## Task 10: touch, accelerometer and hall inputs

Boot log check for all of these: `hw.touch: touch on TOUCH1/2/4`, `hw.accel:
LIS2DW12: ...` with no `WHO_AM_I` error, and `hw.hall: hall on GPIO15/16`.

### V10-1 Touch baseline and calibration — PENDING-BENCH
- Setup: copper foil electrodes fitted inside the cab roof (T1) and the back
  wall (T2 left, T3 right), truck body closed.
- Command: `touch raw` (any key stops it; lines read `touch (smoothed) ...`,
  the driver's IIR-smoothed data, not its raw channel value). Leave untouched for 10 s, then hold
  a finger on the outside of each zone in turn for about 2 s.
- Expected: untouched values stable within ±0.5 % for each zone. A finger on
  the outside raises that zone by at least 2× the ratio set (with the default
  0.015, at least +3 % over the baseline).
- Record: untouched baseline per zone, touched value per zone, the ratio
  chosen per zone.
- Then save the chosen ratios: `touch thr roof <r>`, `touch thr left <r>`,
  `touch thr right <r>`; check with `touch thr`, which must list each as
  `(nvs)`.
- Result:
  - baseline roof / left / right:
  - touched roof / left / right:
  - ratios chosen roof / left / right:

### V10-2 Threshold persists across reboot — PENDING-BENCH
Added by the Task 10 implementer, not in the plan.
- Commands: after V10-1, press reset, then `touch thr`.
- Expected: the ratios saved in V10-1, each marked `(nvs)`. A zone never set
  shows `0.0150 (default)`. `touch thr roof 0` and `touch thr roof x` print the
  usage line and change nothing; `touch thr roof 0.9` saves 0.5000.
- Result:

### V10-3 Crosstalk T2 → T3 — PENDING-BENCH
- Command: `touch raw`; touch T2 (back left) only, for about 2 s, several times.
- Expected: T3 (`right`) rises by less than 50 % of its threshold
  (baseline × ratio). If not, record the rise and plan the merged back-wall
  zone from spec §4.3 as a follow-up.
- Result:
  - T3 rise while touching T2:
  - T3 threshold (baseline × ratio):

### V10-4 Accelerometer at rest — PENDING-BENCH
- Setup: LIS2DW12 breakout flat, chip side up.
- Command: `accel`
- Expected: about `x=0.000 y=0.000 z=1.000 g` (each axis within ±0.1 g).
  Record which way the breakout's +x points on the chassis (logic expects
  +x = forward).
- Result:

### V10-5 Accelerometer wake-up interrupt — PENDING-BENCH
- Commands: `accel clear` with the truck still, then nudge the truck, then
  `accel`.
- Expected: after `accel clear`, `int=0`. After the nudge, `int=1`, and it
  stays 1 (latched) until the next `accel clear`. A meter on GPIO5 reads about
  3.3 V while latched and 0 V after the clear.
- Result:

### V10-6 Hall forward — PENDING-BENCH
- Setup: magnet and both DRV5013s fitted at the wheel, rail on.
- Command: `stay on`, then `hall` (any key stops it); push the truck forward
  20 times. (`hall` takes the edges from the main loop, so without `stay on`
  the toy would see no motion and sleep after 90 s.)
- Expected: each push reports `dir=Forward`, `reversing=0`, `overflows=0`,
  and `steps_per_s` is higher for faster pushes. If it reports Backward,
  record it: `Settings::hall_invert` must be true (a rebuild for now; NVS in
  Task 11), then repeat.
- Result:

### V10-7 Hall backward and reversing — PENDING-BENCH
- Command: `stay on`, then `hall`; push the truck backward 20 times, each
  push longer than 0.5 s.
- Expected: `dir=Backward`, and `reversing=1` from about 0.3 s into each push
  until about 0.5 s after it ends. `overflows=0`.
- Result:

### V10-8 Hall magnet and bracket fit (spec risk 3) — PENDING-BENCH
- Check: magnet and sensor gap, bracket stiffness, any missed or doubled steps
  in V10-6/V10-7 (direction flicker, Stopped mid-push).
- Result:
  - magnet type and gap:
  - bracket notes:

### V10-9 Hall after rail off and on — PENDING-BENCH
Added by the Task 10 implementer, not in the plan.
- Commands: `rail off`, `rail on`, then `hall` and push forward a few times.
- Expected: Forward reported as in V10-6, no reboot needed. Right after
  `rail on`, with the truck still, `hall` shows `dir=Stopped` (no spurious
  step from the rising rail). A second `rail on` while on changes nothing.
- Result:

---

## Task 11: main loop, sleep and wake

Boot log check for all of these: `settings: thr .../.../..., touch wake off|on,
hall fitted`, then `truck: wake reason N, vbat NNNN mV` (0 = cold boot,
1 = motion, 2 = touch).

Most V11 entries test the idle timeout and sleep itself, so they need
`stay off` (the default after a reset). Entries that need the toy kept awake
say `stay on`.

### V11-1 Play-through (plan Task 11 step 1) — PENDING-BENCH
- Setup: full harness, hall sensors fitted, bench supply at 3.60 V, `stay off`,
  truck asleep (let it time out once first).
- Action, in order: nudge the truck; tap the roof; tap back-left; wait 2 s;
  tap back-right; push forward slowly then faster; roll it backwards for
  more than 1 s; leave it untouched for 90 s; then nudge it again.
- Expected:
  - nudge: wakes (`wake reason 1`), beacon rotates, interior light fades in
  - roof tap: horn, beacon pulses for about 1 s
  - back-left tap: engine start, then idle loop
  - back-right tap: siren with fast flash (≤ 3 Hz), back to rotate after about 3 s
  - pushing: engine pitch rises with speed; rolling backwards: the beeper
    starts after about 0.3 s and stops about 0.5 s after the roll ends
  - engine stops about 4 s after the wheels stop
  - 90 s untouched: 2 s fade-out, then sleep (the console drops)
  - second nudge: wakes again exactly as the first time
- Result:

### V11-2 Sleep current, touch wake off (plan step 2, spec risk 2) — PENDING-BENCH
- Setup: devkit power LED and USB-UART path removed, or powered through 3V3
  with USB unplugged; breakout LEDs and regulators removed. µA meter
  (µCurrent, PPK2 or similar) in series with the supply.
- Command (before unplugging USB): `twake off`, then reset the board and let
  it time out into sleep.
- Expected: ≤ 50 µA total once asleep (wait 10 s after the fade for it to settle).
- Result (µA):

### V11-3 Sleep current, touch wake on (plan step 2, spec risk 2) — PENDING-BENCH
- Same setup as V11-2. Command: `twake on`, then reset and let it time out.
- Expected: ≤ 50 µA total. If it passes, set `touch_wake_enabled` default to
  `true` in `logic/settings.hpp`; otherwise leave it `false` (NVS `twake`
  overrides the default either way).
- Note: ext0 (ACCEL_INT) keeps the RTC peripheral domain powered. If this or
  V11-2 is over budget, record it: an ext1 wake on GPIO5 would let that
  domain power down (firmware change).
- Result (µA):
- Decision (touch_wake_enabled default):

### V11-4 Touch wake — PENDING-BENCH
Added by the Task 11 implementer, not in the plan.
- Setup: USB connected. Command: `twake on`, reset, let it time out into sleep.
- Action: tap the roof pad (T1) once. Then, separately, tap back-left and
  back-right while it sleeps.
- Expected: the roof tap wakes it (`wake reason 2`) with beacon and interior,
  no sound (ruling R8); with nothing else happening it fades out and sleeps
  again after about 10 s. Back-left and back-right never wake it. Before it
  slept, the log shows `hw.touch: TOUCH1 wake: benchmark B, threshold T`, with
  T about B × thr0.
- Then: `twake off`, reset, let it sleep: a roof tap no longer wakes it.
- Result:

### V11-5 Low battery at 3.25 V (plan step 3) — PENDING-BENCH
- Setup: bench supply on VBAT at 3.25 V, truck asleep.
- Action: nudge it.
- Expected: `vbat` about 3250 mV in the boot log, the sleepy tone and a dim
  beacon, no interior light, taps ignored, then sleep after about 5 s.
- Result:

### V11-6 Cut at 2.95 V (plan step 3) — PENDING-BENCH
- Setup: bench supply at 2.95 V, truck asleep.
- Action: nudge it.
- Expected: no rails (3V3_SW stays at 0 V, no LED, no sound), straight back
  to sleep (it may print the boot log first).
- Result:

### V11-7 Battery drop while awake — PENDING-BENCH
Added by the Task 11 implementer, not in the plan.
- Setup: truck awake at 3.60 V; `stay on`.
- Action: lower the supply to 2.95 V and wait 4 minutes without touching it.
- Expected: it goes to sleep after the third 60 s reading below 3000 mV
  (between about 2 and 3 minutes after the drop), even with `stay on`. Running `vbat` on the
  console in the meantime always prints a value and never hangs.
- Result:

### V11-8 No pop at sleep or wake — PENDING-BENCH
Added by the Task 11 implementer (carry-over 1 and 2).
- Setup: speaker fitted, `loop idle` playing or the engine idling.
- Action: let it fade and sleep; nudge it awake.
- Expected: no pop or click when it goes to sleep or when it wakes.
- Result:

### V11-9 Pins in deep sleep — PENDING-BENCH
Added by the Task 11 implementer (carry-over 3 and 5).
- Setup: truck asleep. Meter on each pin to GND.
- Expected: 3V3_SW 0 V; GPIO17 (RAIL_EN), 18 (VBAT_SENSE_EN), 21, 39, 40,
  41, 42 at 0 V; GPIO8/9 (SDA/SCL) at 3.3 V (external pull-ups, not driven);
  GPIO15/16 at about 0 V (pull-ups unpowered).
- Result:

### V11-10 Stays asleep — PENDING-BENCH
Added by the Task 11 implementer (carry-over 6).
- Setup: truck put to sleep on a still bench.
- Expected: it does not wake again by itself for 10 minutes (the latched
  accelerometer interrupt was cleared before ext0 was armed). A nudge then
  wakes it.
- Result:

### V11-11 Accel fallback (no hall sensors) — PENDING-BENCH
Added by the Task 11 implementer, not in the plan.
- Setup: rebuild with `Settings::hall_fitted = false` (not in NVS yet).
- Action: push the truck forward, then backward for more than 1 s.
- Expected: forward push starts the engine; backward roll starts the beeper.
  Direction comes from AccelDirection (the first x impulse); expect it to be
  coarser than with the hall sensors.
- Result:

### V11-12 Bench keep-awake — PENDING-BENCH
Added in Task 11 fix round 1.
- Command: `stay on`, then `led flash`; leave the truck untouched for 5 minutes.
- Expected: `stay=on (...)` printed; the beacon keeps fast-flashing, no
  fade-out, no sleep, console stays up.
- Then: `stay off` (prints `stay=off (...)`), leave it untouched.
- Expected: fade-out about 90 s after `stay off`, then sleep.
- Then: after a nudge wakes it, `stay` prints `stay=off` (RAM only).
- Result:

