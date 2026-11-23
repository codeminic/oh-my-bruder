#!/usr/bin/env python3
"""Synthesize placeholder WAVs (44.1 kHz) into firmware/sounds/src/ using pitch/audio.py."""
import sys
from pathlib import Path

import numpy as np
import soundfile as sf

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "pitch"))
import audio  # noqa: E402

SR = audio.SR
OUT = ROOT / "firmware" / "sounds" / "src"
LOOP_SECONDS = 2.0
SKIP_SECONDS = 1.0  # synth fade-in is 20 ms; fade-out is the last 0.5 s


def make_loop(freq_hz):
    """Cut a steady middle section: whole engine cycles, starting at an upward zero crossing."""
    synth_s = SKIP_SECONDS + LOOP_SECONDS + 1.0
    x = audio.engine(synth_s, lambda t: np.full_like(t, freq_hz))
    cycles = round(LOOP_SECONDS * freq_hz)
    n = int(round(cycles * SR / freq_hz))
    first = int(SKIP_SECONDS * SR)
    s = first + int(np.nonzero((x[first:-1] < 0) & (x[first + 1:] >= 0))[0][0]) + 1
    # The noise layer is not periodic, so nudge the end by a few samples to the
    # position whose value and slope best continue x[s - 1] -> x[s].
    best = None
    for e in range(s + n - 300, s + n + 300):
        if (e - s) % 4:  # multiple of 4 -> even sample count at 22.05 kHz (4-byte aligned blob)
            continue
        cost = abs(x[e] - x[s]) + abs((x[e] - x[e - 1]) - (x[s] - x[s - 1]))
        if best is None or cost < best[0]:
            best = (cost, e)
    loop = x[s:best[1]]
    return loop


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    sounds = {
        "horn": audio.double_honk(),
        "engine_start": audio.engine(1.2, lambda t: 12 + 16 * np.clip(t / 1.2, 0, 1), crank=0.5),
        "engine_idle": make_loop(28.0),
        "engine_drive": make_loop(40.0),
        "siren": audio.siren(3.0),
        "beeper": audio.beeper(0.7),
        "sleepy": audio.blip(660, 330, 0.4),
    }
    for name, x in sounds.items():
        sf.write(str(OUT / f"{name}.wav"), x, SR, subtype="PCM_16")
        print(f"{name}: {len(x)} samples ({len(x) / SR:.3f} s)")


if __name__ == "__main__":
    main()
