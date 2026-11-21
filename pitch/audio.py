"""Synthesized soundtrack: music bed + toy sound effects, timed to the scene list."""
import wave
import numpy as np

SR = 44100
rng = np.random.default_rng(7)


def t_arr(d):
    return np.arange(int(d * SR)) / SR


def lowpass(x, fc, order=4):
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    X *= 1 / np.sqrt(1 + (f / fc) ** order)
    return np.fft.irfft(X, len(x))


def highpass(x, fc, order=4):
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    X *= 1 - 1 / np.sqrt(1 + (f / fc) ** order)
    return np.fft.irfft(X, len(x))


def env(n, a=0.01, r=0.05):
    e = np.ones(n)
    na, nr = max(1, int(a * SR)), max(1, int(r * SR))
    e[:na] = np.linspace(0, 1, na)
    e[-nr:] *= np.linspace(1, 0, nr)
    return e


def norm(x, peak=1.0):
    m = np.max(np.abs(x)) or 1
    return x / m * peak


def place(buf, sig, t0, gain=1.0):
    i = int(t0 * SR)
    if i >= len(buf):
        return
    n = min(len(sig), len(buf) - i)
    buf[i:i + n] += sig[:n] * gain


def saw_phase(ph):
    return 2 * (ph % 1) - 1


def midi(m):
    return 440 * 2 ** ((m - 69) / 12)


# ---------------------------------------------------------------- sound effects
def horn(d=0.4):
    t = t_arr(d)
    droop = 1 - 0.03 * np.exp(-t / 0.03)
    s = np.zeros_like(t)
    for f, w in ((311, 1), (370, 0.8), (155.5, 0.5)):
        s += w * saw_phase(np.cumsum(np.full_like(t, f) * droop) / SR)
    s = lowpass(s, 2200)
    return norm(np.tanh(1.6 * s) * env(len(t), 0.015, 0.06))


def double_honk():
    a, b = horn(0.28), horn(0.6)
    out = np.zeros(int(1.0 * SR))
    place(out, a, 0)
    place(out, b, 0.38)
    return out


