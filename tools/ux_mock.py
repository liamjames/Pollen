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

def beat_pips(s, beat, x=111):
    """Four 3x3 beat pips at the top right: the current beat filled, the rest outlined."""
    for b in range(4):
        x0 = x + b * 4
        s.rect(x0, 1, x0 + 2, 3, fill=(b == beat))
        if b != beat:
            s.set(x0 + 1, 2, False)


def header(s, tag, name, beat=0, glitch=False):
    """Edit-page header: inverted page tag, parameter name, beat pips (and a glitch marker)."""
    x = s.inv_text(0, 0, tag, F6)
    s.text(x + 3, 1, name, F6, right=104)
    if glitch:
        s.rect(105, 1, 108, 4, fill=True)
    beat_pips(s, beat)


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


# ------------------------------------------------------------------------------------------- screens

def home(bypass=False, glitch=True):
    s = Screen()
    s.text(0, 0, "128.0", F6)
    s.text(31, 1, "BPM", F4)
    s.text(48, 0, "1/16", F6)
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
    # output meters L and R (-36..0 dBFS over 22 px), 0 dBFS tick above
    for c, lvl in enumerate((-6.0, -7.5)):
        x = 79 + c * 5
        n = round((lvl + 36) / 36 * 21)
        s.rect(x, 31 - n, x + 3, 31, fill=True)
    s.hline(78, 88, 9, step=2)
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


