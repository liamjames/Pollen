#!/usr/bin/env python3
"""Proposed screens for the target-first UX across the whole module (docs/plans/TARGETS.md), drawn with
ux_mock.py's pixel-accurate rules. Builds on tools/ux_match.py (the knob targets, MATCH.md).

Proposals to decide on, not the design reference yet. The data on the screens is illustrative.

    python3 tools/ux_targets.py [out_dir]        (default out_dir: docs/ux/plan/targets)

Needs Pillow and the libDaisy submodule (for the fonts), like ux_mock.py.
"""
import math
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ux_match as um  # noqa: E402
import ux_mock as ux  # noqa: E402
from ux_mock import F4, F6, W, Screen, beat_pips, focus_value, footer, header, panel  # noqa: E402

ROOT = ux.ROOT


def shift_badge(s, x=80, y1=8):
    """SHIFT while the left encoder is held: outlined 4x6 (inverted 4x6 is unreadable), before the pips."""
    s.rect(x, 0, x + 25, y1)
    s.text(x + 3, 2 if y1 == 8 else 1, "SHIFT", F4)


# ------------------------------------------------------------------------------------------- touch views

def touch_plain(tag, name, value, unit, line1, line2, pos, tgt=None, centred=False, shift=False, state="SET"):
    s = Screen()
    x = s.inv_text(0, 0, tag, F6)
    s.text(x + 3, 1, name, F6, right=78 if shift else 104)
    if shift:
        shift_badge(s)
    beat_pips(s, 1)
    focus_value(s, value, unit)
    s.text(82, 11 if line2 == "MATCH" else 12, line1, F4)
    if line2 == "MATCH":
        um.match_badge(s)
    elif line2:
        s.text(82, 19, line2, F4)
    um.touch_bar(s, pos, centred=centred)
    if tgt is not None:
        um.target_tick(s, tgt, state, now=pos)
    return s


def touch_low():
    """K3: LOW, the low shelf, centred on its BASE, the target below it."""
    return touch_plain("K3", "LOW", "+3.0", "dB", "P3 -1.5DB", "DOWN 4.5DB", 0.5 + 3.0 / 36, 0.5 - 1.5 / 36,
                       centred=True)


def touch_mid():
    """K4: MID, the bell's gain at MID FREQ, centred on its BASE."""
    return touch_plain("K4", "MID", "-2.0", "dB", "P3 +1.0DB", "UP 3.0DB", 0.5 - 2.0 / 36, 0.5 + 1.0 / 36, centred=True)


def touch_high():
    """K5: HIGH, the high shelf, centred on its BASE, on target."""
    return touch_plain("K5", "HIGH", "+3.0", "dB", "P3 +3.2DB", "MATCH", 0.5 + 3.0 / 36, 0.5 + 3.2 / 36, centred=True)


def touch_in():
    """Mini L: IN, the input level. Fully left silent, fully right +12 dB; the target is the level the
    presets expect (what SET LEVEL would have set)."""
    return touch_plain("ML", "IN", "+4.5", "dB", "TGT +6.0DB", "UP 1.5DB", 0.885, 0.905)


def touch_variation():
    """K2: VARIATION, what it does depends on the type playing (or chosen)."""
    return touch_plain("K2", "VARIATION", "60", "%", "KNOB 60%", "ROLL FASTER", 0.6)


def touch_var_stop():
    """K2 on STOP: how long the tape takes to stop, in musical time from the press."""
    return touch_plain("K2", "STOP TIME", "1 BAR", "", "STOP", "THEN SILENT", 0.62)


def touch_var_pitch():
    """K2 on PITCH: centred; left falls, right rises, a step per repeat."""
    return touch_plain("K2", "PITCH STEP", "-3", "ST", "PITCH", "EACH REPEAT", 0.375, centred=True)


