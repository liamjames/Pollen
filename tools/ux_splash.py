#!/usr/bin/env python3
"""The power-up splash: a flower grows, sways in the wind, and its pollen blows into POLLEN.

128x32, 1 bit, drawn with the same Screen and libDaisy fonts as tools/ux_mock.py. Every frame is a pure
function of its index (no state carried between frames, a fixed seed for the grains), so the firmware can
draw any frame directly, and a skipped or late frame costs nothing. ui/splash.h is the firmware's copy:
keep the two in step (make screens' boot.png is checked against this one's last frame).

    python3 tools/ux_splash.py [out_dir]       (default out_dir: docs/ux)

Writes splash.gif (the animation at the mock-ups' scale), splash-1x.gif (true size) and splash-sheet.png
(key frames with their times). VERSION is illustrative: it comes from POLLEN_VERSION.
"""
import math
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ux_mock import F4, F6, F11, FONTS, Screen, ROOT  # noqa: E402

FPS = 30                # the UI's fast frame (Ui::kFastFrameMs, 33 ms)
END = 3.6               # seconds; then the page you left

VERSION = "V0.1"

# Layout
BASE_X, GROUND_Y = 5, 31   # the stem's foot
STEM_LEN = 23              # foot to the head's centre, fully grown
WORD_X, WORD_Y = 15, 2     # POLLEN, 11x18
COL_X, VER_Y = 83, 12      # the version, 4x6 (11 characters to the edge), level with the word's lower half

# Timeline (seconds)
T_GROW = (0.00, 0.55)      # the stem rises
T_BLOOM = (0.45, 0.95)     # bud -> open flower
T_GUST = 1.00              # the wind picks up
T_BLOW = (1.05, 2.10)      # grains leave the flower (launch window)
FLIGHT = 0.45              # each grain's flight
T_TEXT = 2.55              # the version types on
T_GRASS = (0.00, 0.60)     # blades sprout, left to right
WIND_SPEED = 160.0         # px/s: a gust reaches the right-hand blades later

# Heads, centre marked by their middle. '#' lit.
BUD = [
    ".#.",
    "###",
    ".#.",
]
HALF = [
    "..#.#..",
    ".......",
    "#.###.#",
    "..###..",
    "#.###.#",
    ".......",
    "..#.#..",
]
OPEN = [
    "..##.##..",
    "..##.##..",
    "##.....##",
    "##.###.##",
    "...###...",
    "##.###.##",
    "##.....##",
    "..##.##..",
    "..##.##..",
]
# Leaves, from the stem point outwards (dx, dy)
LEAF_L = [(-1, 0), (-2, -1), (-3, -1), (-2, 0)]
LEAF_R = [(1, 0), (2, -1), (3, -2), (2, -2), (1, -1)]


def rnd(v):
    """Half up, as ui/splash.h rounds (Python's round() goes to even)."""
    return math.floor(v + 0.5)


def smooth(a, b, t):
    if t <= a:
        return 0.0
    if t >= b:
        return 1.0
    u = (t - a) / (b - a)
    return u * u * (3 - 2 * u)


def lean(t):
    """The top of the stem's sideways offset in pixels (+ = right, the wind blows from the left)."""
    calm = 0.8 * math.sin(2 * math.pi * 0.8 * t) * smooth(0.5, 1.0, t)
    if t < T_GUST:
        return calm
    u = t - T_GUST
    # a gust: rises fast, a damped wobble on top, eases off after the grains have gone
    push = 2.6 * smooth(0.0, 0.25, u) * (1 - 0.65 * smooth(1.1, 1.8, u))
    wobble = 0.9 * math.exp(-1.6 * u) * math.sin(2 * math.pi * 2.2 * u)
    flutter = 0.35 * math.sin(2 * math.pi * 3.1 * u + 1.0) * smooth(0.1, 0.4, u) * (1 - smooth(1.0, 1.6, u))
    return push + wobble + flutter + calm


def stem_points(t):
    """(x, y) of each stem pixel from the foot up, and the head's centre."""
    grown = smooth(*T_GROW, t)
    n = max(1, rnd(STEM_LEN * grown))
    top = lean(t)
    pts = []
    for i in range(n + 1):
        s = i / STEM_LEN
        pts.append((BASE_X + rnd(top * s * s), GROUND_Y - i))
    return pts, pts[-1], grown


def head_centre(t):
    _, (x, y), _ = stem_points(t)
    return x, y


