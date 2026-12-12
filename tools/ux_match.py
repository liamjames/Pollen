#!/usr/bin/env python3
"""Proposed screens for the reference MATCH rework (docs/plans/MATCH.md), drawn with ux_mock.py's
pixel-accurate rules (libDaisy's fonts, the same layout rules as the firmware).

These are proposals to decide on, not the design reference yet: once agreed they move into
tools/ux_mock.py and then into ui/. The data on the screens is illustrative.

    python3 tools/ux_match.py [out_dir]        (default out_dir: docs/ux/plan/match)

Needs Pillow and the libDaisy submodule (for the fonts), like ux_mock.py.
"""
import math
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ux_mock as ux  # noqa: E402
from ux_mock import F4, F6, F11, W, Screen, beat_pips, focus_value  # noqa: E402

ROOT = ux.ROOT


# ------------------------------------------------------------------------------------------- touch view

def touch_head(s, tag, name, beat=1):
    x = s.inv_text(0, 0, tag, F6)
    s.text(x + 3, 1, name, F6, right=104)
    beat_pips(s, beat)


def bar_x(pos):
    return 1 + round(max(0.0, min(1.0, pos)) * 125)


def touch_bar(s, pos, centred=False):
    """The touch view's bar: filled to the knob (from the centre for a centred knob)."""
    s.rect(0, 28, 127, 31)
    x = bar_x(pos)
    if centred:
        a, b = sorted((63, x))
        s.rect(a, 29, b, 30, fill=True)
        s.vline(63, 27, 27)
    elif x > 1:
        s.rect(1, 29, x, 30, fill=True)


def target_tick(s, pos, state="SET", now=None):
    """The reference's target on the knob's travel: a caret over the bar and a tick through it, with a
    1 px cleared halo so it reads over the fill. HOLLOW while the target is still being measured;
    LEFT / RIGHT when the target is past the knob's travel (an arrow at that end)."""
    if state in ("LEFT", "RIGHT"):
        x = 3 if state == "LEFT" else 124
        d = -1 if state == "LEFT" else 1
        for i in range(3):  # an arrowhead pointing off the end of the bar
            s.vline(x + d * i, 25 + i, 31 - i)
            s.set(x + d * i - d, 25 + i, False) if i else None
        return
    x = bar_x(pos)
    if now is not None and state != "HOLLOW":  # the distance still to go: 50% dither between knob and target
        a, b = sorted((bar_x(now), x))
        for xx in range(a + 1, b):
            for y in (29, 30):
                s.set(xx, y, (xx + y) % 2 == 0)
    # a tick through the bar with a 1 px cleared halo, and a 3 px cap on row 26 (rows 26-27 sit under the
    # big value's glyphs and the unit, which end at row 25, so the cap never touches them)
    for y in range(26, 32):
        s.set(x - 1, y, False)
        s.set(x + 1, y, False)
    if state == "HOLLOW":
        for y in (26, 28, 30):
            s.set(x, y)
        for y in (27, 29, 31):
            s.set(x, y, False)
    else:
        s.vline(x, 26, 31)
        s.set(x - 1, 26)
        s.set(x + 1, 26)
    s.rect(0, 28, 0, 31)  # keep the frame's ends
    s.rect(127, 28, 127, 31)


def match_badge(s):
    """On target: MATCH, inverse 6x8 (steady, never blinking)."""
    s.inv_text(82, 18, "MATCH", F6)


def touch_limit():
    s = Screen()
    touch_head(s, "K8", "LIMIT")
    focus_value(s, "9.0", "dB")
    s.text(82, 12, "R2 13.5DB", F4)
    s.text(82, 19, "UP 4.5DB", F4)
    touch_bar(s, 0.30)
    target_tick(s, 0.45, now=0.30)
    return s


def touch_tilt_match():
    s = Screen()
    touch_head(s, "ML", "TILT")
    focus_value(s, "-1.5", "dB")
    s.text(82, 11, "R2 -1.4DB", F4)
    match_badge(s)
    touch_bar(s, 0.4375, centred=True)
    target_tick(s, 0.4417)
    return s


def touch_low():
    """K1 as LOW (the proposed remap): centred on its BASE, the target to the left."""
    s = Screen()
    touch_head(s, "K1", "LOW")
    focus_value(s, "+3.0", "dB")
    s.text(82, 12, "R2 -1.5DB", F4)
    s.text(82, 19, "DOWN 4.5DB", F4)
    touch_bar(s, 0.60, centred=True)
    target_tick(s, 0.45, now=0.60)
    return s


def touch_under_base():
    """The target is below what the knob can reach (the BASE is already past it)."""
    s = Screen()
    touch_head(s, "K8", "LIMIT")
    focus_value(s, "11.0", "dB")
    s.text(82, 12, "R2 5.0DB", F4)
    s.text(82, 19, "BASE -6.0DB", F4)
    touch_bar(s, 0.10)
    target_tick(s, 0.0, "LEFT")
    return s


def touch_measuring():
    """Not enough programme measured since the last change: the old target, hollow."""
    s = Screen()
    touch_head(s, "K6", "COMP")
    focus_value(s, "14.0", "dB")
    s.text(82, 12, "R2 18.0DB", F4)
    s.text(82, 19, "MEASURING", F4)
    touch_bar(s, 14 / 36)
    target_tick(s, 18 / 36, "HOLLOW")
    return s


