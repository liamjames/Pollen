#!/usr/bin/env python3
"""Pixel-accurate mock-ups of Pollen's 128x32 OLED screens.

Text uses libDaisy's own font data (lib/libDaisy/src/util/oled_fonts.c) and the same drawing rules as
libDaisy's WriteChar: every glyph fills its whole cell (background included), and a character that would
cross the right or bottom edge is not drawn. So if it fits here, it fits on the module.

    python3 tools/ux_mock.py [out_dir]        (default out_dir: docs/ux)

Needs Pillow. The data on the screens is illustrative.
"""
import math
import os
import re
import struct
import sys

from PIL import Image, ImageDraw

W, H = 128, 32
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT_SRC = os.path.join(ROOT, "lib", "libDaisy", "src", "util", "oled_fonts.c")


def load_fonts():
    src = open(FONT_SRC).read()
    sizes = {}
    for m in re.finditer(r"FontDef\s+Font_\w+\s*=\s*\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(Font\w+)\s*\}", src):
        sizes[m.group(3)] = (int(m.group(1)), int(m.group(2)))
    fonts = {}
    for m in re.finditer(r"static const uint16_t (Font\w+)\[\] = \{(.*?)\};", src, re.S):
        name = m.group(1)
        body = re.sub(r"//[^\n]*", "", m.group(2))
        data = [int(v, 16) for v in re.findall(r"0x[0-9a-fA-F]+", body)]
        w, h = sizes[name]
        assert len(data) >= 95 * h, (name, len(data))
        fonts[name] = (w, h, data)
    return fonts


FONTS = load_fonts()
F4 = "Font4x6"
F6 = "Font6x8"
F7 = "Font7x10"
F11 = "Font11x18"


class Screen:
    def __init__(self):
        self.px = [[False] * W for _ in range(H)]

    def set(self, x, y, on=True):
        if 0 <= x < W and 0 <= y < H:
            self.px[y][x] = on

    def get(self, x, y):
        return 0 <= x < W and 0 <= y < H and self.px[y][x]

    def xor(self, x, y):
        if 0 <= x < W and 0 <= y < H:
            self.px[y][x] = not self.px[y][x]

    # libDaisy WriteString semantics: whole cells, stop at the edge
    def text(self, x, y, s, font=F6, on=True, right=W):
        """Draw like libDaisy's WriteString; `right` clips at a region edge (what Pollen's TextIn() will do)."""
        w, h, data = FONTS[font]
        for ch in s:
            c = ord(ch)
            if c < 32 or c > 126:
                continue
            if x + w > min(W, right) or y + h > H:
                break
            for i in range(h):
                b = data[(c - 32) * h + i]
                for j in range(w):
                    self.set(x + j, y + i, on if (b << j) & 0x8000 else not on)
            x += w
        return x

    def inv_text(self, x, y, s, font=F6):
        """Inverse text with a 1 px lit margin all round: the only readable way to invert on this panel."""
        w, h, _ = FONTS[font]
        self.rect(x, y, x + len(s) * w + 1, y + h, fill=True)
        return self.text(x + 1, y + 1, s, font, on=False) + 1

    def width(self, s, font=F6):
        return len(s) * FONTS[font][0]

    def rect(self, x0, y0, x1, y1, fill=False, on=True):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                if fill or x in (x0, x1) or y in (y0, y1):
                    self.set(x, y, on)

    def hline(self, x0, x1, y, step=1):
        for x in range(x0, x1 + 1, step):
            self.set(x, y)

    def vline(self, x, y0, y1, step=1):
        for y in range(y0, y1 + 1, step):
            self.set(x, y)

    def line(self, x0, y0, x1, y1):
        n = max(abs(x1 - x0), abs(y1 - y0), 1)
        for i in range(n + 1):
            self.set(round(x0 + (x1 - x0) * i / n), round(y0 + (y1 - y0) * i / n))

    def png(self, path, scale=5):
        on_c, off_c, gap_c = (236, 244, 255), (14, 16, 22), (6, 7, 10)
        img = Image.new("RGB", (W * scale + 2 * scale, H * scale + 2 * scale), gap_c)
        d = ImageDraw.Draw(img)
        for y in range(H):
            for x in range(W):
                x0, y0 = (x + 1) * scale, (y + 1) * scale
                d.rectangle([x0, y0, x0 + scale - 2, y0 + scale - 2], fill=on_c if self.px[y][x] else off_c)
        img.save(path)
        return img


# ------------------------------------------------------------------------------------------- shared parts

