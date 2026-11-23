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

The console prompt is `truck>`. After boot the bench firmware turns 3V3_SW and
the amp on, and renders the beacon every 20 ms. `help` lists the commands.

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
- Commands: `led rotate`, `led flash`, `led dim`, `interior on`, a few minutes each.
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