def touch_sat_none():
    """A knob the reference can't predict keeps today's touch view."""
    s = Screen()
    touch_head(s, "K7", "SAT DRIVE")
    focus_value(s, "26.4", "dB")
    s.text(82, 12, "KNOB 55%", F4)
    s.text(82, 19, "NO TARGET", F4)
    touch_bar(s, 0.55)
    return s


# ------------------------------------------------------------------------------------------- HOME MATCH

def home_top(s, beat=2):
    s.text(0, 0, "128.0", F6)
    s.text(31, 1, "BPM", F4)
    s.text(48, 0, "1/16", F6, right=75)
    s.text(76, 1, "PUNCH*", F4, right=104)
    beat_pips(s, beat)


def match_row(s, y, label, off, value):
    """One knob: label, a centre-zero bar of how far (in knob travel) its target is from where it sits,
    filled from the centre the way to turn, and the distance in the parameter's units (or OK)."""
    s.text(0, y, label, F4)
    x0, x1, xc = 14, 100, 57
    s.vline(xc, y, y + 4)
    for x in range(x0, x1 + 1, 4):
        s.set(x, y + 2)
    if value == "OK":
        s.rect(xc - 2, y, xc + 2, y + 4)
    elif value == "--":
        pass
    else:
        n = round(max(-1, min(1, off)) * (x1 - xc))
        a, b = sorted((xc, xc + n))
        s.rect(a, y + 1, b, y + 3, fill=True)
        tip = xc + n + (1 if n > 0 else -1)
        s.vline(tip, y + 2, y + 2)
    s.text(104, y, value, F4)


def home_match():
    s = Screen()
    home_top(s)
    match_row(s, 8, "LOW", -0.15, "-4.5")
    match_row(s, 14, "TLT", 0.0, "OK")
    match_row(s, 20, "CMP", 0.11, "+4.0")
    match_row(s, 26, "LIM", 0.15, "+4.5")
    return s


# ------------------------------------------------------------------------------------------- SCOPE

def scope_base(view="OVERLAY"):
    s = ux.scope(view, head=False)
    for x in range(W):
        for y in range(0, 7):
            s.set(x, y, False)
    return s


def edit_line(s, text, right_text):
    s.text(0, 0, text, F4)
    s.text(W - s.width(right_text, F4), 0, right_text, F4)


def scope_capture():
    """A take in progress: 10 s from IN into R2. The rule under the edit line fills as it records
    (solid = done, dotted = still to go); the plot shows what is being recorded."""
    s = scope_base("OVERLAY")
    edit_line(s, ">CAPTURE IN>R2", "4S")
    done = round(0.6 * 127)
    s.hline(0, done, 6)
    s.hline(done + 2, 127, 6, step=2)
    return s


def scope_ref():
    """REF is SCOPE's first item: the four slots, then the built-in curves. The edit line shows what the
    slot holds (where it came from, how long a take)."""
    s = scope_base("DIFF")
    edit_line(s, ">REF R2  IN 10S", "1/9")
    s.hline(0, 127, 6)
    return s


def scope_rest():
    """At rest: slot, view, the band differences and the crest (peak to loudness) difference."""
    s = scope_base("DIFF")
    s.text(0, 0, "R2 DIFF L+1.5 M-0.5 H-2.0 PK+2.1", F4)
    return s


def scope_match():
    """MATCH, three turns: sets the BASEs (LOW, BELL, HIGH, TILT, COMP, LIMIT) so every targeted knob,
    where it sits now, lands on its target."""
    s = scope_base("DIFF")
    edit_line(s, ">MATCH R2  >>", "3/9")
    s.hline(0, 127, 6)
    return s


# ------------------------------------------------------------------------------------------- notices

def notice(text):
    s = home_match()
    w = s.width(text, F6) + 6
    x0 = (W - w) // 2
    s.rect(x0 - 1, 9, x0 + w, 22, fill=True, on=False)
    s.rect(x0, 10, x0 + w - 1, 21, fill=True)
    s.text(x0 + 3, 12, text, F6, on=False)
    return s


SCREENS = [
    ("touch-limit", "Touch view: K8 LIMIT with the reference's target (turn up 4.5 dB)", touch_limit),
    ("touch-tilt-match", "Touch view: TILT on target (MATCH)", touch_tilt_match),
    ("touch-low", "Touch view: K1 as LOW (proposed remap), target 4.5 dB down", touch_low),
    ("touch-under-base", "Touch view: target below the knob's reach (lower the BASE)", touch_under_base),
    ("touch-measuring", "Touch view: target still being measured (hollow)", touch_measuring),
    ("touch-sat", "Touch view: SAT has no target (unchanged)", touch_sat_none),
    ("home-match", "HOME, MATCH view: which knob to move, and which way", home_match),
    ("scope-capture", "SCOPE: a 10 s take from IN into R2, 4 s to go", scope_capture),
    ("scope-ref", "SCOPE: REF, the first item", scope_ref),
    ("scope-rest", "SCOPE at rest: band and peak differences", scope_rest),
    ("scope-match", "SCOPE: MATCH (three turns)", scope_match),
    ("notice-captured", "Notice after a take", lambda: notice("R2 CAPTURED")),
]


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "docs", "ux", "plan", "match")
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
    sheet.save(os.path.join(out, "all-match.png"))
    print("wrote", len(imgs), "screens to", out)


if __name__ == "__main__":
    main()