def scope(mode="OVERLAY"):
    s = Screen()
    head = "R2 " + ("OVR" if mode == "OVERLAY" else mode[:4]) + "  L+1.5 M-0.5 H-2.0"
    s.text(0, 0, head, F4)
    y0, y1 = 7, 31  # plot rows
    hgt = y1 - y0 + 1

    def live(col):
        f = col / 127
        return (0.62 + 0.25 * math.exp(-((f - 0.18) / 0.10) ** 2) - 0.18 * f
                + 0.035 * math.sin(col * 0.31) + 0.02 * math.sin(col * 0.77))

    def ref(col):
        f = col / 127
        return 0.60 + 0.20 * math.exp(-((f - 0.2) / 0.12) ** 2) - 0.10 * f

    if mode == "OVERLAY":
        tops = [y1 - round(max(0, min(1, live(c))) * (hgt - 1)) for c in range(W)]
        for col in range(W):  # reference: 50% dither area
            rtop = y1 - round(ref(col) * (hgt - 1))
            for y in range(rtop, y1 + 1):
                if (col + y) % 2 == 0:
                    s.set(col, y)
        for col in range(W):  # live: solid line, cleared 1 px either side so it reads over the dither
            a, b = sorted((tops[col], tops[col - 1] if col else tops[col]))
            for y in range(a - 1, b + 2):
                if y0 <= y <= y1:
                    s.set(col, y, False)
        for col in range(W):
            a, b = sorted((tops[col], tops[col - 1] if col else tops[col]))
            s.vline(col, a, b)
    else:  # DIFF: live minus reference around the centre line, +-6 dB over the plot
        mid = (y0 + y1) // 2
        s.hline(0, W - 1, mid, step=4)
        for col in range(W):
            d = (live(col) - ref(col)) * 24  # pretend dB
            n = round(max(-6, min(6, d)) / 6 * (hgt // 2))
            s.vline(col, min(mid, mid - n), max(mid, mid - n))
        # crossover marks: the compressor's band edges
    for xo in (38, 86):
        s.vline(xo, y0, y0 + 1)
    return s


def touch():
    """A knob was turned: its name and value take over the screen for 1.2 s."""
    s = Screen()
    x = s.inv_text(0, 0, "K1", F6)
    s.text(x + 3, 1, "GRID", F6)
    s.text(80, 1, "+CV", F6)
    beat_pips(s, 1)
    s.text(0, 10, "1/16T", F11)
    s.text(64, 13, "KNOB 55%", F4)
    s.text(64, 20, "NOW  42%", F4)
    # knob travel: filled to the knob; the notch is where CV has taken it right now
    s.rect(0, 28, 127, 31)
    s.rect(1, 29, 70, 30, fill=True)
    s.vline(53, 26, 31)
    s.set(53, 29, False)
    s.set(53, 30, False)
    return s


def eq():
    s = Screen()
    header(s, "EQ", "LOW GAIN", beat=3)
    focus_value(s, "+3.5", "dB")
    footer(s, 1, 9, "FREQ 120HZ")
    panel(s)
    # response: low shelf +3.5 dB at 120 Hz, bell -2 dB at 2.5 kHz, high shelf +1.5 dB; +-12 dB over the panel
    x0, x1, yc = 80, 127, 20

    def mag(f):
        ls = 3.5 / (1 + (f / 120) ** 2)
        bell = -2.0 * math.exp(-(math.log2(f / 2500) / 0.8) ** 2)
        hs = 1.5 / (1 + (8000 / f) ** 2)
        return ls + bell + hs

    s.hline(x0, x1, yc, step=3)
    prev = None
    for x in range(x0, x1 + 1):
        f = 20 * (1000 ** ((x - x0) / (x1 - x0)))
        y = round(yc - mag(f) / 12 * 11)
        if prev:
            s.line(prev[0], prev[1], x, y)
        prev = (x, y)
    # the band being edited
    bx = x0 + round(math.log(120 / 20, 1000) * (x1 - x0))
    by = round(yc - mag(120) / 12 * 11)
    s.rect(bx - 1, by - 1, bx + 1, by + 1, fill=True)
    return s


def comp():
    s = Screen()
    header(s, "CMP", "MID FET", beat=0)
    focus_value(s, "-18", "dB")
    footer(s, 0, 7, "RATIO 4:1")
    panel(s)
    # three bands: gain reduction bars hanging from the top, selected band label inverted
    for i, (lab, gr) in enumerate((("L", 4), ("M", 7), ("H", 2))):
        x = 84 + i * 15
        s.text(x + 1, 26, lab, F4)
        if i == 1:
            s.rect(x - 1, 25, x + 7, 31)
        n = round(gr / 12 * 15)
        s.rect(x, 11, x + 6, 11 + n, fill=True)
        s.rect(x, 11, x + 6, 24)
    return s


def sat():
    s = Screen()
    header(s, "SAT", "TAPE DRIVE", beat=1)
    focus_value(s, "62", "%")
    footer(s, 0, 4, "MIX 100%")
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


def clock():
    s = Screen()
    header(s, "CLK", "PPQN", beat=0)
    focus_value(s, "24", "")
    footer(s, 2, 5, "QUANTISE ON")
    panel(s)
    s.text(81, 12, "128.0", F6)
    s.text(81, 21, "JIT 0.3MS", F4)
    # incoming pulses
    for i in range(12):
        s.vline(81 + i * 4, 28, 31)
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


def preset_save():
    s = Screen()
    header(s, "PRE", "SAVE", beat=0)
    focus_value(s, ">>", "")
    s.text(28, 13, "ONE MORE", F4)
    s.text(28, 19, "TURN: SAVE", F4)
    footer(s, 2, 4, "SLOT 3", )
    panel(s)
    s.text(82, 12, " 1 SET A", F4)
    s.text(82, 18, " 2 -", F4)
    s.text(82, 24, ">3 SET B", F4)
    return s


def message():
    s = home(glitch=False)
    s.rect(8, 10, 119, 25, fill=True)
    s.rect(9, 11, 118, 24, fill=False, on=False)
    s.text(16, 14, "REF 2 CAPTURED", F6, on=False)
    return s


def scope_edit():
    """Turning the right encoder on SCOPE: the header becomes the edit line for 2 s; the plot stays."""
    s = scope("OVERLAY")
    s.rect(0, 0, 127, 6, fill=True, on=False)
    s.text(0, 0, ">TILT", F4)
    s.text(24, 0, "4.5 DB/OCT", F4)
    s.text(112, 0, "4/10", F4)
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
    """A page whose block is off (left click): tag outlined, OFF in the panel; values still editable."""
    s = Screen()
    s.rect(0, 0, 15, 9)
    s.text(2, 1, "EQ", F6)
    s.text(19, 1, "LOW GAIN", F6, right=104)
    beat_pips(s, 3)
    focus_value(s, "+3.5", "dB")
    footer(s, 1, 9, "FREQ 120HZ")
    panel(s)
    s.text(91, 15, "OFF", F7)
    return s


SCREENS = [
    ("home", "HOME: tempo, grid, glitch; band and limiter GR; output; repeat count", home),
    ("home-bypass", "HOME with BYPASS on", lambda: home(bypass=True, glitch=False)),
    ("scope-overlay", "SCOPE, OVERLAY: live filled, reference dotted", lambda: scope("OVERLAY")),
    ("scope-diff", "SCOPE, DIFF: live minus reference", lambda: scope("DIFF")),
    ("touch", "Knob touched: name, value, knob vs CV", touch),
    ("eq", "EQ: focus value, footer, response curve", eq),
    ("comp", "COMP: mid band (FET) threshold, GR per band", comp),
    ("sat", "SAT: drive, transfer curve", sat),
    ("limit", "LIMIT: ceiling, GR history", limit),
    ("glitch", "GLITCH: type, repeat shape", glitch),
    ("clock", "CLOCK: PPQN, measured tempo and jitter", clock),
    ("cvout", "CV OUTS: source for out 1, all six outs", cvout),
    ("preset-save", "PRESETS: three-step save", preset_save),
    ("message", "A notice over HOME", message),
    ("scope-edit", "SCOPE: editing a setting in the header", scope_edit),
    ("home-tempo", "HOME, BIG view: tempo, grid, glitch", home_tempo),
    ("eq-off", "EQ with the block switched off", eq_off),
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
