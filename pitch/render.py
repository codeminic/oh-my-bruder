"""Oh My Bruder pitch video renderer.

Usage:
  python render.py preview 3.0 17.5 ...   # write PNG stills to out/
  python render.py full                   # write out/oh-my-bruder-pitch.mp4
"""
import math
import os
import subprocess
import sys
from multiprocessing import Pool

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageOps

import audio as A

HERE = os.path.dirname(os.path.abspath(__file__))
PHOTOS = os.path.join(HERE, 'photos')
OUT = os.path.join(HERE, 'out')
W, H, FPS = 1920, 1080, 30
XF = 0.6  # crossfade seconds

AMBER = (255, 176, 0)
NAVY = (9, 18, 34)
FONT = '/System/Library/Fonts/Avenir Next.ttc'
FACES = {'bold': 0, 'demi': 2, 'medium': 5, 'regular': 7, 'heavy': 8}
_fonts = {}


def F(face, size):
    k = (face, size)
    if k not in _fonts:
        _fonts[k] = ImageFont.truetype(FONT, size, index=FACES[face])
    return _fonts[k]


_photos = {}


def photo(i):
    if i not in _photos:
        _photos[i] = Image.open(os.path.join(PHOTOS, f'{i}.jpg')).convert('RGB')
    return _photos[i]


# ---------------------------------------------------------------- helpers
def clamp(x, a=0.0, b=1.0):
    return max(a, min(b, x))


def smooth(x):
    x = clamp(x)
    return x * x * (3 - 2 * x)


def fade(lt, t0, d=0.5):
    return smooth((lt - t0) / d)


def window(lt, t0, t1, d=0.45):
    return fade(lt, t0, d) * (1 - fade(lt, t1, d))


def keys(lt, ks):
    """Piecewise smoothstep through keyframes [(t, v0, v1, ...)]."""
    if lt <= ks[0][0]:
        return ks[0][1:]
    for a, b in zip(ks, ks[1:]):
        if lt <= b[0]:
            u = smooth((lt - a[0]) / (b[0] - a[0]))
            return tuple(x + (y - x) * u for x, y in zip(a[1:], b[1:]))
    return ks[-1][1:]


class Cam:
    def __init__(self, cx, cy, s):
        self.cx, self.cy, self.s = cx, cy, s

    def render(self, img, fill=(0, 0, 0)):
        a = 1 / self.s
        return img.transform((W, H), Image.AFFINE,
                             (a, 0, self.cx - W / 2 * a, 0, a, self.cy - H / 2 * a),
                             resample=Image.BILINEAR, fillcolor=fill)

    def pt(self, x, y):
        return (x - self.cx) * self.s + W / 2, (y - self.cy) * self.s + H / 2


_vig = None


def vignette():
    global _vig
    if _vig is None:
        y = np.linspace(-1, 1, H)[:, None]
        x = np.linspace(-1, 1, W)[None, :]
        d = np.sqrt((x * 0.85) ** 2 + (y * 1.0) ** 2)
        _vig = (1 - 0.45 * np.clip(d - 0.45, 0, 1) ** 1.6)[..., None].astype(np.float32)
    return _vig


_spr = {}


def sprite(rx, ry, power):
    q = lambda r: max(2, int(round(1.05 ** round(math.log(max(r, 2)) / math.log(1.05)))))
    rx, ry = q(rx), q(ry)
    k = (rx, ry, power)
    if k not in _spr:
        if len(_spr) > 600:
            _spr.clear()
        yy = np.arange(-ry, ry + 1, dtype=np.float32)[:, None] / ry
        xx = np.arange(-rx, rx + 1, dtype=np.float32)[None, :] / rx
        _spr[k] = np.clip(1 - np.sqrt(xx * xx + yy * yy), 0, 1) ** power
    return _spr[k]


def glow(L, x, y, rx, ry, color, inten, power=2.0):
    if inten <= 0.002:
        return
    a = sprite(rx, ry, power)
    h, w = a.shape
    x0, y0 = int(round(x)) - w // 2, int(round(y)) - h // 2
    X0, Y0, X1, Y1 = max(0, x0), max(0, y0), min(W, x0 + w), min(H, y0 + h)
    if X1 <= X0 or Y1 <= Y0:
        return
    sub = a[Y0 - y0:Y1 - y0, X0 - x0:X1 - x0]
    L[Y0:Y1, X0:X1] += sub[..., None] * (np.array(color, np.float32) * inten)


def screen(f, L):
    L = np.minimum(L, 255)
    return 255 - (255 - f) * (255 - L) / 255


def beacon(L, x, y, size, phase, on):
    """Rotating amber beacon: lit dome, sweeping beam, flash when facing camera, warm spill."""
    if on <= 0:
        return
    c, s = math.cos(phase), math.sin(phase)
    face = ((1 + c) / 2) ** 3
    glow(L, x, y, size * 0.62, size * 0.55, (255, 150, 40), on * (0.85 + 0.15 * face), 1.0)
    glow(L, x, y, size * 0.35, size * 0.3, (255, 235, 190), on * (0.45 + 0.55 * face), 1.4)
    glow(L, x, y, size * 3.0, size * 2.5, (255, 115, 15), on * (0.35 + 0.6 * face), 2.0)
    bx = x + s * size * 1.7
    glow(L, bx, y, size * (0.7 + 3.4 * abs(s)), size * 0.3, (255, 160, 50),
         on * (0.25 + 0.35 * face) * (0.5 + 0.5 * abs(s)), 1.7)
    glow(L, x, y + size * 0.6, size * 6.5, size * 2.6, (255, 105, 15), on * (0.18 + 0.2 * face), 2.2)


