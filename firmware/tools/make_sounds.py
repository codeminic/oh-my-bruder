#!/usr/bin/env python3
"""Convert WAV sources to 22.05 kHz mono s16le PCM for embedding.

Usage: make_sounds.py SRC_DIR OUT_DIR
Loops (engine_idle*, engine_drive*) and engine_start* are not trimmed
(engine_start must stay exactly as long as the controller's hand-off, ruling R3).
"""
import sys
from pathlib import Path

import numpy as np
import soundfile as sf

TARGET_SR = 22050
REQUIRED = ["horn", "engine_start", "engine_idle", "engine_drive", "siren", "beeper", "sleepy"]
NO_TRIM_PREFIXES = ("engine_idle", "engine_drive", "engine_start")
TRIM_DBFS = -50.0
PEAK_DBFS = -1.0


def resample(x, sr_in, sr_out):
    """FFT resampling (circular, so whole-cycle loops stay seamless)."""
    if sr_in == sr_out:
        return x
    n_out = int(round(len(x) * sr_out / sr_in))
    spec = np.fft.rfft(x)
    out = np.zeros(n_out // 2 + 1, dtype=complex)
    k = min(len(spec), len(out))
    out[:k] = spec[:k]
    if n_out % 2 == 0 and k == len(out) and len(x) > n_out:
        out[-1] = out[-1].real  # Nyquist bin of the shorter signal
    return np.fft.irfft(out, n_out) * (n_out / len(x))


def trim(x):
    thr = 10 ** (TRIM_DBFS / 20)
    idx = np.nonzero(np.abs(x) >= thr)[0]
    if len(idx) == 0:
        return x
    return x[idx[0]: idx[-1] + 1]


def normalise(x):
    peak = np.max(np.abs(x))
    if peak == 0:
        return x
    return x * (10 ** (PEAK_DBFS / 20) / peak)


def convert(path):
    x, sr = sf.read(str(path), dtype="float64", always_2d=True)
    x = x.mean(axis=1)
    # Trim before resampling: FFT resampling rings (Gibbs) around hard edges,
    # which would put pre-echo above the silence threshold.
    if not path.stem.startswith(NO_TRIM_PREFIXES):
        x = trim(x)
    x = resample(x, sr, TARGET_SR)
    x = normalise(x)
    if not path.stem.startswith(NO_TRIM_PREFIXES):
        x = trim(x)  # again on the final output, so the -50 dBFS edge holds after resampling
    pcm = np.round(x * 32767).astype("<i2")
    # sounds_data.S aligns every blob to 4 bytes; an even sample count keeps sizes
    # a multiple of 4 (cheap belt and braces for int16 reads). Repeat the last
    # sample rather than adding silence so the trimmed edge stays above -50 dBFS.
    if len(pcm) % 2:
        if path.stem.startswith(NO_TRIM_PREFIXES):
            raise SystemExit(f"{path.stem}: untrimmed clip has odd sample count {len(pcm)}")
        pcm = np.append(pcm, pcm[-1])
    return pcm


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) != 2:
        raise SystemExit("usage: make_sounds.py SRC_DIR OUT_DIR")
    src, out = Path(argv[0]), Path(argv[1])
    missing = [n for n in REQUIRED if not (src / f"{n}.wav").exists()]
    if missing:
        raise SystemExit("missing required sound(s): " + ", ".join(missing))
    out.mkdir(parents=True, exist_ok=True)
    for wav in sorted(src.glob("*.wav")):
        pcm = convert(wav)
        (out / f"{wav.stem}.pcm").write_bytes(pcm.tobytes())
        print(f"{wav.stem}: {len(pcm)} samples ({len(pcm) / TARGET_SR:.3f} s)")


if __name__ == "__main__":
    main()