def stamp(s, art, cx, cy):
    h, w = len(art), len(art[0])
    for j, row in enumerate(art):
        for i, ch in enumerate(row):
            if ch == "#":
                s.set(cx - w // 2 + i, cy - h // 2 + j)


def draw_flower(s, t):
    pts, (hx, hy), grown = stem_points(t)
    for x, y in pts[:-1]:
        s.set(x, y)
    # leaves unfurl as the stem passes them
    for at, leaf, start in ((7, LEAF_L, 0.30), (12, LEAF_R, 0.40)):
        if len(pts) > at:
            k = rnd(len(leaf) * smooth(start, start + 0.2, t))
            x, y = pts[at]
            for dx, dy in leaf[:k]:
                s.set(x + dx, y + dy)
    b = smooth(*T_BLOOM, t)
    art = BUD if b < 0.34 else HALF if b < 0.67 else OPEN
    if grown > 0.6:
        stamp(s, art, hx, hy)


def blades():
    """The meadow along the bottom: (x, height, phase) for each blade, 2-3 px apart, across the width."""
    rng = Lcg(0x47524153)  # 'GRAS'
    out, x = [], 0
    while x < 128:
        if abs(x - BASE_X) > 1:                       # leave the stem's foot clear
            out.append((x, 2 + int(6 * rng.next()), 2 * math.pi * rng.next()))
        x += 2 + int(2 * rng.next())
    return out


def draw_grass(s, t):
    for bx, h, phase in BLADES:
        grown = smooth(T_GRASS[0] + 0.4 * bx / 128, T_GRASS[0] + 0.4 * bx / 128 + 0.2, t)
        n = rnd(h * grown)
        if n == 0:
            continue
        # the same wind as the flower, arriving later further right, and each blade's own flutter
        bend = lean(t - bx / WIND_SPEED) * h / 8.0 + 0.6 * math.sin(2 * math.pi * 1.3 * t + phase) * h / 6.0
        for k in range(n):
            f = (k + 1) / h
            s.set(bx + rnd(bend * f * f), GROUND_Y - k)


def word_pixels():
    s = Screen()
    s.text(WORD_X, WORD_Y, "POLLEN", F11)
    return [(x, y) for y in range(32) for x in range(128) if s.get(x, y)]


class Lcg:
    def __init__(self, seed):
        self.v = seed

    def next(self):  # 0..1, the same numbers in C (uint32 LCG, top 24 bits)
        self.v = (self.v * 1664525 + 1013904223) & 0xFFFFFFFF
        return (self.v >> 8) / float(1 << 24)


def grains():
    """Each lit pixel of POLLEN gets one grain: launch time, arc height and wobble phase."""
    rng = Lcg(0x504F4C4C)  # 'POLL'
    out = []
    px = word_pixels()
    x0, x1 = min(p[0] for p in px), max(p[0] for p in px)
    for x, y in px:
        order = (x - x0) / (x1 - x0)                  # left letters first
        launch = T_BLOW[0] + (T_BLOW[1] - T_BLOW[0]) * min(1.0, 0.8 * order + 0.2 * rng.next())
        arc = 4 * rng.next() - 1                      # lifted a little by the wind before it settles
        phase = 2 * math.pi * rng.next()
        out.append((x, y, launch, arc, phase))
    return out


GRAINS = grains()
BLADES = blades()


def draw_grains(s, t):
    for tx, ty, launch, arc, phase in GRAINS:
        u = (t - launch) / FLIGHT
        if u < 0:
            continue
        if u >= 1:
            s.set(tx, ty)
            continue
        hx, hy = head_centre(launch)
        hx += 4                                       # off the right-hand petals
        e = 1 - (1 - u) ** 2                          # ease out: thrown fast, drifts in
        x = hx + (tx - hx) * e + 1.5 * math.sin(phase + 9 * u) * (1 - u)
        y = hy + (ty - hy) * u - arc * math.sin(math.pi * u) + 1.5 * math.sin(phase * 1.7 + 7 * u) * (1 - u)
        s.set(rnd(x), rnd(y))


def typed(s, x, y, text, font, t, start, per_char=1.0 / FPS):
    n = 0 if t < start else min(len(text), 1 + int((t - start) / per_char))
    s.text(x, y, text[:n], font)


def frame(i):
    t = (i * 1000 // FPS) / 1000.0  # whole milliseconds, as the firmware's clock
    s = Screen()
    draw_grains(s, t)
    draw_flower(s, t)
    draw_grass(s, t)
    typed(s, COL_X, VER_Y, VERSION, F4, t, T_TEXT, 2.0 / FPS)
    return s


def img_1x(s):
    img = Image.new("RGB", (128, 32))
    img.putdata([(236, 244, 255) if s.px[y][x] else (14, 16, 22) for y in range(32) for x in range(128)])
    return img


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "docs", "ux")
    os.makedirs(out, exist_ok=True)
    n = int(round(END * FPS)) + 1
    frames = [frame(i) for i in range(n)]
    tmp = os.path.join(out, ".splash_tmp.png")
    big = [f.png(tmp) for f in frames]
    os.remove(tmp)
    ms = [round(1000 / FPS)] * n
    ms[-1] = 1200  # hold the last frame in the preview before it loops
    big[0].save(os.path.join(out, "splash.gif"), save_all=True, append_images=big[1:], duration=ms, loop=0)
    small = [img_1x(f) for f in frames]
    small[0].save(os.path.join(out, "splash-1x.gif"), save_all=True, append_images=small[1:], duration=ms, loop=0)

    keys = [0.20, 0.45, 0.70, 1.00, 1.20, 1.40, 1.60, 1.85, 2.10, 2.60, 2.90, END]
    cw, ch = big[0].size
    cols = 2
    rows = (len(keys) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (cw + 20) + 20, rows * (ch + 34) + 20), (32, 34, 40))
    d = ImageDraw.Draw(sheet)
    for k, t in enumerate(keys):
        i = min(n - 1, int(round(t * FPS)))
        x = 20 + (k % cols) * (cw + 20)
        y = 20 + (k // cols) * (ch + 34)
        sheet.paste(big[i], (x, y))
        d.text((x, y + ch + 6), "t = %.2f s  (frame %d)" % (i / FPS, i), fill=(200, 205, 215))
    sheet.save(os.path.join(out, "splash-sheet.png"))
    print("wrote %d frames (%.2f s at %d fps) to %s" % (n, (n - 1) / FPS, FPS, out))


if __name__ == "__main__":
    main()