def finish(frame_np, L=None, vig=True):
    f = frame_np
    if L is not None:
        f = screen(f, L)
    if vig:
        f = f * vignette()
    return Image.fromarray(np.clip(f, 0, 255).astype(np.uint8))


_grad = None


def bottom_gradient():
    global _grad
    if _grad is None:
        a = np.zeros((H, W), np.float32)
        y = np.arange(H)
        ramp = np.clip((y - 560) / (H - 560), 0, 1) ** 1.4 * 215
        a[:] = ramp[:, None]
        g = np.zeros((H, W, 4), np.uint8)
        g[..., 3] = a.astype(np.uint8)
        _grad = Image.fromarray(g)
    return _grad


def spaced(d, xy, text, font, fill, spacing=4):
    x, y = xy
    for ch in text:
        d.text((x, y), ch, font=font, fill=fill)
        x += d.textlength(ch, font=font) + spacing


def caption(ov, a, kicker, title, sub, x=110, y_bottom=1000, size=66):
    if a <= 0.01:
        return
    d = ImageDraw.Draw(ov)
    off = (1 - a) * 24
    al = int(255 * a)
    y = y_bottom - 44 - size * 1.25 - (52 if sub else 0) + off
    if kicker:
        spaced(d, (x, y - 40), kicker, F('demi', 24), AMBER + (al,), 5)
    d.text((x, y), title, font=F('bold', size), fill=(255, 255, 255, al))
    if sub:
        d.text((x, y + size * 1.25), sub, font=F('medium', 32), fill=(225, 225, 225, int(al * 0.92)))


def compose(base, ov):
    return Image.alpha_composite(base.convert('RGBA'), ov).convert('RGB')


def tap(ov, x, y, tau, scale=1.0):
    """Finger-tap ripple, tau = seconds since tap."""
    if tau < 0 or tau > 1.3:
        return
    d = ImageDraw.Draw(ov)
    if tau < 0.45:
        a = 1 - tau / 0.45
        r = (26 + 10 * (1 - a)) * scale
        d.ellipse((x - r, y - r, x + r, y + r), fill=(255, 255, 255, int(150 * a)),
                  outline=(255, 255, 255, int(230 * a)), width=3)
    for k in range(3):
        u = (tau - k * 0.13) / 0.9
        if 0 < u < 1:
            r = (30 + 150 * u) * scale
            d.ellipse((x - r, y - r, x + r, y + r), outline=(255, 220, 150, int(220 * (1 - u))),
                      width=max(2, int(5 * (1 - u))))


def ring_waves(ov, x, y, r0, lt, color=AMBER, n=4, span=260, speed=0.9, alpha=1.0):
    d = ImageDraw.Draw(ov)
    for k in range(n):
        u = (lt * speed + k / n) % 1
        r = r0 + u * span
        a = int(200 * (1 - u) * alpha)
        d.ellipse((x - r, y - r, x + r, y + r), outline=color + (a,), width=max(2, int(6 * (1 - u))))


def rrect(d, box, r, **kw):
    d.rounded_rectangle(box, r, **kw)


# ---------------------------------------------------------------- scenes
# each scene: (start, duration, fn(lt) -> PIL RGB)

def s_title(lt):
    c = Cam(*keys(lt, [(0, 1000, 800, 1.0), (7, 1060, 790, 1.12)]))
    f = np.asarray(c.render(photo(2)), np.float32) * 0.62
    # left darkening for title
    x = np.linspace(0, 1, W)[None, :, None]
    f *= (0.45 + 0.55 * np.clip(x * 1.6, 0, 1))
    img = finish(f)
    ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(ov)
    a1, a2, a3 = fade(lt, 0.6, 0.8), fade(lt, 1.2, 0.8), fade(lt, 2.0, 0.8)
    spaced(d, (110, 330 + 20 * (1 - a1)), 'OH MY BRUDER', F('demi', 30), AMBER + (int(255 * a1),), 8)
    d.text((104, 380 + 20 * (1 - a2)), 'Bring the', font=F('heavy', 120), fill=(255, 255, 255, int(255 * a2)))
    d.text((104, 515 + 20 * (1 - a2)), 'beacons to life.', font=F('heavy', 120), fill=(255, 255, 255, int(255 * a2)))
    d.text((110, 690 + 20 * (1 - a3)), 'A light & sound retrofit for a vintage', font=F('medium', 38),
           fill=(230, 230, 230, int(240 * a3)))
    d.text((110, 740 + 20 * (1 - a3)), 'Bruder Tele-Crane TC 4500.', font=F('medium', 38),
           fill=(230, 230, 230, int(240 * a3)))
    return compose(img, ov)


def s_kid(lt):
    c = Cam(*keys(lt, [(0, 780, 560, 1.28), (7.6, 700, 540, 1.45)]))
    f = np.asarray(c.render(photo(6)), np.float32)
    dim = 1 - 0.18 * fade(lt, 3.6, 1.2)
    img = finish(f * dim)
    img = Image.alpha_composite(img.convert('RGBA'), bottom_gradient())
    ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    caption(ov, window(lt, 0.5, 3.4), None, "A gift from the '90s.", 'Now it has a new driver.')
    caption(ov, fade(lt, 3.9), None, 'But the beacons were always dark.', 'Empty orange domes. No light, no sound.')
    # subtle highlight circles on the dark domes
    a = window(lt, 4.4, 7.4)
    if a > 0:
        d = ImageDraw.Draw(ov)
        for (x, y, r) in ((480, 590, 48), (500, 537, 38)):
            sx, sy = c.pt(x, y)
            rr = r * c.s
            d.ellipse((sx - rr, sy - rr, sx + rr, sy + rr), outline=(255, 255, 255, int(170 * a)), width=3)
    return compose(img.convert('RGB'), ov)