def beat_pips(s, beat, x=111, beats=4):
    """3x3 beat pips at the top right, one a beat: the current beat filled, the rest outlined. Up to four
    on a row (y 1-3); bars of 5-8 beats on two rows (y 1-3, 5-7); longer bars modulo 8 (plan C3)."""
    for b in range(max(1, min(beats, 8))):
        x0, y0 = x + (b % 4) * 4, 1 + (b // 4) * 4
        s.rect(x0, y0, x0 + 2, y0 + 2, fill=(b == beat))
        if b != beat:
            s.set(x0 + 1, y0 + 1, False)


def header(s, tag, name, beat=0, glitch=False, beats=4):
    """Edit-page header: inverted page tag, parameter name, beat pips (and a glitch marker)."""
    x = s.inv_text(0, 0, tag, F6)
    s.text(x + 3, 1, name, F6, right=104)
    if glitch:
        s.rect(105, 1, 108, 4, fill=True)
    beat_pips(s, beat, beats=beats)


def focus_value(s, value, unit):
    """The parameter being edited, big, with its unit small at the baseline."""
    x = s.text(0, 10, value, F11, right=77)
    if unit:
        s.text(x + 1, 18, unit, F6, right=77)  # rows 18..25: clear of the footer's cells


def footer(s, index, count, nxt):
    """Small footer: position among the page's parameters (dots up to 5, else n/N), then the next one."""
    x = 0
    if count <= 5:
        for i in range(count):
            if i == index:
                s.rect(x, 27, x + 2, 29, fill=True)
            else:
                s.set(x + 1, 28)
            x += 4
    else:
        x = s.text(0, 26, "%d/%d" % (index + 1, count), F4)
    s.text(x + 4, 26, nxt, F4, right=77)


def panel(s):
    """Frame of the right-hand mini visual: x 80..127, y 11..31."""
    s.vline(78, 12, 31, step=2)


def item_corner(s, index, count, y0=10):
    """A plot page's item position (EQ): n/N in 4x6 in the plot's top-right corner, in a cleared box. The
    response is drawn after it and wins."""
    t = "%d/%d" % (index + 1, count)
    w = s.width(t, F4)
    s.rect(W - w - 2, y0, W - 1, y0 + 6, fill=True, on=False)
    s.text(W - w, y0, t, F4)


RING_NOW = ["HOM", "SCP", "GLT", "CLK", "EQ", "CMP", "SAT", "LIM", "KNB", "PRE", "SYS"]  # the ring's pages today (M6)


def tab_strip(s, tags, index, on=True, rule=True):
    """The page tab strip, while the left encoder turns and 1.5 s after (UX.md, Navigation). The current tag
    inverse and centred (outlined if its block is off), two each side in 6x8 a row higher, wrapping; row 9 the
    page rule: a dot per page, a dash for this one. HOME has no rule (its meters start at row 8)."""
    s.rect(0, 0, W - 1, 9 if rule else 7, fill=True, on=False)
    n = len(tags)
    cur = tags[index]
    w = s.width(cur, F6) + 2
    cx = W // 2 - w // 2
    if on:
        s.inv_text(cx, 0, cur, F6)
    else:
        s.rect(cx, 0, cx + w - 1, 8, fill=True, on=False)
        s.rect(cx, 0, cx + w - 1, 8)
        s.text(cx + 1, 1, cur, F6)
    side = (n - 1) // 2 if n - 1 < 4 else 2
    r, l = cx + w + 4, cx - 4
    for k in range(1, side + 1):
        r = s.text(r, 0, tags[(index + k) % n], F6) + 4
        t = tags[(index - k) % n]
        l -= s.width(t, F6)
        s.text(l, 0, t, F6)
        l -= 4
    if rule:
        for i in range(n):
            a, b = i * W // n, (i + 1) * W // n - 1
            if i == index:
                s.hline(a, b - 1, 9)
            else:
                s.set((a + b) // 2, 9)


# ------------------------------------------------------------------------------------------- screens

def home(bypass=False, glitch=True):
    s = Screen()
    s.text(0, 0, "128.0", F6)
    s.text(31, 1, "BPM", F4)
    s.text(48, 0, "1/16", F6)
    s.text(76, 1, "PUNCH*", F4, right=104)  # the loaded preset; * = edited since
    beat_pips(s, 2)
    # gain reduction rows: low, mid, high, limiter. 0..12 dB over 48 px, number on the right
    rows = [("LO", 4.5), ("MD", 2.0), ("HI", 6.0), ("LM", 1.5)]
    for i, (lab, gr) in enumerate(rows):
        y = 8 + i * 6
        s.text(0, y, lab, F4)
        n = round(gr / 12 * 48)
        s.rect(10, y + 1, 10 + n, y + 3, fill=True)
        s.set(58, y + 2)
        s.text(62, y, "%.1f" % gr, F4)
    # IN (after TRIM) and OUT meters, L and R, 2 px each (-36..0 dBFS over 22 px), 0 dBFS tick above
    for x, pk in ((79, 0.25), (82, 0.21), (86, 0.5), (89, 0.42)):  # host/screens.cpp's figures
        lvl = 20 * math.log10(pk)
        n = round((lvl + 36) / 36 * 21)
        s.rect(x, 32 - n, x + 1, 31, fill=True)
    s.hline(78, 90, 9, step=2)
    # right box: glitch in progress, or bypass
    if bypass:
        s.rect(92, 8, 127, 31, fill=True)
        s.text(98, 15, "BYP", F6, on=False)
    elif glitch:
        s.rect(92, 8, 127, 31, fill=True)
        s.text(94, 10, "ROLL", F6, on=False)
        s.text(96, 20, "x3", F7, on=False)
    else:
        s.rect(92, 8, 127, 31)
        s.text(100, 16, "--", F6)
    return s


def f32(x):
    """x rounded to a C float: single-precision arithmetic, one operation at a time."""
    return struct.unpack("f", struct.pack("f", x))[0]


SC_TILT, SC_RANGE = 4.5, 36.0  # SCOPE's defaults
SC_Y0, SC_Y1 = 7, 31  # plot rows


def sc_hz(c):
    return 20.0 * math.pow(1000.0, c / 127.0)


def sc_shapes(c):
    """Illustrative live, average and reference spectra, 0..1 of the plot height after TILT."""
    f = c / 127
    hump = 0.62 + 0.25 * math.exp(-math.pow((f - 0.18) / 0.10, 2)) - 0.18 * f
    live = hump + 0.035 * math.sin(c * 0.31) + 0.02 * math.sin(c * 0.77)
    ref = 0.60 + 0.20 * math.exp(-math.pow((f - 0.2) / 0.12, 2)) - 0.10 * f
    return live, hump, ref


def sc_data():
    """The analyser's frame as host/screens.cpp makes it: untilted dB, the reference in 0.5 dB steps."""
    live, avg, ref, octs = [], [], [], []
    for c in range(W):
        oct_d = math.log2(sc_hz(c) / 1000.0)
        lv, av, rf = sc_shapes(c)
        live.append(f32((lv - 1.0) * 36.0 - 4.5 * oct_d))
        avg.append(f32((av - 1.0) * 36.0 - 4.5 * oct_d))
        ref.append(lround(((rf - 1.0) * 36.0 - 4.5 * oct_d) * 2.0))
        octs.append(f32(oct_d))
    return live, avg, ref, octs


def sc_row(db, y0=SC_Y0, y1=SC_Y1, rng=SC_RANGE):
    """ui::Ui::LevelRow: 0 dB at y0, -RANGE at y1."""
    y = y0 + lround(f32(f32(-db / rng) * (y1 - y0)))
    return min(max(y, y0), y1)


def sc_tilted(db, oct_f):
    return f32(db + f32(SC_TILT * oct_f))


def sc_trace(s, tr, octs, y0=SC_Y0, y1=SC_Y1):
    """A solid line with a 1 px cleared halo either side, so it reads over a dither area."""
    pts = [sc_row(sc_tilted(tr[c], octs[c]), y0, y1) for c in range(W)]
    for c in range(W):
        a, b = sorted((pts[c], pts[c - 1] if c else pts[c]))
        for y in range(a - 1, b + 2):
            if y0 <= y <= y1:
                s.set(c, y, False)
    for c in range(W):
        a, b = sorted((pts[c], pts[c - 1] if c else pts[c]))
        s.vline(c, a, b)


def sc_band_diffs(live, ref):
    """Live minus the reference over each compressor band's columns (XOVER LO and HI at their defaults)."""
    xo = (f32(log_param(86)), f32(log_param(192)))
    sums, ns = [0.0, 0.0, 0.0], [0, 0, 0]
    for c in range(W):
        hz = sc_hz(c)
        b = 0 if hz < xo[0] else 1 if hz < xo[1] else 2
        sums[b] = f32(sums[b] + f32(live[c] - 0.5 * ref[c]))
        ns[b] += 1
    out = []
    for tag, sm, n in zip("LMH", sums, ns):
        v = lround(f32(f32(sm / n) * 10.0))
        out.append("%s%s%d.%d" % (tag, "-" if v < 0 else "+", abs(v) // 10, abs(v) % 10))
    return " ".join(out)


def scope(mode="OVERLAY", head=True):
    """SCOPE as built in M4: R2 holds a reference; TILT 4.5 dB/oct, RANGE 36 dB; the crossovers tick the top."""
    s = Screen()
    live, avg, ref, octs = sc_data()
    if mode == "DIFF":  # live minus reference about a dotted centre line, +-RANGE/4
        mid, half = (SC_Y0 + SC_Y1) // 2, (SC_Y1 - SC_Y0) // 2
        s.hline(0, W - 1, mid, step=2)
        for c in range(W):
            d = f32(f32(live[c] - 0.5 * ref[c]) / f32(SC_RANGE * 0.25))
            n = lround(f32(min(max(d, -1.0), 1.0) * half))
            s.vline(c, mid - n if n > 0 else mid, mid if n > 0 else mid - n)
    else:  # the reference a 50% dither area, the trace over it
        for c in range(W):
            for y in range(sc_row(sc_tilted(0.5 * ref[c], octs[c])), SC_Y1 + 1):
                if (c + y) % 2 == 0:
                    s.set(c, y)
        sc_trace(s, avg if mode == "AVG" else live, octs)
    for xo in (log_param(86), log_param(192)):
        c = lround(math.log10(xo / 20) / 3 * 127)
        s.vline(c, SC_Y0, SC_Y0 + 1)
    if head:
        view = {"OVERLAY": "OVR", "DIFF": "DIFF", "AVG": "AVG"}[mode]
        s.text(0, 0, "R2 " + view + "  " + sc_band_diffs(live, ref), F4)
    return s


def home_scope():
    """HOME, SCOPE MINI as built in M4: HOME's top row, the band differences, the live trace at half height."""
    s = Screen()
    live, avg, ref, octs = sc_data()
    s.text(0, 0, "128.0", F6)
    s.text(31, 1, "BPM", F4)
    s.text(48, 0, "1/16", F6, right=75)  # the glitch's GRID (M6)
    s.text(76, 1, "PUNCH*", F4, right=104)
    beat_pips(s, 2)
    s.text(0, 9, sc_band_diffs(live, ref), F4)
    for c in range(W):
        for y in range(sc_row(sc_tilted(live[c], octs[c]), 16, SC_Y1) + 1, SC_Y1 + 1):
            if (c + y) % 2 == 0:
                s.set(c, y)
    sc_trace(s, live, octs, 16, SC_Y1)
    return s


def touch():
    """A knob was turned: its name and value take over the screen for 1.2 s."""
    s = Screen()
    x = s.inv_text(0, 0, "K1", F6)
    s.text(x + 3, 1, "GRID", F6)
    s.text(80, 1, "+CV", F6)
    beat_pips(s, 1)
    s.text(0, 10, "1/16T", F11)
    s.text(82, 13, "KNOB 55%", F4)
    s.text(82, 20, "NOW  42%", F4)
    # knob travel: filled to the knob; the notch is where CV has taken it right now
    s.rect(0, 28, 127, 31)
    s.rect(1, 29, 70, 30, fill=True)
    s.vline(53, 26, 31)
    s.set(53, 29, False)
    s.set(53, 30, False)
    return s


def touch_knob():
    """M3's touch view: no CV detection yet, so no +CV, NOW or notch. K7 at 55%: 26.4 dB of drive."""
    s = Screen()
    x = s.inv_text(0, 0, "K7", F6)
    s.text(x + 3, 1, "SAT DRIVE", F6)
    for xx in range(116, 121):  # no clock: the dash
        s.set(xx, 2)
    focus_value(s, "26.4", "dB")
    s.text(82, 13, "KNOB 55%", F4)
    s.rect(0, 28, 127, 31)
    s.rect(1, 29, 70, 30, fill=True)
    return s


def spectrum(col):
    """Illustrative output spectrum (0..1 of the plot height, after the scope's tilt)."""
    f = col / 127
    return (0.42 + 0.22 * math.exp(-((f - 0.18) / 0.10) ** 2) - 0.25 * f
            + 0.05 * math.sin(col * 0.31) + 0.03 * math.sin(col * 0.77))


def target(col):
    """Illustrative reference trace (a captured target)."""
    f = col / 127
    return 0.48 + 0.16 * math.exp(-((f - 0.2) / 0.12) ** 2) - 0.14 * f


def col_of(hz):
    return round(math.log(hz / 20, 1000) * 127)


def eq_mag(f):
    """Illustrative EQ: HPF 30 Hz, low shelf +5 dB at 120 Hz, bell -4 dB at 1 kHz, high shelf +3 dB at 10 kHz."""
    hp = -12 * max(0.0, math.log2(30 / f)) if f < 30 else 0.0
    ls = 5.0 / (1 + (f / 120) ** 2)
    bell = -4.0 * math.exp(-(math.log2(f / 1000) / 0.8) ** 2)
    hs = 3.0 / (1 + (10000 / f) ** 2)
    return max(-12.0, hp + ls + bell + hs)


EQ_BANDS = [("HPF", 30), ("LOW", 120), ("BELL", 1000), ("HIGH", 10000)]
XOVERS = (150, 2500)
EQ_ITEMS = ["HPF", "HPF SLOPE", "LOW GAIN", "LOW FREQ", "BELL GAIN", "BELL FREQ", "BELL Q", "HIGH GAIN", "HIGH FREQ",
            "TILT"]


def eq(sel=2, name="BELL FREQ", value="1.0K", spectrum_on=True, on=True):
    """EQ: a plot page. The output spectrum against the target, the EQ's response on top, a handle per band
    (the one being edited filled, with its line), the compressor's crossover splits dashed."""
    s = Screen()
    if on:
        x = s.inv_text(0, 0, "EQ", F6)
    else:  # block off: tag outlined
        s.rect(0, 0, 15, 9)
        s.text(2, 1, "EQ", F6)
        x = 16
    s.text(x + 3, 1, name, F6, right=104)
    vx = 104 - s.width(value) - 1
    s.inv_text(vx - 1, 0, value, F6)
    beat_pips(s, 3)
    y0, y1 = 10, 31
    hgt = y1 - y0 + 1
    yc = (y0 + y1) // 2  # 0 dB of the EQ curve; +-12 dB over the plot
    if spectrum_on:
        for col in range(W):  # live output: 25% dither area, no edge (the only solid line is the EQ)
            top = y1 - round(max(0, min(1, spectrum(col))) * (hgt - 1))
            for y in range(top, y1 + 1):
                if (col + 2 * y) % 4 == 0:
                    s.set(col, y)
        for col in range(W):  # target: dashed (2 on, 2 off), inverting what it crosses
            if col % 4 < 2:
                s.xor(col, y1 - round(target(col) * (hgt - 1)))
    for xo in XOVERS:  # the compressor's band splits
        for y in range(y0, y1 + 1, 3):
            s.set(col_of(xo), y)
    item_corner(s, EQ_ITEMS.index(name), len(EQ_ITEMS))
    # the EQ response: solid, 1 px cleared halo
    pts = [round(yc - eq_mag(20 * 1000 ** (c / 127)) / 12 * (hgt // 2 - 1)) for c in range(W)]
    for c in range(W):
        a, b = sorted((pts[c], pts[c - 1] if c else pts[c]))
        for y in range(a - 1, b + 2):
            if y0 <= y <= y1:
                s.set(c, y, False)
    for c in range(W):
        a, b = sorted((pts[c], pts[c - 1] if c else pts[c]))
        if on or c % 3 == 0:  # dotted while the EQ is off
            s.vline(c, max(y0, a), min(y1, b))
    # band handles: hollow 3x3 on the curve, the edited band filled with a dotted drop line
    for i, (_, hz) in enumerate(EQ_BANDS):
        c = col_of(hz)
        hy = min(max(pts[c], y0 + 1), y1 - 1)
        s.rect(c - 2, hy - 2, c + 2, hy + 2, fill=True, on=False)
        if i == sel:
            s.rect(c - 1, hy - 1, c + 1, hy + 1, fill=True)
            for y in range(hy + 3, y1 + 1, 2):
                s.set(c, y)
        else:
            s.rect(c - 1, hy - 1, c + 1, hy + 1)
    return s


def lround(x):
    """C's lround: halves away from zero (Python's round() goes to even)."""
    return int(math.copysign(math.floor(abs(x) + 0.5), x))


# The EQ's analog shapes (dsp/master/eq.h, eq::analog); the firmware's designs are held to them within 0.5 dB.
def an_peak(f, f0, db, q):
    a = 10 ** (db / 40)
    s = 1j * f / f0
    return (s * s + s * (a / q) + 1) / (s * s + s / (a * q) + 1)


def an_low_shelf(f, fc, db):
    g = math.sqrt(10 ** (db / 20))
    s = 1j * f / fc
    return (s + g) / (s + 1 / g)


def an_high_shelf(f, fc, db):
    big = 10 ** (db / 20)
    g = math.sqrt(big)
    s = 1j * f / fc
    return big * (s + 1 / g) / (s + g)


def an_hpf2(f, fc, q):
    s = 1j * f / fc
    return s * s / (s * s + s / q + 1)


def log_param(raw, a=10.0, per_decade=80.0):
    """A Log parameter's physical value (core/params.h)."""
    return a * 10 ** (raw / per_decade)


def eq_plot(on=True):
    """M3's EQ page as built (no scope yet, so no spectrum or target): HPF 30 Hz, LOW +3.5 dB at 100 Hz being
    edited, BELL -4 dB at 1 kHz, HIGH +3 dB at 7.9 kHz; the curve from the analog shapes, as the firmware draws it."""
    hpf, low, bell, high = log_param(38), log_param(80), log_param(160), log_param(232)
    q = log_param(-6, 1.0, 40.0)
    xovers = (log_param(86), log_param(192))
    s = Screen()
    if on:
        x = s.inv_text(0, 0, "EQ", F6)
    else:
        s.rect(0, 0, 15, 9)
        s.text(2, 1, "EQ", F6)
        x = 16
    s.text(x + 3, 1, "LOW GAIN", F6, right=104)
    for xx in range(116, 121):  # no clock: the dash
        s.set(xx, 2)
    s.inv_text(104 - s.width("+3.5") - 2, 0, "+3.5", F6)
    y0, y1, mid, half = 10, 31, 20, 10

    def col(hz):
        return lround(math.log10(hz / 20) / 3 * 127)

    for xo in xovers:
        s.vline(col(xo), y0, y1, step=3)
    item_corner(s, EQ_ITEMS.index("LOW GAIN"), len(EQ_ITEMS))

    def db(f):
        h = an_low_shelf(f, low, 3.5) * an_peak(f, bell, -4.0, q) * an_high_shelf(f, high, 3.0)
        h *= an_hpf2(f, hpf, 0.70710678118654752)
        return 20 * math.log10(abs(h))

    pts = [mid - lround(db(20 * 1000 ** (c / 127)) / 12 * half) for c in range(W)]
    for c in range(W):
        a, b = sorted((pts[c], pts[c - 1] if c else pts[c]))
        for y in range(a - 1, b + 2):
            if y0 <= y <= y1:
                s.set(c, y, False)
    for c in range(W):
        a, b = sorted((pts[c], pts[c - 1] if c else pts[c]))
        if on or c % 3 == 0:
            s.vline(c, max(y0, a), min(y1, b))
    for i, hz in enumerate((hpf, low, bell, high)):
        c = col(hz)
        hy = min(max(pts[min(max(c, 0), W - 1)], y0 + 1), y1 - 1)
        s.rect(c - 2, hy - 2, c + 2, hy + 2, fill=True, on=False)
        if i == 1:
            s.rect(c - 1, hy - 1, c + 1, hy + 1, fill=True)
            for y in range(hy + 3, y1 + 1, 2):
                s.set(c, y)
        else:
            s.rect(c - 1, hy - 1, c + 1, hy + 1)
    return s


def comp_panel(s, sel=1, chars=("VCA", "FET", "OPT"), grs=(4, 7, 2)):
    """Per band: GR bar hanging from the top, the band's character under it; edited band(s) underlined."""
    for i in range(3):
        x = 81 + i * 16
        n = round(grs[i] / 12 * 11)
        s.rect(x + 2, 11, x + 10, 22)
        s.rect(x + 2, 11, x + 10, 11 + n, fill=True)
        s.text(x, 24, chars[i], F4)
        if sel == 3 or i == sel:
            s.hline(x, x + 11, 31)


def comp():
    s = Screen()
    header(s, "CMP", "MD THRESH", beat=0)
    focus_value(s, "-18", "dB")
    footer(s, 2, 15, "RATIO 4:1")
    panel(s)
    comp_panel(s, sel=1)
    return s


def comp_char():
    """CHARACTER per band: the low band switched to OPTO."""
    s = Screen()
    header(s, "CMP", "LO CHAR", beat=1)
    focus_value(s, "OPTO", "")
    footer(s, 1, 15, "THRESH -22DB")
    panel(s)
    comp_panel(s, sel=0, chars=("OPT", "FET", "OPT"))
    return s


def comp_all():
    """BAND = ALL: a turn moves every band's value by the same step; the footer shows the other two."""
    s = Screen()
    header(s, "CMP", "ALL ATTACK", beat=2)
    focus_value(s, "12", "MS")
    s.text(0, 26, "LO 20MS HI 5.0MS", F4, right=77)
    panel(s)
    comp_panel(s, sel=3)
    return s


def sat():
    s = Screen()
    header(s, "SAT", "DRIVE", beat=1)
    focus_value(s, "12", "dB")
    footer(s, 1, 4, "MIX 100%")
    panel(s)
    # transfer curve, input -1..1 across, output -1..1 up
    x0, x1, y0, y1 = 82, 126, 10, 31
    s.hline(x0, x1, (y0 + y1) // 2, step=3)
    s.vline((x0 + x1) // 2, y0, y1, step=3)
    prev = None
    for x in range(x0, x1 + 1):
        v = (x - x0) / (x1 - x0) * 2 - 1
        o = math.tanh(2.6 * v + 0.15) / math.tanh(2.6)
        y = round((y0 + y1) / 2 - o * (y1 - y0) / 2)
        if prev:
            s.line(prev[0], prev[1], x, y)
        prev = (x, y)
    return s


def limit():
    s = Screen()
    header(s, "LIM", "CEILING", beat=2)
    focus_value(s, "-0.3", "dB")
    footer(s, 0, 5, "LOOK 1.5MS")
    panel(s)
    # gain reduction history, scrolling right to left: last ~5 s, 0..6 dB down from the top
    for i, x in enumerate(range(80, 128)):
        gr = 1.2 + 1.0 * math.sin(i * 0.55) ** 8 * 3 + (2.5 if i % 12 in (3, 4) else 0)
        n = round(min(6, gr) / 6 * 21)
        s.vline(x, 12, 12 + n)
    return s


def glitch():
    s = Screen()
    header(s, "GLT", "TYPE", beat=1, glitch=True)
    focus_value(s, "ROLL", "")
    footer(s, 0, 8, "SMOOTH 2MS")
    panel(s)
    # repeats getting shorter and quieter: block widths and heights
    x = 81
    w, h = 16, 20
    while x < 127 and w >= 1:
        s.rect(x, 31 - h, min(126, x + w - 2), 31, fill=True)
        x += w
        w = max(1, w // 2)
        h = max(3, int(h * 0.8))
    return s


CLOCK_ITEMS = 6  # PPQN, BAR LEN, CLK OUT, OUT DELAY, INT BPM, DOWNBEAT


def clock_locked_panel(s):
    panel(s)
    s.text(81, 12, "128.0", F6)
    s.text(81, 21, "JIT 0.3MS", F4)
    # incoming pulses
    for i in range(12):
        s.vline(81 + i * 4, 28, 31)


def clock():
    s = Screen()
    header(s, "CLK", "PPQN", beat=0)
    focus_value(s, "24", "")
    footer(s, 0, CLOCK_ITEMS, "BAR LEN 4")
    clock_locked_panel(s)
    return s


def clock_barlen7():
    """M5 follow-up C3: a bar of 7 beats on two rows of pips."""
    s = Screen()
    header(s, "CLK", "BAR LEN", beat=5, beats=7)
    focus_value(s, "7", "")
    footer(s, 1, CLOCK_ITEMS, "CLK OUT 1/4")
    clock_locked_panel(s)
    return s


def clock_delay():
    """C5: OUT DELAY AUTO follows the audio's latency; the footer shows the delay in use."""
    s = Screen()
    header(s, "CLK", "OUT DELAY", beat=3)
    focus_value(s, "AUTO", "")
    footer(s, 3, CLOCK_ITEMS, "= 4.2MS")
    clock_locked_panel(s)
    return s


def clock_downbeat():
    """C4: each detent moves beat 1 by a beat. The bar's beats as the lock counts them, the one playing
    filled, 1 under the beat that is now the downbeat."""
    s = Screen()
    header(s, "CLK", "DOWNBEAT", beat=1)
    focus_value(s, "+1", "BEAT")
    s.text(0, 26, "TURN MOVES BEAT 1", F4, right=77)
    panel(s)
    for b in range(4):
        x0 = 82 + b * 11
        s.rect(x0, 13, x0 + 8, 21, fill=(b == 2))
    s.text(82 + 1 * 11 + 3, 25, "1", F4)
    return s


def clock_int():
    """C1/C2: nothing patched, the internal tempo runs the grid and the pips."""
    s = Screen()
    header(s, "CLK", "INT BPM", beat=1)
    focus_value(s, "120.0", "BPM")
    footer(s, 4, CLOCK_ITEMS, "DOWNBEAT 0")
    panel(s)
    s.text(81, 12, "120.0", F6)
    s.text(81, 21, "INT TEMPO", F4)
    s.text(81, 26, "TAP ON SYNC", F4)
    return s


def home_top_row(s, tempo, label, beat):
    """HOME's top row: the tempo and where it comes from (BPM / INT / HLD, plan C1), the preset, pips."""
    for y in range(8):
        for x in range(W):
            s.set(x, y, False)
    s.text(0, 0, tempo, F6)
    s.text(31, 1, label, F4)
    s.text(48, 0, "1/16", F6, right=75)
    s.text(76, 1, "PUNCH*", F4, right=104)
    beat_pips(s, beat)


def home_int():
    s = home(glitch=False)
    home_top_row(s, "120.0", "INT", 1)
    return s


def notice_clock():
    """C6: the clock stopped; once a stop. Behind it, HOME's tempo reads HLD."""
    s = home(glitch=False)
    home_top_row(s, "128.0", "HLD", 2)
    s.rect(8, 10, 119, 25, fill=True)
    s.rect(9, 11, 118, 24, fill=False, on=False)
    s.text(64 - len("CLOCK STOPPED") * 3, 14, "CLOCK STOPPED", F6, on=False)
    return s


def cvout():
    s = Screen()
    header(s, "CV", "OUT 1 SRC", beat=3)
    focus_value(s, "GR LO", "")
    footer(s, 0, 18, "POL POS")
    panel(s)
    # six outs, bipolar bars around the middle
    vals = (2.3, 3.9, 1.0, 0.6, -2.0, 4.4)
    for i, v in enumerate(vals):
        x = 81 + i * 8
        n = round(v / 5 * 7)
        y0, y1 = sorted((19, 19 - n))
        s.rect(x, y0, x + 4, y1, fill=True)
        s.text(x, 26, str(i + 1), F4)
    s.hline(80, 127, 19, step=2)
    return s


def preset_list(s, rows, cur):
    """Three slot lines around the selected one; > marks the selection, * the loaded preset if edited."""
    for i, line in enumerate(rows):
        s.text(81, 12 + i * 7, (">" if i == cur else " ") + line, F4, right=W)


def preset_load():
    s = Screen()
    header(s, "PRE", "SLOT", beat=0)
    focus_value(s, "PUNCH", "")
    s.text(66, 13, "F3", F4, right=77)
    footer(s, 0, 3, "LOAD -")
    panel(s)
    preset_list(s, ["F2 GLUE", "F3 PUNCH", "F4 WARM"], 1)
    return s


def preset_save():
    s = Screen()
    header(s, "PRE", "SAVE", beat=0)
    focus_value(s, ">>", "")
    s.text(28, 13, "ONE MORE", F4)
    s.text(28, 19, "TURN: U3", F4)
    footer(s, 2, 3, "SLOT U3")
    panel(s)
    preset_list(s, ["U2 GLUE+", "U3 -", "U4 -"], 1)
    return s


def boot():
    """Power-up: the splash's last frame (tools/ux_splash.py has the whole animation)."""
    import ux_splash  # imports this module: here, not at the top
    return ux_splash.frame(int(ux_splash.END * ux_splash.FPS))


def message():
    s = home(glitch=False)
    s.rect(8, 10, 119, 25, fill=True)
    s.rect(9, 11, 118, 24, fill=False, on=False)
    s.text(16, 14, "REF 2 CAPTURED", F6, on=False)
    return s


def scope_edit():
    """Turning the right encoder on SCOPE: the header becomes the edit line for 2 s; the plot runs on."""
    s = scope("OVERLAY", head=False)
    s.text(0, 0, ">TILT", F4)
    s.text(24, 0, "4.5DB/OCT", F4)
    s.text(128 - s.width("7/11", F4), 0, "7/11", F4)  # VIEW, SLOT, FROM, CAPTURE, SOURCE, AVG TIME, TILT ...
    s.hline(0, 127, 6)  # solid rule: "editing", vs the plain header when not
    return s


def home_tempo():
    """HOME, BIG view: the two things to read from across a stage."""
    s = Screen()
    s.text(0, 0, "128", F11)
    s.text(34, 2, ".0", F6)
    s.text(34, 11, "BPM", F4)
    s.text(0, 21, "1/16", F7)
    beat_pips(s, 3)
    s.rect(60, 8, 127, 31, fill=True)
    s.text(63, 10, "ROLL", F11, on=False)
    s.text(63, 28 - 6, "", F4)
    return s


def eq_off():
    """EQ switched off (left click): tag outlined, response dotted; spectrum and target keep running."""
    return eq(1, "LOW GAIN", "+5.0", on=False)


def sat_curve(t, x, drive_db):
    """dsp::sat::StaticCurve: type t's curve for a slow input x (TRANSFORMER's low branch, TUBE at rest)."""
    k = 4.0
    g = 10 ** (drive_db / 20)
    lv = 10 ** (min(drive_db, 24.0) / 20)

    def S(v):
        return v / math.sqrt(1 + v * v)

    def inv_slope(b):
        return (1 + b * b) ** 1.5

    if t == "TAPE":
        return k / lv * S(g * x / k)
    if t == "TRANSFORMER":
        return k / (lv * 2.0) * (S(g * 2.0 * x / k + 0.3) - S(0.3)) * inv_slope(0.3)
    return k / lv * (S(g * x / k + 0.15) - S(0.15)) * inv_slope(0.15)


def c_line(s, x0, y0, x1, y1):
    """Canvas::Line: the mock's line, rounding as C does."""
    n = max(abs(x1 - x0), abs(y1 - y0), 1)
    for i in range(n + 1):
        s.set(lround(x0 + (x1 - x0) * i / n), lround(y0 + (y1 - y0) * i / n))


def sat_panel(t="TAPE"):
    """M3's SAT page as built: DRIVE 12 dB, the TYPE's curve in the panel (input across, output up)."""
    s = Screen()
    header(s, "SAT", "DRIVE")
    for xx in range(116, 121):  # no clock: the dash
        s.set(xx, 2)
    focus_value(s, "12", "dB")
    footer(s, 1, 4, "MIX 100%")
    panel(s)
    x0, x1, y0, y1 = 82, 126, 10, 31
    s.hline(x0, x1, (y0 + y1) // 2, step=3)
    s.vline((x0 + x1) // 2, y0, y1, step=3)
    prev = None
    for x in range(x0, x1 + 1):
        v = (x - x0) / (x1 - x0) * 2 - 1
        o = max(-1.0, min(1.0, sat_curve(t, v, 12.0)))
        y = lround((y0 + y1) / 2 - o * (y1 - y0) / 2)
        if prev:
            c_line(s, prev[0], prev[1], x, y)
        prev = (x, y)
    return s


def limit_panel():
    """M3's LIMIT page as built: the last 5 s of gain reduction, newest at the right, 0-12 dB over 20 rows."""
    s = Screen()
    header(s, "LIM", "CEILING")
    for xx in range(116, 121):
        s.set(xx, 2)
    focus_value(s, "-0.3", "dB")
    footer(s, 0, 6, "LIMIT 0DB")
    panel(s)
    for i in range(48):
        gr = 1.2 + 3.0 * math.sin(i * 0.55) ** 8 + (2.5 if i % 12 in (3, 4) else 0)
        n = lround(min(12, gr) / 12 * 19)
        s.vline(80 + i, 12, 12 + n)
    return s


def knobs_page():
    """KNOBS with all ten knobs (M6, G12): K7's BASE; 4 px a knob on a dotted track, the numbers in 4x6,
    the edited one underlined (inverted 4x6 is unreadable at 4 px). TILT's bar runs from the centre."""
    s = Screen()
    header(s, "KNB", "K7 SAT DRIVE", beat=1)
    focus_value(s, "12", "dB")
    footer(s, 6, 13, "WIDTH 100%")
    panel(s)
    pos = (0.66, 0.6, 0.35, 0.5, 0.7, 0.3, 0.55, 0.8, 0.65, 0.2)  # M7 knob map: panel order
    for k, (num, p) in enumerate(zip("12345678LR", pos)):
        x = 84 + k * 4
        s.vline(x + 1, 11, 22, step=2)
        top = 22 - lround(p * 11)
        if num in "3458":  # LOW, MID, HIGH, WIDTH: centred on their BASE
            s.rect(x, min(top, 17), x + 2, max(top, 17), fill=True)
        else:
            s.rect(x, top, x + 2, 22, fill=True)
        s.text(x, 24, num, F4)
        if k == 6:
            s.rect(x, 30, x + 2, 31, fill=True)
    return s


# ------------------------------------------------------------------------------------------- M6: glitch

GLITCH_ITEMS = 14  # TYPE, GRID, LENGTH, TRIGGER, QUANTISE, MIX MODE, SMOOTH, DECAY, FILTER, FILTER AMT,
# CRUSH, RANDOM, CHANCE, VARIATION (the block switch is not an item)
GLITCH_TYPES = ["REPEAT", "ROLL", "REVERSE", "STOP", "START", "PITCH", "SKIP", "GRAIN", "CHOP", "CRUSH"]


def glt_shape(s, t, decay=0.0, grid="1/16"):
    """Each type's repeat shape, as ui::Ui::GlitchShape draws it."""
    if t == "REPEAT":
        g = 2.0 ** (-2.0 * decay)
        h = 19.0
        for i in range(3):
            x = 81 + i * 16
            hi = lround(h)
            if hi > 0:
                s.rect(x, 31 - hi, x + 13, 31, fill=True)
            h = hi * g
    elif t == "ROLL":
        x, w, h = 81, 16, 20
        while x < 127 and w >= 1:
            s.rect(x, 31 - h, min(126, x + w - 2), 31, fill=True)
            x += w
            w = max(1, w // 2)
            h = max(3, int(h * 0.8))
    elif t == "REVERSE":
        for i in range(3):
            x0 = 81 + i * 16
            for k in range(14):
                top = 12 + lround(k / 13 * 19)
                if k % 2 == 0:
                    s.vline(x0 + k, top, 31)
                else:
                    s.set(x0 + k, top)
            s.vline(x0, 12, 31)
    elif t in ("STOP", "START"):
        s.hline(81, 126, 21, step=3)
        prev = None
        for x in range(81, 127):
            d = x - 81 if t == "STOP" else 126 - x
            amp = 9.0 * (1.0 - (d / 46.0) ** 3)
            y = lround(21.0 - amp * math.sin(2.2 * math.sqrt(d) * 1.6))
            if prev:
                cline(s, prev[0], prev[1], x, y)
            prev = (x, y)
    elif t == "PITCH":
        for i in range(3):
            x0, h, step = 81 + i * 16, 19 - i * 3, 2 + i
            for x in range(x0, x0 + 14, step):
                s.vline(x, 31 - h, 31)
            s.hline(x0, x0 + 13, 31 - h)
    elif t == "SKIP":
        for i, ch in enumerate("123234"):
            s.text(82 + i * 8, 13, ch, F4)
        s.hline(91, 102, 22)
        s.vline(102, 20, 22)
        cline(s, 91, 22, 93, 20)
        cline(s, 91, 22, 93, 24)
        s.text(82, 26, "BACK " + grid, F4)
    elif t == "GRAIN":
        for i, h in enumerate((7, 11, 9, 13, 10, 12, 8, 11, 9)):
            for k in range(9):
                s.set(81 + i * 5 + k, 31 - lround(h * math.sin(math.pi * k / 8.0)))
        s.hline(81, 126, 31)
    elif t == "CHOP":
        x = 81
        for i, w in enumerate((4, 2, 4, 6, 2, 2, 8, 4, 4, 2, 6)):
            if i % 2 == 0:
                s.rect(x, 13, min(126, x + w - 1), 31, fill=True)
            x += w
        s.hline(81, 126, 31)
    elif t == "CRUSH":
        py = None
        for x in range(81, 127):
            v = math.sin((x - 81) / 46.0 * 2.0 * math.pi * 1.5)
            q = lround(v * 3.0) / 3.0
            y = lround(21.0 - 9.0 * q)
            if py is not None and py != y:
                s.vline(x, min(py, y), max(py, y))
            s.set(x, y)
            py = y


def cline(s, x0, y0, x1, y1):
    """Canvas::Line: C rounding (lround), where Screen.line rounds half to even."""
    n = max(abs(x1 - x0), abs(y1 - y0), 1)
    for i in range(n + 1):
        s.set(lround(x0 + (x1 - x0) * i / n), lround(y0 + (y1 - y0) * i / n))


def glt_page(name, value, index, nxt, beat=1, glitch=False, on=True):
    s = Screen()
    if on:
        header(s, "GLT", name, beat=beat, glitch=glitch)
    else:
        s.rect(0, 0, 21, 9)
        s.text(2, 1, "GLT", F6)
        s.text(25, 1, name, F6, right=104)
        beat_pips(s, beat)
    focus_value(s, value, "")
    footer(s, index, GLITCH_ITEMS, nxt)
    panel(s)
    return s


def glt_type(t, decay=0.0):
    s = glt_page("TYPE", t, 0, "GRID 1/16")
    glt_shape(s, t, decay)
    return s


def glt_off():
    s = glt_page("TYPE", "ROLL", 0, "GRID 1/16", on=False)
    s.text(91, 15, "OFF", F7)
    return s


def glt_playing():
    """A ROLL playing: its repeat count over the shape, the 4x4 marker in the header."""
    s = glt_page("TYPE", "ROLL", 0, "GRID 1/16", beat=3, glitch=True)
    glt_shape(s, "ROLL")
    s.rect(126 - 8, 11, 127, 17, fill=True, on=False)
    s.text(127 - 8, 12, "x3", F4)
    return s


def glt_grid():
    s = glt_page("GRID", "1/16T", 1, "LENGTH 1 BEAT")
    for b in range(4):
        x0 = 81 + b * 12
        s.vline(x0, 12, 31)
        for k in range(1, 6):
            s.vline(x0 + lround(12 * k / 6), 27, 31)
    s.vline(127, 12, 31)
    return s


def glt_length():
    s = glt_page("LENGTH", "1 BEAT", 2, "TRIGGER MOMENT")
    s.text(82, 12, "4 X 1/16", F4)
    s.hline(81, 126, 19, step=2)
    for k in range(4):
        s.rect(82 + k * 11, 21, 82 + k * 11 + 9, 31, fill=True)
    return s


def glt_quantise():
    s = glt_page("QUANTISE", "BEAT", 4, "MIX MODE INSERT")
    s.text(82, 12, "WAIT FOR", F4)
    s.text(82, 19, "NEXT BEAT", F4)
    s.vline(82, 26, 31)
    s.hline(82, 126, 31)
    s.vline(126, 26, 31)
    for x in range(82, 101):
        s.vline(x, 28, 30)
    return s


def touch_head(s, tag, name, beat=1):
    x = s.inv_text(0, 0, tag, F6)
    s.text(x + 3, 1, name, F6, right=104)
    beat_pips(s, beat)


def touch_fill(s, pos, notch=False):
    s.rect(0, 28, 127, 31)
    x = 1 + lround(pos * 125)
    if x != 1:
        s.rect(1, 29, x, 30, fill=True)
    if notch:
        s.vline(63, 26, 27)


def touch_chance():
    s = Screen()
    touch_head(s, "K2", "CHANCE")
    focus_value(s, "35", "%")
    s.text(82, 13, "KNOB 35%", F4)
    s.text(82, 20, "EACH 1 BEAT", F4)
    touch_fill(s, 0.35)
    return s


def touch_type():
    """K1 scans the ten types and RANDOM: the bar cut into eleven, the type's cell filled."""
    s = Screen()
    touch_head(s, "K1", "TYPE")
    focus_value(s, "GRAIN", "")
    s.text(82, 13, "8 OF 11", F4)
    s.text(82, 20, "KNOB 66%", F4)
    s.rect(0, 28, 127, 31)
    cell = 127 / 11  # the ten types, then RANDOM (M7)
    for k in range(1, 11):
        s.vline(lround(k * cell), 28, 31)
    s.rect(lround(7 * cell) + 1, 29, lround(8 * cell) - 1, 30, fill=True)
    return s


def touch_variation():
    s = Screen()
    touch_head(s, "K2", "VARIATION")
    focus_value(s, "60", "%")
    s.text(82, 13, "KNOB 60%", F4)
    s.text(82, 20, "REPEAT LEN", F4)
    touch_fill(s, 0.6)
    return s


def touch_decay_pitch():
    """K5 past half way: DECAY held full, PITCH dropping; a notch at the middle (G7)."""
    s = Screen()
    touch_head(s, "K5", "PITCH")
    focus_value(s, "-5.0", "ST")
    s.text(82, 13, "KNOB 71%", F4)
    s.text(82, 20, "DECAY FULL", F4)
    touch_fill(s, 0.71, notch=True)
    return s


def touch_in():
    """Mini L (M7, TARGETS.md P9): IN in dB on its taper, -48 dB just above the bottom, unity at 80%."""
    s = Screen()
    touch_head(s, "ML", "IN")
    focus_value(s, "-18.5", "dB")
    s.text(82, 13, "KNOB 50%", F4)
    touch_fill(s, 0.5)
    return s


def home_glitch():
    s = home(glitch=False)
    s.rect(92, 8, 127, 31, fill=True)
    s.text(94, 10, "ROLL", F6, on=False)
    s.text(96, 20, "x3", F7, on=False)
    return s


def home_waiting():
    """A FREEZE press waiting for QUANTISE's line (G11): outlined, the type, WAIT, a bar filling to the line."""
    s = home(glitch=False)
    s.text(97, 11, "ROLL", F6)
    s.text(97, 20, "WAIT", F4)
    s.rect(95, 27, 124, 29)
    s.rect(96, 28, 96 + lround(0.45 * 27) - 1, 28, fill=True)
    return s


def home_big_glitch():
    s = Screen()
    s.text(0, 0, "128", F11)
    s.text(34, 2, ".0", F6)
    s.text(34, 11, "BPM", F4)
    s.text(0, 21, "1/16", F7)
    beat_pips(s, 3)
    s.rect(60, 8, 127, 31, fill=True)
    s.text(63, 10, "ROLL", F11, on=False)
    s.text(125 - 12, 23, "x3", F6, on=False)
    return s


def sat_off():
    """A panel page whose block is off: tag outlined, OFF in the panel; values still editable."""
    s = Screen()
    s.rect(0, 0, 21, 9)
    s.text(2, 1, "SAT", F6)
    s.text(25, 1, "DRIVE", F6, right=104)
    beat_pips(s, 3)
    focus_value(s, "12", "dB")
    footer(s, 1, 4, "MIX 100%")
    panel(s)
    s.text(91, 15, "OFF", F7)
    return s


def tabs_comp():
    """Turning the left encoder onto COMP (today's ring, 9 pages): the tab strip over COMP's header."""
    s = comp_all()
    tab_strip(s, RING_NOW, RING_NOW.index("CMP"))
    return s


SCREENS = [
    ("home", "HOME: tempo, grid, glitch; band and limiter GR; output; repeat count", home),
    ("home-bypass", "HOME with BYPASS on", lambda: home(bypass=True, glitch=False)),
    ("scope-overlay", "SCOPE, OVERLAY: the reference dithered, the live trace over it; band differences", scope),
    ("scope-diff", "SCOPE, DIFF: live minus the reference, +-RANGE/4", lambda: scope("DIFF")),
    ("scope-avg", "SCOPE, AVG: the long-term average over the reference", lambda: scope("AVG")),
    ("home-scope", "HOME, SCOPE MINI: band differences, the live spectrum at half height", home_scope),
    ("touch", "Knob touched: name, value, knob vs CV", touch),
    ("touch-knob", "Knob touched, M3: name, value, knob position (CV not told apart yet)", touch_knob),
    ("eq", "EQ: output spectrum vs target, EQ curve, band handles, crossover splits", eq),
    ("eq-low", "EQ: editing the low shelf's gain", lambda: eq(1, "LOW GAIN", "+5.0")),
    ("eq-plot", "EQ as built in M3 (no scope yet): response, handles, splits", eq_plot),
    ("eq-plot-off", "EQ as built in M3, switched off: the response dotted", lambda: eq_plot(on=False)),
    ("comp", "COMP: mid band threshold; GR and character per band", comp),
    ("comp-char", "COMP: low band CHARACTER set to OPTO", comp_char),
    ("comp-all", "COMP: BAND = ALL moves every band together", comp_all),
    ("sat", "SAT: drive (dB into the curve), transfer curve", sat),
    ("limit", "LIMIT: ceiling, GR history", limit),
    ("glitch", "GLITCH: type, repeat shape", glitch),
    ("clock", "CLOCK: PPQN, measured tempo and jitter", clock),
    ("clock-barlen7", "CLOCK: BAR LEN 7 on two rows of pips", clock_barlen7),
    ("clock-delay", "CLOCK: OUT DELAY AUTO, the latency in use", clock_delay),
    ("clock-downbeat", "CLOCK: DOWNBEAT +1, beat 1 moved a beat later", clock_downbeat),
    ("clock-int", "CLOCK with nothing patched: the internal tempo", clock_int),
    ("home-int", "HOME on the internal tempo: INT", home_int),
    ("notice-clock", "The clock stopped: a notice once; HLD", notice_clock),
    ("cvout", "CV OUTS: source for out 1, all six outs", cvout),
    ("preset-load", "PRESETS: factory slot F3 selected, LOAD next", preset_load),
    ("preset-save", "PRESETS: three-step save to user slot U3", preset_save),
    ("boot", "Power-up: the splash's last frame; the page you left follows", boot),
    ("message", "A notice over HOME", message),
    ("scope-edit", "SCOPE: editing a setting in the header", scope_edit),
    ("home-tempo", "HOME, BIG view: tempo, grid, glitch", home_tempo),
    ("eq-off", "EQ with the block switched off", eq_off),
    ("sat-off", "SAT with the block switched off", sat_off),
    ("sat-tape", "SAT as built in M3: TAPE's curve at 12 dB", lambda: sat_panel("TAPE")),
    ("sat-xfmr", "SAT as built in M3: TRANSFORMER's curve at 12 dB (asymmetric)", lambda: sat_panel("TRANSFORMER")),
    ("sat-tube", "SAT as built in M3: TUBE's curve at 12 dB", lambda: sat_panel("TUBE")),
    ("limit-hist", "LIMIT as built in M3: 5 s of gain reduction, 0-12 dB", limit_panel),
    ("knobs", "KNOBS with all ten knobs (M6): every knob's BASE; positions in the panel", knobs_page),
    ("glt-repeat", "GLITCH: REPEAT", lambda: glt_type("REPEAT")),
    ("glt-roll", "GLITCH: ROLL", lambda: glt_type("ROLL")),
    ("glt-reverse", "GLITCH: REVERSE", lambda: glt_type("REVERSE")),
    ("glt-stop", "GLITCH: STOP", lambda: glt_type("STOP")),
    ("glt-start", "GLITCH: START", lambda: glt_type("START")),
    ("glt-pitch", "GLITCH: PITCH", lambda: glt_type("PITCH")),
    ("glt-skip", "GLITCH: SKIP", lambda: glt_type("SKIP")),
    ("glt-grain", "GLITCH: GRAIN", lambda: glt_type("GRAIN")),
    ("glt-chop", "GLITCH: CHOP", lambda: glt_type("CHOP")),
    ("glt-crush", "GLITCH: CRUSH", lambda: glt_type("CRUSH")),
    ("glt-repeat-decay", "GLITCH: REPEAT, DECAY 30%", lambda: glt_type("REPEAT", 0.3)),
    ("glt-off", "GLITCH switched off", glt_off),
    ("glt-playing", "GLITCH while a ROLL plays", glt_playing),
    ("glt-grid", "GLITCH: GRID 1/16T", glt_grid),
    ("glt-length", "GLITCH: LENGTH 1 BEAT", glt_length),
    ("glt-quantise", "GLITCH: QUANTISE BEAT", glt_quantise),
    ("touch-type", "Touch view: K1 TYPE", touch_type),
    ("touch-variation", "Touch view: K2 VARIATION", touch_variation),
    ("touch-in", "Touch view: mini L, IN", touch_in),
    ("home-glitch", "HOME while a ROLL plays", home_glitch),
    ("home-waiting", "HOME: a press waiting for QUANTISE", home_waiting),
    ("home-big-glitch", "HOME, BIG view, a ROLL playing", home_big_glitch),
    ("tabs-comp", "Turning the left encoder: the ring in the header, a dot per page on row 9", tabs_comp),
]


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "docs", "ux")
    os.makedirs(out, exist_ok=True)
    imgs = []
    for name, caption, fn in SCREENS:
        img = fn().png(os.path.join(out, name + ".png"))
        imgs.append((caption, img))
    # contact sheet with captions
    cw, ch = imgs[0][1].size
    cols = 2
    rows = (len(imgs) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (cw + 20) + 20, rows * (ch + 34) + 20), (32, 34, 40))
    d = ImageDraw.Draw(sheet)
    for i, (cap, img) in enumerate(imgs):
        x = 20 + (i % cols) * (cw + 20)
        y = 20 + (i // cols) * (ch + 34)
        sheet.paste(img, (x, y))
        d.text((x, y + ch + 6), cap, fill=(200, 205, 215))
    sheet.save(os.path.join(out, "all.png"))
    print("wrote", len(imgs), "screens to", out)


if __name__ == "__main__":
    main()