def siren(d=3.3):
    t = t_arr(d)
    f = np.where((t // 0.55) % 2 == 0, 440.0, 587.0)
    ph = np.cumsum(f) / SR
    s = np.tanh(3 * np.sin(2 * np.pi * ph)) + 0.3 * np.sin(4 * np.pi * ph)
    s = lowpass(s, 2600)
    return norm(s * env(len(t), 0.05, 0.4))


def engine(d, f_of_t, crank=0.0):
    t = t_arr(d)
    f = f_of_t(t)
    ph = np.cumsum(f) / SR
    s = np.zeros_like(t)
    for k, w in enumerate((1, .7, .5, .35, .25, .18, .12), 1):
        s += w * np.sin(2 * np.pi * k * ph + 0.7 * k)
    chug = (0.55 + 0.45 * np.sin(2 * np.pi * ph)) ** 2
    noise = lowpass(rng.standard_normal(len(t)), 450) * chug
    s = norm(s) * 0.7 + norm(noise) * 0.6
    s = lowpass(np.tanh(1.8 * s), 1100)
    if crank > 0:
        nc = int(crank * SR)
        tc = t[:nc]
        cr = lowpass(rng.standard_normal(nc), 700) * (0.5 + 0.5 * np.sin(2 * np.pi * 7 * tc)) ** 2
        cr = norm(cr) * 0.8 + 0.25 * np.sin(2 * np.pi * 115 * tc)
        s[:nc] *= np.linspace(0, 1, nc) ** 3
        s[:nc] += cr * np.linspace(1, 0.2, nc)
    return norm(s * env(len(t), 0.02, 0.5))


def beeper(d=3.6):
    t = t_arr(d)
    gate = ((t % 0.7) < 0.35).astype(float)
    gate = lowpass(gate, 200)
    s = np.sin(2 * np.pi * 1150 * t) * gate
    return norm(s * env(len(t), 0.01, 0.05))


def click():
    n = int(0.05 * SR)
    t = np.arange(n) / SR
    s = highpass(rng.standard_normal(n), 2000) * np.exp(-t / 0.004)
    s += 0.6 * np.sin(2 * np.pi * 1800 * t) * np.exp(-t / 0.015)
    return norm(s)


def blip(f0=880, f1=1320, d=0.09):
    t = t_arr(d)
    f = np.linspace(f0, f1, len(t))
    s = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.04)
    return norm(s * env(len(t), 0.003, 0.02))


def whoosh(d=1.0):
    n = int(d * SR)
    x = np.linspace(-1, 1, n)
    s = lowpass(rng.standard_normal(n), 1800) * np.exp(-(x * 2.2) ** 2)
    return norm(highpass(s, 150))


def scan(d=1.4):
    t = t_arr(d)
    f = 300 + 900 * t / d
    s = np.sin(2 * np.pi * np.cumsum(f) / SR) * 0.3 + lowpass(rng.standard_normal(len(t)), 3000) * 0.4
    return norm(s * np.sin(np.pi * t / d) ** 2)


# ---------------------------------------------------------------- music bed
CHORDS = [  # bass, pad, arp
    (48, (60, 64, 67), (72, 76, 79, 84)),
    (43, (59, 62, 67), (71, 74, 79, 83)),
    (45, (60, 64, 69), (72, 76, 81, 84)),
    (41, (60, 65, 69), (72, 77, 81, 84)),
]


def music(total, arp_from, arp_to, kick_from, kick_to):
    beat = 60 / 96
    seg = beat * 8  # two bars per chord
    out_pad = np.zeros(int(total * SR) + SR)
    out_rest = np.zeros_like(out_pad)
    n_seg = int(np.ceil(total / seg))
    for i in range(n_seg):
        bass, pad, arp = CHORDS[i % 4]
        if i == n_seg - 1:
            bass, pad, arp = CHORDS[0]
        t0 = i * seg
        d = seg + 0.4
        t = t_arr(d)
        e = env(len(t), 0.4, 0.5)
        for m in pad:
            f = midi(m)
            s = saw_phase(f * 0.9985 * t) + saw_phase(f * 1.0015 * t)
            place(out_pad, s * e * 0.12, t0)
        # bass on beats 1 and 3 of each bar
        for b in range(0, 8, 2):
            tb = t0 + b * beat
            tt = t_arr(beat * 1.8)
            s = np.sin(2 * np.pi * midi(bass) * tt) * np.exp(-tt / 0.6) * env(len(tt), 0.01, 0.1)
            place(out_rest, s * 0.35, tb)
        # arpeggio in eighth notes
        for k in range(16):
            tk = t0 + k * beat / 2
            if not (arp_from <= tk < arp_to):
                continue
            m = arp[[0, 1, 2, 3, 2, 1, 2, 3][k % 8]]
            tt = t_arr(0.5)
            f = midi(m)
            s = (np.sin(2 * np.pi * f * tt) + 0.3 * saw_phase(f * tt)) * np.exp(-tt / 0.18)
            place(out_rest, s * env(len(tt), 0.004, 0.05) * 0.16, tk)
        for b in range(8):
            tb = t0 + b * beat
            if kick_from <= tb < kick_to:
                tt = t_arr(0.25)
                f = 45 + 70 * np.exp(-tt / 0.03)
                s = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-tt / 0.09)
                place(out_rest, s * 0.45, tb)
    pad = lowpass(out_pad, 1400)
    mix = pad + out_rest
    mix = mix[:int(total * SR)]
    fade = np.ones_like(mix)
    fi, fo = int(2.0 * SR), int(4.0 * SR)
    fade[:fi] = np.linspace(0, 1, fi)
    fade[-fo:] = np.linspace(1, 0, fo)
    return norm(mix * fade, 0.26)


def build(total, events, music_cfg, path):
    buf = np.zeros(int(total * SR))
    buf += music(total, *music_cfg)
    for t0, sig, gain in events:
        place(buf, sig, t0, gain)
    buf = np.tanh(buf * 1.1)
    buf = norm(buf, 0.89)
    stereo = np.stack([buf, buf], 1)
    pcm = (stereo * 32767).astype(np.int16)
    with wave.open(path, 'wb') as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())