TAP1, TAP2 = 3.6, 7.4


def s_tap(lt):
    c = Cam(*keys(lt, [(0, 750, 1080, 1.3), (3.0, 655, 860, 1.9), (11, 655, 830, 2.05)]))
    f = np.asarray(c.render(photo(3)), np.float32)
    L = np.zeros((H, W, 3), np.float32)
    on = fade(lt, TAP1 + 0.08, 0.25)
    siren_mode = lt > TAP2
    speed = 2.6 if siren_mode else 1.7
    for i, (x, y) in enumerate(((435, 762), (873, 762))):
        sx, sy = c.pt(x, y)
        ph = 2 * math.pi * speed * lt + i * math.pi
        beacon(L, sx, sy, 105 * c.s, ph, on)
    img = finish(f, L)
    img = Image.alpha_composite(img.convert('RGBA'), bottom_gradient())
    ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    tx, ty = c.pt(655, 805)
    tap(ov, tx, ty, lt - TAP1, 1.3)
    tap(ov, tx, ty, lt - TAP2, 1.3)
    caption(ov, window(lt, 0.5, TAP2 - 0.5), '01 · TOUCH', 'Tap the roof.',
            'A hidden touch electrode sits inside the shell. Beacons spin, horn honks.')
    caption(ov, fade(lt, TAP2 + 0.1), '01 · TOUCH', 'Tap again: siren.',
            'One touch zone per sound. No buttons, no modes.')
    return compose(img.convert('RGB'), ov)


def s_domes(lt):
    c = Cam(*keys(lt, [(0, 1110, 800, 1.35), (8, 1060, 790, 1.62)]))
    f = np.asarray(c.render(photo(2)), np.float32) * 0.66
    L = np.zeros((H, W, 3), np.float32)
    for i, (x, y, sz) in enumerate(((910, 728, 46), (1262, 828, 48), (1205, 922, 52))):
        sx, sy = c.pt(x, y)
        beacon(L, sx, sy, sz * c.s, 2 * math.pi * 1.7 * lt + i * 2.1, 1.0)
    img = finish(f, L)
    img = Image.alpha_composite(img.convert('RGBA'), bottom_gradient())
    ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    caption(ov, fade(lt, 0.5), '02 · LIGHT', 'Light inside the original domes.',
            'A tiny LED ring under each dome. Nothing glued, nothing drilled.')
    return compose(img.convert('RGB'), ov)


def s_speaker(lt):
    c = Cam(*keys(lt, [(0, 720, 1060, 1.3), (8, 640, 1130, 1.7)]))
    f = np.asarray(c.render(photo(4)), np.float32)
    L = np.zeros((H, W, 3), np.float32)
    sx, sy = c.pt(605, 1215)
    on = fade(lt, 1.0, 0.6)
    pulse = 0.5 + 0.5 * math.sin(lt * 2 * math.pi * 3.2)
    glow(L, sx, sy, 90 * c.s, 90 * c.s, (255, 170, 60), on * (0.18 + 0.12 * pulse), 2)
    for i, (x, y, sz) in enumerate(((70, 885, 140), (628, 495, 75))):
        bx, by = c.pt(x, y)
        beacon(L, bx, by, sz * c.s, 2 * math.pi * 1.7 * lt + i * 2.5, fade(lt, 0.8, 0.4))
    img = finish(f, L)
    img = Image.alpha_composite(img.convert('RGBA'), bottom_gradient())
    ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    if on > 0:
        ring_waves(ov, sx, sy, 62 * c.s, lt, alpha=on, span=300)
    caption(ov, fade(lt, 0.5), '03 · SOUND', 'The engine block becomes a speaker.',
            'Horn, engine, siren and reverse beeper play through the silver grille.')
    return compose(img.convert('RGB'), ov)


LIGHT_ON = 1.6


def s_cabin(lt):
    c = Cam(*keys(lt, [(0, 1000, 760, 0.98), (7.5, 960, 790, 1.14)]))
    f = np.asarray(c.render(photo(7)), np.float32)
    flick = 1.0
    u = lt - LIGHT_ON
    if 0 < u < 0.35:
        flick = 0.35 + 0.65 * (math.sin(u * 60) > -0.2)
    on = fade(lt, LIGHT_ON, 0.15) * flick
    f *= 0.78 + 0.1 * on
    # light confined to the window opening
    m = Image.new('L', (W, H), 0)
    x0, y0 = c.pt(420, 465)
    x1, y1 = c.pt(1495, 1120)
    ImageDraw.Draw(m).rounded_rectangle((x0, y0, x1, y1), int(40 * c.s), fill=255)
    m = np.asarray(m.filter(ImageFilter.GaussianBlur(14)), np.float32)[..., None] / 255
    L = np.zeros((H, W, 3), np.float32)
    lx, ly = c.pt(1020, 520)
    glow(L, lx, ly, 820 * c.s, 560 * c.s, (255, 190, 120), on * 0.75, 1.3)
    glow(L, lx, ly, 260 * c.s, 120 * c.s, (255, 235, 200), on * 0.6, 1.5)
    L *= m
    img = finish(f, L)
    img = Image.alpha_composite(img.convert('RGBA'), bottom_gradient())
    ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    caption(ov, fade(lt, 0.5), '04 · CABIN LIGHT', 'The driver switches on the light.',
            'A warm, dimmed glow in the cab, synced to the engine start.')
    return compose(img.convert('RGB'), ov)


FWD, REV = 1.0, 5.6