def touch_type_rand():
    """K1 TYPE: eleven cells, the last RANDOM (a type drawn at each press)."""
    s = Screen()
    x = s.inv_text(0, 0, "K1", F6)
    s.text(x + 3, 1, "TYPE", F6, right=104)
    beat_pips(s, 1)
    focus_value(s, "RANDOM", "")
    s.text(82, 12, "11 OF 11", F4)
    s.text(82, 19, "EACH PRESS", F4)
    s.rect(0, 28, 127, 31)
    for k in range(1, 11):
        s.vline(round(k * 127 / 11), 28, 31)
    s.rect(round(10 * 127 / 11) + 1, 29, 126, 30, fill=True)
    return s


def clock_quant():
    """CLOCK takes the two glitch timings left once the GLITCH page goes: QUANTISE and GRID's BASE."""
    s = Screen()
    header(s, "CLK", "GLITCH QUANT", beat=1)
    focus_value(s, "BEAT", "")
    footer(s, 3, 5, "GRID 1/16")
    panel(s)
    s.text(82, 12, "128.0 BPM", F4)
    s.text(82, 19, "PRESS WAITS", F4)
    s.text(82, 25, "FOR A BEAT", F4)
    return s


def touch_shift_tilt():
    """SHIFT + K5: TILT, with its target."""
    return touch_plain("K5", "TILT", "-1.0", "dB", "P3 +0.5DB", "UP 1.5DB", 0.5 - 1.0 / 24, 0.5 + 0.5 / 24,
                       centred=True, shift=True)


def touch_shift_grid():
    """Holding the left encoder, K1 moves GRID (glitch): the bar cut at the grid values, no target."""
    s = Screen()
    x = s.inv_text(0, 0, "K1", F6)
    s.text(x + 3, 1, "GRID", F6, right=78)
    shift_badge(s)
    beat_pips(s, 1)
    focus_value(s, "1/16T", "")
    s.text(82, 12, "5 OF 9", F4)
    s.rect(0, 28, 127, 31)
    for k in range(1, 9):
        s.vline(round(k * 127 / 9), 28, 31)
    a, b = round(4 * 127 / 9) + 1, round(5 * 127 / 9) - 1
    s.rect(a, 29, b, 30, fill=True)
    return s


def touch_width():
    """K8: WIDTH (side against mid), with a target from the reference's side energy, and CV."""
    return touch_plain("K8", "WIDTH", "110", "%", "P3 95%", "DOWN 15%", 0.55, 0.475)


def touch_limit_mini():
    """Mini R: LIMIT (drive into the limiter), with its crest target. OUTPUT no longer needs a knob."""
    return touch_plain("MR", "LIMIT", "9.0", "dB", "P3 13.5DB", "UP 4.5DB", 0.30, 0.45)


# ------------------------------------------------------------------------------------------- HOME

def match_cell(s, x, y, label, off, value):
    """Half-width MATCH row: label, a centre-zero bar (13 px each side), the distance."""
    s.text(x, y, label, F4)
    x0, xc, x1 = x + 13, x + 26, x + 39
    s.vline(xc, y, y + 4)
    for xx in range(x0, x1 + 1, 4):
        s.set(xx, y + 2)
    if value == "OK":
        s.rect(xc - 2, y, xc + 2, y + 4)
    elif value != "--":
        n = round(max(-1, min(1, off)) * (x1 - xc))
        a, b = sorted((xc, xc + n))
        s.rect(a, y + 1, b, y + 3, fill=True)
    s.text(x + 42, y, value, F4, right=x + 59)


def home_match8():
    """HOME's MATCH view with every target: tone on the left, dynamics and space on the right. The bar is
    how far the target is in knob travel, filled the way to turn."""
    s = Screen()
    um.home_top(s)
    left = [("LOW", -0.3, "-4.5"), ("MID", 0.0, "OK"), ("HI", 0.12, "+2.0"), ("TLT", 0.0, "OK")]
    right = [("CMP", 0.2, "+4.0"), ("BAL", -0.1, "-1.5"), ("LIM", 0.3, "+4.5"), ("WID", -0.15, "-15")]
    for i, (a, b) in enumerate(zip(left, right)):
        y = 8 + i * 6
        match_cell(s, 0, y, *a)
        match_cell(s, 64, y, *b)
    return s