def accel_sig(t):
    g = lambda c, w: math.exp(-((t - c) / w) ** 2)
    v = 1.0 * g(FWD + 0.15, 0.18) - 0.45 * g(4.3, 0.2) - 1.0 * g(REV + 0.15, 0.18) + 0.35 * g(9.3, 0.2)
    moving = (FWD < t < 4.5) or (REV < t < 9.4)
    v += (0.06 if moving else 0.015) * (math.sin(t * 41) + 0.6 * math.sin(t * 67 + 1))
    return v


def motion_state(lt):
    if FWD + 0.1 < lt < 4.5:
        return 1
    if REV + 0.1 < lt < 9.4:
        return -1
    return 0


def s_motion(lt):
    off = keys(lt, [(0, 0), (FWD, 0), (4.4, 90), (REV, 90), (9.4, -20)])[0]
    shake = 2.5 * math.sin(lt * 37) * (motion_state(lt) != 0)
    c = Cam(1040 - off, 700 + shake, 1.0)
    f = np.asarray(c.render(photo(5)), np.float32)
    L = np.zeros((H, W, 3), np.float32)
    for i, (x, y, sz) in enumerate(((1525, 478, 62), (962, 362, 34))):
        sx, sy = c.pt(x, y)
        beacon(L, sx, sy, sz * c.s, 2 * math.pi * 1.7 * lt + i * 2, 1.0)
    img = finish(f, L)
    img = Image.alpha_composite(img.convert('RGBA'), bottom_gradient())
    ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(ov)
    st = motion_state(lt)
    # speed lines behind the direction of travel
    if st != 0:
        rr = np.random.default_rng(3)
        x_tail = c.pt(380, 0)[0] if st > 0 else c.pt(1700, 0)[0]
        for k in range(14):
            y = rr.uniform(330, 860)
            ln = rr.uniform(90, 260)
            ph = (lt * rr.uniform(1.6, 2.6) + rr.uniform()) % 1
            a = int(150 * math.sin(math.pi * ph))
            xs = x_tail - st * (30 + ph * 320)
            d.line((xs, y, xs - st * ln, y), fill=(255, 255, 255, a), width=3)
    # accelerometer HUD
    ha = fade(lt, 0.4)
    if ha > 0:
        bx0, by0, bw, bh = 1400, 70, 440, 250
        rrect(d, (bx0, by0, bx0 + bw, by0 + bh), 18, fill=(12, 16, 24, int(200 * ha)),
              outline=(255, 255, 255, int(40 * ha)))
        spaced(d, (bx0 + 24, by0 + 18), 'ACCELEROMETER · X', F('demi', 20), AMBER + (int(255 * ha),), 3)
        gx0, gy, gw = bx0 + 24, by0 + 120, bw - 48
        d.line((gx0, gy, gx0 + gw, gy), fill=(255, 255, 255, int(50 * ha)), width=1)
        pts = []
        for k in range(120):
            tt = lt - 3.0 + 3.0 * k / 119
            pts.append((gx0 + gw * k / 119, gy - 55 * accel_sig(tt) if tt > 0 else gy))
        d.line(pts, fill=(255, 210, 120, int(255 * ha)), width=3, joint='curve')
        label = {1: 'FORWARD  ·  engine', -1: 'REVERSE  ·  beeper', 0: 'STANDSTILL'}[st]
        col = {1: (120, 230, 140), -1: (255, 120, 90), 0: (200, 200, 200)}[st]
        ty = by0 + 196
        if st == 1:
            d.polygon([(bx0 + 24, ty + 4), (bx0 + 24, ty + 26), (bx0 + 42, ty + 15)], fill=col + (int(255 * ha),))
        elif st == -1:
            d.polygon([(bx0 + 42, ty + 4), (bx0 + 42, ty + 26), (bx0 + 24, ty + 15)], fill=col + (int(255 * ha),))
        else:
            d.ellipse((bx0 + 26, ty + 8, bx0 + 40, ty + 22), fill=col + (int(255 * ha),))
        d.text((bx0 + 56, ty - 4), label, font=F('demi', 26), fill=col + (int(255 * ha),))
    caption(ov, window(lt, 0.5, REV - 0.6), '05 · MOTION', 'Push it and the engine roars.',
            'An accelerometer feels the first push and wakes the truck.')
    caption(ov, fade(lt, REV - 0.1), '05 · MOTION', 'Pull it back: beep, beep, beep.',
            'Travel direction comes from the first impulse after standstill.')
    return compose(img.convert('RGB'), ov)


_bp = None


def blueprint():
    global _bp
    if _bp is None:
        p = photo(5)
        g = ImageOps.grayscale(p).filter(ImageFilter.GaussianBlur(1.2))
        e = np.asarray(g.filter(ImageFilter.FIND_EDGES), np.float32)
        e = np.clip(e * 4.5, 0, 255) / 255
        gg = np.asarray(g, np.float32) / 255
        base = np.array(NAVY, np.float32)
        img = base + e[..., None] * np.array([90, 190, 255], np.float32) + \
            (gg ** 2)[..., None] * np.array([20, 45, 80], np.float32)
        _bp = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))
    return _bp


_grid = None


def grid_bg():
    global _grid
    if _grid is None:
        g = Image.new('RGB', (W, H), NAVY)
        d = ImageDraw.Draw(g)
        for x in range(0, W, 60):
            d.line((x, 0, x, H), fill=(18, 34, 58), width=1)
        for y in range(0, H, 60):
            d.line((0, y, W, y), fill=(18, 34, 58), width=1)
        _grid = np.asarray(g, np.float32)
    return _grid


COMPONENTS = [
    ('LED ring under each dome', 'Addressable LEDs, brightness-capped'),
    ('Touch electrode', 'Copper foil inside the roof. No button.'),
    ('Main module', 'ESP32-S3 · accelerometer · I²S amp'),
    ('Speaker', 'Behind the perforated engine block'),
    ('Battery, underside', '3× NiMH AA or LiFePO4 · screw-locked'),
    ('Crane cab beacon (optional)', 'Self-contained, nothing crosses the pivot'),
]
COMP_T0, COMP_DT = 3.0, 1.45


def s_xray(lt):
    cx, cy, s = keys(lt, [(0, 1040, 700, 1.0), (1.5, 1040, 700, 1.0), (2.7, 1501, 654, 0.78), (13, 1480, 650, 0.8)])
    c = Cam(cx, cy, s)
    ph = np.asarray(c.render(photo(5), NAVY), np.float32)
    bp_img = c.render(blueprint(), NAVY)
    bp = np.asarray(bp_img, np.float32)
    # soft edge so blueprint melts into the grid
    m = Image.new('L', (W, H), 0)
    x0, y0 = c.pt(0, 0)
    x1, y1 = c.pt(2000, 1500)
    ImageDraw.Draw(m).rectangle((x0 + 40, y0 + 40, x1 - 40, y1 - 40), fill=255)
    m = np.asarray(m.filter(ImageFilter.GaussianBlur(40)), np.float32)[..., None] / 255
    bp = grid_bg() * (1 - m) + bp * m
    ph = grid_bg() * (1 - m) + ph * m
    wx = smooth(lt / 1.4) * (W + 200) - 100
    xs = np.arange(W)[None, :, None]
    mix = np.clip((wx - xs) / 30, 0, 1)
    f = ph * (1 - mix) + bp * mix
    L = np.zeros((H, W, 3), np.float32)
    if 0 < lt < 1.5:
        glow(L, wx, H / 2, 22, H * 0.7, (120, 200, 255), 0.9, 1.2)
    img = finish(f, L, vig=False)
    ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(ov)
    P = c.pt
    S = c.s
    ap = [fade(lt, COMP_T0 + i * COMP_DT, 0.5) for i in range(6)]
    # wires (with component 3)
    if ap[2] > 0:
        a = ap[2]
        routes = [
            [(1195, 885), (1290, 885), (1290, 560), (1525, 560), (1525, 500)],
            [(1290, 560), (1290, 518)],
            [(1195, 870), (1236, 870)],
            [(1120, 925), (1120, 948)],
        ]
        for r in routes:
            pts = [P(*q) for q in r]
            d.line(pts, fill=(120, 200, 255, int(140 * a)), width=3)
            # flowing dots
            segs = list(zip(pts, pts[1:]))
            total = sum(math.dist(p, q) for p, q in segs)
            for k in range(int(total // 40) + 1):
                u = (k * 40 + lt * 90) % max(total, 1)
                for p, q in segs:
                    l = math.dist(p, q)
                    if u <= l:
                        x = p[0] + (q[0] - p[0]) * u / max(l, 1)
                        y = p[1] + (q[1] - p[1]) * u / max(l, 1)
                        d.ellipse((x - 3, y - 3, x + 3, y + 3), fill=(255, 210, 120, int(220 * a)))
                        break
                    u -= l
    # 1 LED ring
    if ap[0] > 0:
        bx, by = P(1525, 482)
        for k in range(6):
            ang = lt * 4 + k * math.pi / 3
            x = bx + math.cos(ang) * 24 * S
            y = by + math.sin(ang) * 8 * S
            lit = 0.35 + 0.65 * (0.5 + 0.5 * math.cos(ang - math.pi / 2)) ** 4
            r = 5 * S + 2
            d.ellipse((x - r, y - r, x + r, y + r), fill=(255, int(150 + 80 * lit), 40, int(255 * ap[0] * lit)))
    # 2 electrode
    if ap[1] > 0:
        x0, y0 = P(1290, 504)
        x1, y1 = P(1615, 517)
        pul = 0.6 + 0.4 * math.sin(lt * 5)
        d.rectangle((x0, y0, x1, y1), fill=(230, 140, 70, int(230 * ap[1])))
        d.rectangle((x0 - 3, y0 - 3, x1 + 3, y1 + 3), outline=(255, 180, 110, int(120 * ap[1] * pul)), width=2)
    # 3 main module
    if ap[2] > 0:
        x0, y0 = P(1045, 848)
        x1, y1 = P(1195, 925)
        rrect(d, (x0, y0, x1, y1), 6, fill=(30, 120, 70, int(235 * ap[2])), outline=(120, 240, 160, int(255 * ap[2])), width=2)
        cx_, cy_ = (x0 + x1) / 2, (y0 + y1) / 2
        d.rectangle((cx_ - 18, cy_ - 14, cx_ + 18, cy_ + 14), fill=(20, 24, 30, int(255 * ap[2])))
    # 4 speaker
    if ap[3] > 0:
        sx, sy = P(1268, 870)
        r = 30 * S
        d.ellipse((sx - r, sy - r, sx + r, sy + r), fill=(160, 170, 185, int(230 * ap[3])), outline=(230, 235, 245, int(255 * ap[3])), width=2)
        for k in range(2):
            u = (lt * 1.2 + k / 2) % 1
            rr = r + 6 + u * 40
            d.arc((sx - rr, sy - rr, sx + rr, sy + rr), 120, 240, fill=AMBER + (int(200 * (1 - u) * ap[3]),), width=3)
    # 5 battery
    if ap[4] > 0:
        x0, y0 = P(1010, 948)
        x1, y1 = P(1230, 985)
        rrect(d, (x0, y0, x1, y1), 5, fill=(40, 60, 90, int(235 * ap[4])), outline=(140, 220, 255, int(255 * ap[4])), width=2)
        for k in (1, 2):
            xx = x0 + (x1 - x0) * k / 3
            d.line((xx, y0 + 4, xx, y1 - 4), fill=(140, 220, 255, int(200 * ap[4])), width=2)
    # 6 crane beacon
    if ap[5] > 0:
        bx, by = P(962, 362)
        r = 30 * S
        for k in range(0, 360, 30):
            d.arc((bx - r, by - r, bx + r, by + r), k, k + 18, fill=AMBER + (int(255 * ap[5]),), width=3)
    # number badges on the drawing
    anchors = [(1525, 440), (1440, 535), (1120, 830), (1268, 820), (1120, 1010), (962, 320)]
    for i, (ax, ay) in enumerate(anchors):
        a = ap[i]
        if a <= 0:
            continue
        x, y = P(ax, ay)
        r = 17
        d.ellipse((x - r, y - r, x + r, y + r), fill=AMBER + (int(255 * a),))
        t = str(i + 1)
        tw = d.textlength(t, font=F('bold', 22))
        d.text((x - tw / 2, y - 15), t, font=F('bold', 22), fill=(20, 20, 20, int(255 * a)))
    # legend
    for i, (title, sub) in enumerate(COMPONENTS):
        a = ap[i]
        if a <= 0:
            continue
        x0, y0 = 1230 + (1 - a) * 40, 250 + i * 118
        al = int(255 * a)
        d.ellipse((x0, y0 + 2, x0 + 40, y0 + 42), fill=AMBER + (al,))
        t = str(i + 1)
        tw = d.textlength(t, font=F('bold', 24))
        d.text((x0 + 20 - tw / 2, y0 + 5), t, font=F('bold', 24), fill=(20, 20, 20, al))
        d.text((x0 + 60, y0 - 2), title, font=F('demi', 32), fill=(255, 255, 255, al))
        d.text((x0 + 60, y0 + 42), sub, font=F('medium', 24), fill=(170, 195, 225, al))
    ha = fade(lt, 2.2)
    spaced(d, (110, 80), 'UNDER THE SHELL', F('demi', 24), AMBER + (int(255 * ha),), 5)
    d.text((106, 112), 'Hidden in existing cavities.', font=F('bold', 56), fill=(255, 255, 255, int(255 * ha)))
    fa = fade(lt, 11.0)
    d.text((110, 980), 'Fully reversible: the toy can go back to original any time.', font=F('medium', 30),
           fill=(200, 215, 235, int(255 * fa)))
    return compose(img, ov)


ARCH_BOXES = {
    'touch': (150, 300, 'Touch zones', 'Cab roof · doors'),
    'accel': (150, 470, 'Accelerometer', 'Wake + direction'),
    'ctrl': (800, 375, 'Controller', 'ESP32-S3 · deep sleep'),
    'leds': (1450, 230, 'Beacon LEDs', 'Rotating amber'),
    'cab': (1450, 400, 'Cabin light', 'Warm white, dimmed'),
    'amp': (1450, 570, 'Amp + speaker', 'Volume hard-capped'),
    'bat': (150, 760, 'Battery', 'NiMH or LiFePO4'),
    'pwr': (800, 760, 'Power rails', 'Always-on + switched'),
}
ARCH_ORDER = ['bat', 'pwr', 'ctrl', 'touch', 'accel', 'leds', 'cab', 'amp']
BW, BH = 320, 120


def box_edge(k, side):
    x, y = ARCH_BOXES[k][:2]
    h = 150 if k == 'ctrl' else BH
    return {'r': (x + BW, y + h / 2), 'l': (x, y + h / 2), 't': (x + BW / 2, y), 'b': (x + BW / 2, y + h)}[side]


ARCH_EDGES = [
    ('bat', 'r', 'pwr', 'l'), ('pwr', 't', 'ctrl', 'b'),
    ('touch', 'r', 'ctrl', 'l'), ('accel', 'r', 'ctrl', 'l'),
    ('ctrl', 'r', 'leds', 'l'), ('ctrl', 'r', 'cab', 'l'), ('ctrl', 'r', 'amp', 'l'),
]


def s_arch(lt):
    f = grid_bg() * 0.85
    img = Image.fromarray(f.astype(np.uint8))
    ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(ov)
    ha = fade(lt, 0.2)
    spaced(d, (110, 80), 'SYSTEM', F('demi', 24), AMBER + (int(255 * ha),), 5)
    d.text((106, 112), 'How it works.', font=F('bold', 56), fill=(255, 255, 255, int(255 * ha)))
    appear = {k: fade(lt, 0.6 + i * 0.32, 0.4) for i, k in enumerate(ARCH_ORDER)}
    # edges
    for (a, sa, b, sb) in ARCH_EDGES:
        e = min(appear[a], appear[b])
        if e <= 0:
            continue
        p, q = box_edge(a, sa), box_edge(b, sb)
        if sa in 'rl':
            mx = (p[0] + q[0]) / 2
            pts = [p, (mx, p[1]), (mx, q[1]), q]
        else:
            pts = [p, q]
        prog = fade(lt, 0.6 + max(ARCH_ORDER.index(a), ARCH_ORDER.index(b)) * 0.32, 0.6)
        # draw partial polyline
        segs = list(zip(pts, pts[1:]))
        total = sum(math.dist(u, v) for u, v in segs)
        left = total * prog
        drawn = [pts[0]]
        for u, v in segs:
            l = math.dist(u, v)
            if left >= l:
                drawn.append(v)
                left -= l
            else:
                t = left / max(l, 1)
                drawn.append((u[0] + (v[0] - u[0]) * t, u[1] + (v[1] - u[1]) * t))
                break
        d.line(drawn, fill=(110, 140, 180, int(200 * e)), width=3)
        if prog >= 1:
            u_ = (lt * 0.7 + hash((a, b)) % 100 / 100) % 1 * total
            for u, v in segs:
                l = math.dist(u, v)
                if u_ <= l:
                    x = u[0] + (v[0] - u[0]) * u_ / max(l, 1)
                    y = u[1] + (v[1] - u[1]) * u_ / max(l, 1)
                    d.ellipse((x - 7, y - 7, x + 7, y + 7), fill=AMBER + (230,))
                    break
                u_ -= l
    for k in ARCH_ORDER:
        a = appear[k]
        if a <= 0:
            continue
        x, y, title, sub = ARCH_BOXES[k]
        h = 150 if k == 'ctrl' else BH
        y += (1 - a) * 20
        al = int(255 * a)
        border = AMBER if k == 'ctrl' else (70, 90, 120)
        rrect(d, (x, y, x + BW, y + h), 18, fill=(20, 28, 42, int(240 * a)), outline=border + (al,), width=3 if k == 'ctrl' else 2)
        d.text((x + 26, y + h / 2 - 42), title, font=F('demi', 34), fill=(255, 255, 255, al))
        d.text((x + 26, y + h / 2 + 4), sub, font=F('medium', 24), fill=(160, 180, 210, al))
    fa = fade(lt, 4.2)
    d.text((110, 985), 'Sleeps at ~20 µA between play sessions. Wakes on touch or motion.', font=F('medium', 32),
           fill=(210, 220, 235, int(255 * fa)))
    return compose(img, ov)


STATS = [('0', 'holes drilled'), ('0', 'buttons'), ('~25 h', 'of play per charge'), ('~20 µA', 'standby draw')]
CHECKS = ['No lithium-ion, no button cells', 'Battery behind a screw',
          'Volume and brightness hard-capped', 'No harsh strobe',
          'Auto-sleep after 2 minutes', 'Fully reversible retrofit']
_safety_bg = None


def s_safety(lt):
    global _safety_bg
    if _safety_bg is None:
        c = Cam(1000, 780, 1.0)
        b = c.render(photo(2)).filter(ImageFilter.GaussianBlur(18))
        _safety_bg = np.asarray(b, np.float32) * 0.28
    img = finish(_safety_bg)
    ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(ov)
    ha = fade(lt, 0.2)
    spaced(d, (110, 80), 'TODDLER-PROOF BY DESIGN', F('demi', 24), AMBER + (int(255 * ha),), 5)
    d.text((106, 112), 'Safe, simple, reversible.', font=F('bold', 56), fill=(255, 255, 255, int(255 * ha)))
    for i, (big, small) in enumerate(STATS):
        a = fade(lt, 0.7 + i * 0.3, 0.5)
        x = 110 + i * 430
        al = int(255 * a)
        d.text((x, 265 + (1 - a) * 20), big, font=F('heavy', 104), fill=AMBER + (al,))
        d.text((x + 4, 405 + (1 - a) * 20), small, font=F('medium', 32), fill=(230, 230, 230, al))
    d.line((110, 505, 1810, 505), fill=(255, 255, 255, int(40 * fade(lt, 1.6))), width=2)
    for i, t in enumerate(CHECKS):
        a = fade(lt, 2.2 + i * 0.45, 0.4)
        col, row = i % 2, i // 2
        x, y = 110 + col * 860, 560 + row * 110
        al = int(255 * a)
        d.ellipse((x, y, x + 52, y + 52), fill=(60, 190, 110, al))
        d.line([(x + 14, y + 27), (x + 23, y + 37), (x + 39, y + 16)], fill=(255, 255, 255, al), width=6, joint='curve')
        d.text((x + 76, y + 4), t, font=F('demi', 36), fill=(255, 255, 255, al))
    return compose(img, ov)


def s_finale(lt):
    c = Cam(*keys(lt, [(0, 512, 384, 1.9), (9, 490, 360, 2.05)]))
    f = np.asarray(c.render(photo(1)), np.float32) * 0.72
    L = np.zeros((H, W, 3), np.float32)
    on = fade(lt, 0.9, 0.3)
    for i, (x, y, sz) in enumerate(((358, 248, 46), (690, 145, 27))):
        sx, sy = c.pt(x, y)
        beacon(L, sx, sy, sz * c.s, 2 * math.pi * 1.7 * lt + i * math.pi, on)
    img = finish(f, L)
    end = fade(lt, 4.6, 1.0)
    if end > 0:
        a = np.asarray(img, np.float32) * (1 - 0.78 * end)
        img = Image.fromarray(a.astype(np.uint8))
    img = Image.alpha_composite(img.convert('RGBA'), bottom_gradient())
    ov = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    caption(ov, window(lt, 1.4, 4.4), None, 'Same toy. New magic.', 'Built for a new generation of crane operators.')
    if end > 0:
        d = ImageDraw.Draw(ov)
        al = int(255 * fade(lt, 5.0, 0.8))
        t = 'OH MY BRUDER'
        fnt = F('heavy', 130)
        tw = d.textlength(t, font=fnt) + 12 * (len(t) - 1)
        spaced(d, ((W - tw) / 2, 380), t, fnt, AMBER + (al,), 12)
        s = 'Bruder Tele-Crane TC 4500 · beacon light & sound retrofit'
        sw = d.textlength(s, font=F('medium', 38))
        d.text(((W - sw) / 2, 560), s, font=F('medium', 38), fill=(235, 235, 235, al))
        al2 = int(200 * fade(lt, 5.8, 0.8))
        s2 = 'Concept pitch · no holes, no buttons, all smiles'
        sw2 = d.textlength(s2, font=F('regular', 28))
        d.text(((W - sw2) / 2, 640), s2, font=F('regular', 28), fill=(190, 190, 190, al2))
    out = compose(img.convert('RGB'), ov)
    fo = fade(lt, 8.2, 0.8)
    if fo > 0:
        out = Image.fromarray((np.asarray(out, np.float32) * (1 - fo)).astype(np.uint8))
    return out


SCENES = []
_t = 0.0
for fn, dur in [(s_title, 7.0), (s_kid, 7.6), (s_tap, 11.0), (s_domes, 8.0), (s_speaker, 8.0),
                (s_cabin, 7.5), (s_motion, 10.5), (s_xray, 13.0), (s_arch, 9.0), (s_safety, 8.5),
                (s_finale, 9.0)]:
    SCENES.append((_t, dur, fn))
    _t += dur - XF
TOTAL = SCENES[-1][0] + SCENES[-1][1]
START = {fn.__name__: st for st, _, fn in SCENES}


def frame_at(t):
    active = [(st, d, fn) for st, d, fn in SCENES if st <= t < st + d]
    if not active:
        active = [SCENES[-1]]
    st, d, fn = active[0]
    img = fn(t - st)
    if len(active) > 1:
        st2, d2, fn2 = active[1]
        a = smooth((t - st2) / XF)
        img = Image.blend(img, fn2(t - st2), a)
    return img


# ---------------------------------------------------------------- audio timeline
def build_audio(path):
    S = START
    ev = []
    ev.append((S['s_title'] + 0.2, A.whoosh(1.4), 0.25))
    ev.append((S['s_tap'] + TAP1, A.click(), 0.45))
    ev.append((S['s_tap'] + TAP1 + 0.08, A.double_honk(), 0.62))
    ev.append((S['s_tap'] + TAP2, A.click(), 0.45))
    ev.append((S['s_tap'] + TAP2 + 0.1, A.siren(3.2), 0.36))
    ev.append((S['s_domes'] + 0.2, A.whoosh(1.0), 0.15))
    eng = A.engine(7.0, lambda t: 26 + 4 * np.sin(t * 1.3) + 14 * np.exp(-((t - 1.2) / 0.5) ** 2), crank=0.9)
    ev.append((S['s_speaker'] + 0.8, eng, 0.5))
    ev.append((S['s_cabin'] + LIGHT_ON - 0.05, A.click(), 0.5))
    idle = A.engine(5.5, lambda t: 25 + 2 * np.sin(t * 2.0))
    ev.append((S['s_cabin'] + 1.0, idle, 0.22))
    rev = A.engine(4.0, lambda t: 26 + 30 * np.clip(t / 1.2, 0, 1) - 22 * np.clip((t - 2.8) / 1.0, 0, 1))
    ev.append((S['s_motion'] + FWD, rev, 0.55))
    ev.append((S['s_motion'] + REV + 0.2, A.beeper(3.6), 0.32))
    ev.append((S['s_xray'] + 0.0, A.scan(1.5), 0.25))
    for i in range(6):
        ev.append((S['s_xray'] + COMP_T0 + i * COMP_DT, A.blip(700 + i * 90, 1100 + i * 90), 0.22))
    for i in range(len(ARCH_ORDER)):
        ev.append((S['s_arch'] + 0.6 + i * 0.32, A.blip(600 + i * 60, 900 + i * 60, 0.06), 0.14))
    for i in range(len(CHECKS)):
        ev.append((S['s_safety'] + 2.2 + i * 0.45, A.blip(1000, 1500, 0.07), 0.16))
    ev.append((S['s_finale'] + 0.85, A.double_honk(), 0.5))
    music_cfg = (S['s_tap'] + TAP1, S['s_finale'] + 6.0, S['s_domes'], S['s_safety'] + 8.0)
    A.build(TOTAL, ev, music_cfg, path)


def _render(i):
    return frame_at(i / FPS).tobytes()


def main():
    os.makedirs(OUT, exist_ok=True)
    mode = sys.argv[1] if len(sys.argv) > 1 else 'full'
    if mode == 'preview':
        for ts in sys.argv[2:]:
            frame_at(float(ts)).save(os.path.join(OUT, f'prev_{float(ts):06.2f}.png'))
        return
    import imageio_ffmpeg
    ff = imageio_ffmpeg.get_ffmpeg_exe()
    wav = os.path.join(OUT, 'soundtrack.wav')
    build_audio(wav)
    if mode == 'audio':
        return
    mp4 = os.path.join(OUT, 'oh-my-bruder-pitch.mp4')
    n = int(TOTAL * FPS)
    cmd = [ff, '-y', '-loglevel', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{W}x{H}', '-r', str(FPS),
           '-i', '-', '-i', wav, '-c:v', 'libx264', '-preset', 'medium', '-crf', '18', '-pix_fmt', 'yuv420p',
           '-c:a', 'aac', '-b:a', '192k', '-shortest', '-movflags', '+faststart', mp4]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    with Pool(os.cpu_count()) as pool:
        for k, buf in enumerate(pool.imap(_render, range(n), chunksize=6)):
            p.stdin.write(buf)
            if k % 150 == 0:
                print(f'{k}/{n}', flush=True)
    p.stdin.close()
    p.wait()
    print('wrote', mp4, f'{TOTAL:.1f}s')


if __name__ == '__main__':
    main()