def home_shift():
    """HOME while the left encoder is held: SHIFT in place of the preset name, so the layer is never a guess."""
    s = ux.home()
    s.rect(76, 0, 104, 7, fill=True, on=False)
    shift_badge(s, 78, y1=7)
    return s


# ------------------------------------------------------------------------------------------- pages

def tone_page():
    """TONE (was EQ) with DETAIL off: only the frequencies are items (gains are the knobs'). The dotted
    curve is what the targets would make: the gap between it and the solid one is what LOW / MID / HIGH /
    TILT are asking for."""
    s = Screen()
    x = s.inv_text(0, 0, "EQ", F6)
    s.text(x + 3, 1, "MID FREQ", F6, right=104)
    vx = 104 - s.width("1.0K") - 1
    s.inv_text(vx - 1, 0, "1.0K", F6)
    beat_pips(s, 3)
    y0, y1 = 10, 31
    hgt = y1 - y0 + 1
    yc = (y0 + y1) // 2
    for col in range(W):
        top = y1 - round(max(0, min(1, ux.spectrum(col))) * (hgt - 1))
        for y in range(top, y1 + 1):
            if (col + 2 * y) % 4 == 0:
                s.set(col, y)
    for xo in ux.XOVERS:
        for y in range(y0, y1 + 1, 3):
            s.set(ux.col_of(xo), y)

    def resp(f, low, bell, high):
        h = ux.an_low_shelf(f, 120, low) * ux.an_peak(f, 1000, bell, 0.8) * ux.an_high_shelf(f, 10000, high)
        return 20 * math.log10(abs(h))

    def pts_of(low, bell, high):
        return [round(yc - resp(20 * 1000 ** (c / 127), low, bell, high) / 12 * (hgt // 2 - 1)) for c in range(W)]

    tgt = pts_of(-2.0, 2.0, 9.0)
    for c in range(W):  # the targets' curve: dotted, with a cleared halo so it reads over the spectrum
        for y in (tgt[c] - 1, tgt[c], tgt[c] + 1):
            if y0 <= y <= y1:
                s.set(c, y, False)
        if c % 2 == 0 and y0 <= tgt[c] <= y1:
            s.set(c, tgt[c])
    ux.item_corner(s, 2, 5)
    pts = pts_of(6.0, -2.0, 2.0)
    for c in range(W):
        a, b = sorted((pts[c], pts[c - 1] if c else pts[c]))
        for y in range(a - 1, b + 2):
            if y0 <= y <= y1:
                s.set(c, y, False)
    for c in range(W):
        a, b = sorted((pts[c], pts[c - 1] if c else pts[c]))
        s.vline(c, max(y0, a), min(y1, b))
    for i, hz in enumerate((120, 1000, 10000)):
        c = ux.col_of(hz)
        hy = min(max(pts[c], y0 + 1), y1 - 1)
        s.rect(c - 2, hy - 2, c + 2, hy + 2, fill=True, on=False)
        if i == 1:
            s.rect(c - 1, hy - 1, c + 1, hy + 1, fill=True)
            for y in range(hy + 3, y1 + 1, 2):
                s.set(c, y)
        else:
            s.rect(c - 1, hy - 1, c + 1, hy + 1)
    return s


def comp_creative():
    """COMP with DETAIL off: BAND, CHARACTER, RATIO, ATTACK, RELEASE, STEREO (6 items, was 14)."""
    s = Screen()
    header(s, "CMP", "MD ATTACK", beat=0)
    focus_value(s, "10", "MS")
    footer(s, 3, 6, "RELEASE 120MS")
    panel(s)
    ux.comp_panel(s, sel=1)
    return s


def preset_take():
    """PRESETS: TAKE says what LOAD brings: ALL (sound and target), SOUND, or TARGET."""
    s = Screen()
    header(s, "PRE", "TAKE", beat=0)
    focus_value(s, "TARGET", "")
    footer(s, 1, 4, "LOAD F3 TARGET -")
    panel(s)
    ux.preset_list(s, ["F2 GLUE", "F3 PUNCH", "F4 WARM"], 1)
    return s


def match_target():
    """MATCH (was SCOPE): TARGET shows whose target is in use; capturing replaces it (the preset shows *)."""
    s = um.scope_base("DIFF")
    um.edit_line(s, ">TARGET P3 PUNCH*  IN 10S", "1/4")
    s.hline(0, 127, 6)
    return s


def sat_on_item():
    """Block on/off is each block page's first item now (the left press is SHIFT): SAT, ON."""
    s = ux.sat_panel("TAPE")
    s.rect(0, 0, 77, 31, fill=True, on=False)
    s.rect(78, 0, 127, 9, fill=True, on=False)
    header(s, "SAT", "SAT", beat=0)
    focus_value(s, "ON", "")
    footer(s, 0, 3, "TYPE TAPE")
    return s


def system_detail():
    """SYSTEM -> DETAIL: OFF shows each page's creative settings only; ON shows every setting, as today."""
    s = Screen()
    header(s, "SYS", "DETAIL", beat=0)
    focus_value(s, "OFF", "")
    s.text(40, 13, "CREATIVE", F4, right=77)
    s.text(40, 19, "ONLY", F4, right=77)
    footer(s, 1, 11, "GATE -70DB")
    panel(s)
    s.text(82, 12, "CPU 58%", F4)
    s.text(82, 19, "PEAK 65%", F4)
    return s


SCREENS = [
    ("touch-in", "Mini L: IN (silent to +12 dB), with the level target", touch_in),
    ("touch-type-rand", "K1: TYPE, with RANDOM as the last position", touch_type_rand),
    ("touch-var-stop", "K2 on STOP: the stop time (held: stays stopped)", touch_var_stop),
    ("touch-var-pitch", "K2 on PITCH: centred, down or up a step per repeat", touch_var_pitch),
    ("clock-quant", "CLOCK: GLITCH QUANT and GRID (the GLITCH page is gone)", clock_quant),
    ("touch-low", "K3: LOW shelf, with its target", touch_low),
    ("touch-mid", "K4: MID (bell gain), with its target", touch_mid),
    ("touch-high", "K5: HIGH shelf, on target", touch_high),
    ("touch-shift-tilt", "SHIFT + K5: TILT, with its target", touch_shift_tilt),
    ("touch-width", "K8: WIDTH (new), with its target", touch_width),
    ("touch-limit-mr", "Mini R: LIMIT, with its target", touch_limit_mini),
    ("touch-shift-grid", "SHIFT + K1: GLITCH GRID (no target)", touch_shift_grid),
    ("home-shift", "HOME while the left encoder is held: SHIFT", home_shift),
    ("home-match8", "HOME, MATCH view: all eight targets", home_match8),
    ("tone", "TONE (EQ), DETAIL off: frequencies only; dotted = the targets' curve", tone_page),
    ("comp-creative", "COMP, DETAIL off: 6 creative items", comp_creative),
    ("preset-take", "PRESETS: TAKE (ALL / SOUND / TARGET)", preset_take),
    ("match-target", "MATCH page: the target in use", match_target),
    ("sat-on", "SAT: block on/off as the first item", sat_on_item),
    ("system-detail", "SYSTEM: DETAIL (OFF = creative settings only)", system_detail),
]


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "docs", "ux", "plan", "targets")
    os.makedirs(out, exist_ok=True)
    imgs = []
    for name, caption, fn in SCREENS:
        imgs.append((caption, fn().png(os.path.join(out, name + ".png"))))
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
    sheet.save(os.path.join(out, "all-targets.png"))
    print("wrote", len(imgs), "screens to", out)


if __name__ == "__main__":
    main()
