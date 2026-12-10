#!/usr/bin/env python3
"""Proposed screens for the milestones still to build (M5-M8), drawn with ux_mock.py's pixel-accurate rules.

These are proposals to decide on, not the design reference yet: once a page is agreed it moves into
tools/ux_mock.py (and then into ui/). Plans and the decisions behind each screen: docs/plans/.

    python3 tools/ux_plan.py [out_dir]        (default out_dir: docs/ux/plan)

Needs Pillow and the libDaisy submodule (for the fonts), like ux_mock.py. The data on the screens is
illustrative.
"""
import math
import os
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ux_mock as ux  # noqa: E402
from ux_mock import F4, F6, F7, F11, W, Screen, beat_pips, focus_value, footer, panel  # noqa: E402

ROOT = ux.ROOT


# ------------------------------------------------------------------------------------------- shared parts

def no_clock_dash(s):
    for xx in range(116, 121):
        s.set(xx, 2)


def pips(s, beats=4, beat=0, state="LOCKED"):
    """Beat pips. Up to 4 beats on one row (y 1-3); 5-8 beats on two rows (y 1-3 and 5-7), as proposed for
    BAR LEN over 4. LOCKING: all outlined. HOLD: the pips stop, the beat they stopped on stays filled."""
    for b in range(beats):
        row, col = divmod(b, 4)
        x0, y0 = 111 + col * 4, 1 + row * 4
        filled = state != "LOCKING" and b == beat
        s.rect(x0, y0, x0 + 2, y0 + 2, fill=filled)
        if not filled:
            s.set(x0 + 1, y0 + 1, False)


def header(s, tag, name, beat=0, glitch=False, beats=4, state="LOCKED", learn=False, outlined=False):
    """ux_mock's header, plus the proposed states: two rows of pips, LRN while MIDI learn waits."""
    if outlined:
        s.rect(0, 0, len(tag) * 6 + 3, 9)
        x = s.text(2, 1, tag, F6) + 1
    else:
        x = s.inv_text(0, 0, tag, F6)
    right = 104
    if learn:
        # LRN in 4x6 inside an outline (inverted 4x6 is unreadable), between the name and the pips
        s.rect(88, 0, 102, 8)
        s.text(90, 2, "LRN", F4)
        right = 86
    s.text(x + 3, 1, name, F6, right=right)
    if glitch:
        s.rect(105, 1, 108, 4, fill=True)
    if state == "NONE":
        no_clock_dash(s)
    else:
        pips(s, beats, beat, state)


def panel_text(s, y, txt, font=F4, x=82):
    return s.text(x, y, txt, font, right=W)


def touch_frame(s, tag, name, beat=1):
    x = s.inv_text(0, 0, tag, F6)
    s.text(x + 3, 1, name, F6, right=104)
    beat_pips(s, beat)


def touch_bar(s, frac, notch_mid=False):
    s.rect(0, 28, 127, 31)
    n = round(frac * 126)
    if n > 1:
        s.rect(1, 29, n, 30, fill=True)
    if notch_mid:
        s.vline(63, 26, 31)
        s.set(63, 29, not (n >= 63))
        s.set(63, 30, not (n >= 63))


def notice(s, txt):
    s.rect(8, 10, 119, 25, fill=True)
    s.rect(9, 11, 118, 24, fill=False, on=False)
    x = 64 - len(txt) * 3
    s.text(x, 14, txt, F6, on=False)
    return s


def pulses(s, y0, y1, xs, x_lo=80, x_hi=127):
    for x in xs:
        if x_lo <= x <= x_hi:
            s.vline(x, y0, y1)


def home_top(s, tempo="128.0", label="BPM", grid="1/16", preset="PUNCH*", beat=2, beats=4, state="LOCKED"):
    """Redraw HOME's top row (rows 0-7) with a proposed clock label: BPM (an external clock, locked),
    INT (the internal tempo: nothing patched), HLD (the clock stopped; the grid holds its tempo)."""
    for y in range(0, 8):
        for x in range(W):
            s.set(x, y, False)
    s.text(0, 0, tempo, F6)
    s.text(31, 1, label, F4)
    s.text(48, 0, grid, F6)
    s.text(76, 1, preset, F4, right=104 if beats <= 4 else 104)
    if state == "NONE":
        no_clock_dash(s)
    else:
        pips(s, beats, beat, state)


# ------------------------------------------------------------------------------------------- M5: clock

CLOCK_ITEMS = 8  # SOURCE (M7), PPQN, BAR LEN, INT BPM, DOWNBEAT, CLK OUT, OUT WIDTH, OUT DELAY


def clock_panel(s, tempo="128.0", status="JIT 0.3MS", pulse_step=4, beat_every=4, offset=1):
    panel(s)
    x = s.text(82, 12, tempo, F6)
    s.text(x + 1, 13, "BPM", F4)
    panel_text(s, 20, status)
    xs = list(range(81 + offset, 128, pulse_step))
    for i, px in enumerate(xs):
        s.vline(px, 30 - (2 if i % beat_every == 0 else 0), 31)


def clock_locked():
    s = Screen()
    header(s, "CLK", "PPQN", beat=0)
    focus_value(s, "24", "PPQN")
    footer(s, 1, CLOCK_ITEMS, "BAR LEN 4")
    clock_panel(s, status="JIT 0.3MS", pulse_step=2, beat_every=6)
    return s


def clock_locking():
    s = Screen()
    header(s, "CLK", "PPQN", state="LOCKING")
    focus_value(s, "4", "PPQN")
    footer(s, 1, CLOCK_ITEMS, "BAR LEN 4")
    clock_panel(s, tempo="126.8", status="LOCKING 3/4", pulse_step=4, beat_every=4)
    return s


def clock_hold():
    s = Screen()
    header(s, "CLK", "PPQN", beat=2, state="HOLD")
    focus_value(s, "4", "PPQN")
    footer(s, 1, CLOCK_ITEMS, "BAR LEN 4")
    panel(s)
    x = s.text(82, 12, "128.0", F6)
    s.text(x + 1, 13, "BPM", F4)
    panel_text(s, 20, "HOLD 12S")
    pulses(s, 28, 31, [82, 86, 90, 94, 98])
    s.hline(100, 127, 31, step=2)  # nothing arriving: a dotted line where the pulses stopped
    return s


def clock_int():
    s = Screen()
    header(s, "CLK", "INT BPM", beat=1)
    focus_value(s, "120.0", "BPM")
    footer(s, 3, CLOCK_ITEMS, "DOWNBEAT")
    panel(s)
    s.text(82, 12, "INT", F6)
    panel_text(s, 20, "TAP SYNC")
    panel_text(s, 26, "NO CLOCK IN")
    return s


def clock_downbeat():
    s = Screen()
    header(s, "CLK", "DOWNBEAT", beat=2)
    focus_value(s, "+1", "BEAT")
    s.text(0, 26, "TURN MOVES BEAT 1", F4, right=77)
    panel(s)
    # the bar's beats, big: the one playing now filled, beat 1 marked under it
    for b in range(4):
        x0 = 82 + b * 11
        s.rect(x0, 13, x0 + 8, 21, fill=(b == 2))
        if b != 2:
            s.rect(x0 + 2, 15, x0 + 6, 19, on=False, fill=True)
    s.text(82 + 1 * 11 + 3, 25, "1", F4)
    return s


def clock_barlen7():
    s = Screen()
    header(s, "CLK", "BAR LEN", beat=5, beats=7)
    focus_value(s, "7", "BEATS")
    footer(s, 2, CLOCK_ITEMS, "INT BPM 120.0")
    clock_panel(s, status="JIT 0.4MS", pulse_step=4, beat_every=7)
    return s


def clock_out():
    s = Screen()
    header(s, "CLK", "CLK OUT", beat=0)
    focus_value(s, "1/8", "")
    footer(s, 5, CLOCK_ITEMS, "WIDTH 5MS")
    panel(s)
    s.text(82, 13, "IN", F4)
    s.text(82, 23, "OUT", F4)
    pulses(s, 12, 17, range(96, 128, 3))   # 24 PPQN in
    pulses(s, 22, 27, range(96, 128, 12))  # eighth notes out
    return s


def clock_delay():
    s = Screen()
    header(s, "CLK", "OUT DELAY", beat=3)
    focus_value(s, "AUTO", "")
    s.text(0, 26, "= LATENCY 4.2MS", F4, right=77)
    panel(s)
    s.text(82, 12, "CLK", F4)
    s.text(82, 23, "AUD", F4)
    # the clock out pulse lined up with the audio's transient behind it
    s.vline(110, 12, 17)
    s.vline(111, 12, 17)
    s.hline(96, 127, 17)
    s.vline(110, 21, 29)
    for i, x in enumerate(range(111, 127)):
        a = max(0, round(8 * math.exp(-i / 4)))
        s.vline(x, 29 - a, 29)
    s.hline(96, 109, 29)
    s.vline(110, 18, 20, step=2)
    return s


def clock_source():
    s = Screen()
    header(s, "CLK", "SOURCE", beat=0)
    focus_value(s, "AUTO", "")
    footer(s, 0, CLOCK_ITEMS, "PPQN 24")
    panel(s)
    panel_text(s, 12, "SYNC  --")
    panel_text(s, 19, ">MIDI 128.0")
    panel_text(s, 26, "INT  120.0")
    return s


def home_int():
    s = ux.home(glitch=False)
    home_top(s, tempo="120.0", label="INT", beat=1)
    return s


def home_hold():
    s = ux.home(glitch=False)
    home_top(s, tempo="128.0", label="HLD", beat=2, state="HOLD")
    return s


def home_locking():
    s = ux.home(glitch=False)
    home_top(s, tempo="126.8", label="BPM", state="LOCKING")
    return s


def home_big_int():
    """HOME BIG with the internal tempo: INT under the tempo in place of BPM."""
    s = Screen()
    s.text(0, 0, "120", F11)
    s.text(34, 2, ".0", F6)
    s.text(34, 11, "INT", F4)
    s.text(0, 21, "1/16", F7)
    beat_pips(s, 1)
    s.rect(60, 8, 127, 31)
    s.text(87, 15, "--", F6)
    return s


# ------------------------------------------------------------------------------------------- M6: glitch

GLITCH_ITEMS = 14  # TYPE, GRID, LENGTH, TRIGGER, QUANTISE, MIX MODE, SMOOTH, DECAY, FILTER, FILTER AMT, CRUSH,
# RANDOM, CHANCE, VARIATION (docs/plans/M6.md)


def glt_page(type_name, draw, nxt="GRID 1/16", glitch=False, beat=1, index=0, name="TYPE"):
    s = Screen()
    header(s, "GLT", name, beat=beat, glitch=glitch)
    focus_value(s, type_name, "")
    footer(s, index, GLITCH_ITEMS, nxt)
    panel(s)
    draw(s)
    return s


def p_repeat(s):
    x, h = 81, 19
    for _ in range(3):
        s.rect(x, 31 - h, x + 13, 31, fill=True)
        x += 16
        h = round(h * 0.85)


def p_roll(s):
    x, w, h = 81, 16, 20
    while x < 127 and w >= 1:
        s.rect(x, 31 - h, min(126, x + w - 2), 31, fill=True)
        x += w
        w = max(1, w // 2)
        h = max(3, int(h * 0.8))


def p_reverse(s):
    # each repeat a slice played backwards: a ramp falling across it
    for i in range(3):
        x0 = 81 + i * 16
        for k in range(14):
            top = 12 + round(k / 13 * 19)
            s.vline(x0 + k, top, 31) if k % 2 == 0 else s.vline(x0 + k, top, top)
        s.vline(x0, 12, 31)


def wave(s, x0, x1, y_mid, amp_of, phase_of):
    prev = None
    for x in range(x0, x1 + 1):
        y = round(y_mid - amp_of(x) * math.sin(phase_of(x)))
        if prev:
            s.line(prev[0], prev[1], x, y)
        prev = (x, y)


def p_tape_stop(s):
    # the slice slows to a stop: the wave's cycles stretch out and fall flat
    s.hline(81, 126, 21, step=3)
    wave(s, 81, 126, 21, lambda x: 9 * (1 - ((x - 81) / 46) ** 3), lambda x: 2.2 * math.sqrt(max(0, x - 81)) * 1.6)


def p_tape_start(s):
    s.hline(81, 126, 21, step=3)
    wave(s, 81, 126, 21, lambda x: 9 * (1 - ((126 - x) / 46) ** 3),
         lambda x: 2.2 * math.sqrt(max(0, 126 - x)) * 1.6)


def p_pitch(s):
    # repeats retuned: each block's hatching gets sparser as the pitch drops
    for i, step in enumerate((2, 3, 4)):
        x0 = 81 + i * 16
        h = 19 - i * 3
        for x in range(x0, x0 + 14, step):
            s.vline(x, 31 - h, 31)
        s.hline(x0, x0 + 13, 31 - h)


def p_skip(s):
    # the order the slices play in: 1 2 3, back to 2, 3, 4 (a skipping CD)
    seq = "123234"
    for i, ch in enumerate(seq):
        s.text(82 + i * 8, 13, ch, F4)
    # the jump back, from the end of 3 to the start of 2: an arrow pointing left
    s.hline(91, 102, 22)
    s.vline(102, 20, 22)
    s.line(91, 22, 93, 20)
    s.line(91, 22, 93, 24)
    s.text(82, 26, "BACK 1/16", F4)


def p_grain(s):
    # small overlapping grains of one moment
    for i in range(9):
        x0 = 81 + i * 5
        h = (7, 11, 9, 13, 10, 12, 8, 11, 9)[i]
        for k in range(9):
            y = 31 - round(h * math.sin(math.pi * k / 8))
            s.set(x0 + k, y)
    s.hline(81, 126, 31)


def p_chop(s):
    x = 81
    for w, on in ((4, 1), (2, 0), (4, 1), (6, 0), (2, 1), (2, 0), (8, 1), (4, 0), (4, 1), (2, 0), (6, 1)):
        if on:
            s.rect(x, 13, min(126, x + w - 1), 31, fill=True)
        x += w
    s.hline(81, 126, 31)


def p_crush(s):
    prev = None
    for x in range(81, 127):
        v = math.sin((x - 81) / 46 * 2 * math.pi * 1.5)
        q = round(v * 3) / 3
        y = round(21 - 9 * q)
        if prev and prev[1] != y:
            s.vline(x, min(prev[1], y), max(prev[1], y))
        s.set(x, y)
        prev = (x, y)


GLITCH_TYPES = [
    ("REPEAT", p_repeat, "Repeat: one grid length looped (DECAY 15%)"),
    ("ROLL", p_roll, "Roll: repeats that halve each time"),
    ("REVERSE", p_reverse, "Reverse: each slice backwards"),
    ("STOP", p_tape_stop, "Tape stop: the slice slows to a halt"),
    ("START", p_tape_start, "Tape start: runs up from a stop"),
    ("PITCH", p_pitch, "Pitch: repeats retuned, falling each time"),
    ("SKIP", p_skip, "Skip: jumps back in the buffer, like a skipping CD"),
    ("GRAIN", p_grain, "Grain (was FREEZE): one moment held as overlapping grains"),
    ("CHOP", p_chop, "Gate chop: on/off pattern across the slice"),
    ("CRUSH", p_crush, "Crush: bits and rate reduced on the repeats"),
]


def glt_grid():
    def draw(s):
        # one bar: beats tall, the grid's lines short (1/16T: six to a beat)
        for b in range(4):
            x0 = 81 + b * 12
            s.vline(x0, 12, 31)
            for k in range(1, 6):
                s.vline(x0 + k * 2, 27, 31)
        s.vline(127, 12, 31)
    return glt_page("1/16T", draw, nxt="LENGTH 1 BEAT", index=1, name="GRID")


def glt_length():
    def draw(s):
        s.text(82, 12, "4 X 1/16", F4)
        # a beat-long glitch made of 1/16 repeats
        for k in range(4):
            s.rect(82 + k * 11, 21, 82 + k * 11 + 9, 31, fill=True)
        s.hline(81, 126, 19, step=2)
    return glt_page("1 BEAT", draw, nxt="TRIGGER MOMENT", index=2, name="LENGTH")


def glt_playing():
    def draw(s):
        p_roll(s)
        # the playhead, inverting what it crosses
        for y in range(11, 32):
            s.xor(104, y)
        s.text(117, 12, "x3", F4)
    return glt_page("ROLL", draw, glitch=True, beat=3)


def glt_off():
    s = Screen()
    header(s, "GLT", "TYPE", beat=1, outlined=True)
    focus_value(s, "ROLL", "")
    footer(s, 0, GLITCH_ITEMS, "GRID 1/16")
    panel(s)
    s.text(91, 15, "OFF", F7)
    return s


def glt_quantise():
    def draw(s):
        s.text(82, 12, "WAIT FOR", F4)
        s.text(82, 19, "NEXT BEAT", F4)
        s.vline(82, 26, 31)
        s.hline(82, 126, 31)
        s.vline(126, 26, 31)
        for x in range(82, 101):
            s.vline(x, 28, 30)
    return glt_page("BEAT", draw, nxt="MIX INSERT", index=4, name="QUANTISE")


def touch_chance():
    s = Screen()
    touch_frame(s, "K2", "CHANCE")
    focus_value(s, "35", "%")
    s.text(82, 13, "KNOB 35%", F4)
    s.text(82, 20, "EACH 1 BEAT", F4)
    touch_bar(s, 0.35)
    return s


def touch_type():
    """K3 scans the types: the bar is cut into ten, the current one filled."""
    s = Screen()
    touch_frame(s, "K3", "GLITCH TYPE")
    focus_value(s, "SKIP", "")
    s.text(82, 13, "7 OF 10", F4)
    s.text(82, 20, "KNOB 66%", F4)
    s.rect(0, 28, 127, 31)
    for k in range(1, 10):
        s.vline(round(k * 12.7), 28, 31)
    s.rect(round(6 * 12.7) + 1, 29, round(7 * 12.7) - 1, 30, fill=True)
    return s


def touch_decay_pitch():
    """K5: the first half fades the repeats, the second half drops their pitch. A notch marks the middle."""
    s = Screen()
    touch_frame(s, "K5", "PITCH")
    focus_value(s, "-5.0", "ST")
    s.text(82, 13, "KNOB 71%", F4)
    s.text(82, 20, "DECAY FULL", F4)
    s.text(0, 21, "", F4)
    touch_bar(s, 0.71, notch_mid=True)
    return s


def touch_variation():
    s = Screen()
    touch_frame(s, "K4", "VARIATION")
    focus_value(s, "60", "%")
    s.text(82, 13, "KNOB 60%", F4)
    s.text(82, 20, "ROLL: FAST", F4)
    touch_bar(s, 0.6)
    return s


def home_waiting():
    """A trigger waiting for QUANTISE's grid line: the box outlined with the type, a bar filling to the line."""
    s = ux.home(glitch=False)
    s.text(97, 11, "ROLL", F6)
    s.text(97, 20, "WAIT", F4)
    s.rect(95, 27, 124, 29)
    s.rect(96, 28, 108, 28, fill=True)
    return s


def knobs_m6():
    """KNOBS with all ten knobs: 4 px a knob, numbers in 4x6; the edited one underlined (not inverted)."""
    s = Screen()
    header(s, "KNB", "K2 CHANCE", beat=1)
    focus_value(s, "0", "%")
    footer(s, 1, 11, "K3 TYPE REPEAT")
    panel(s)
    pos = (0.5, 0.35, 0.66, 0.6, 0.2, 0.3, 0.55, 0.8, 0.65, 1.0)
    for k, (num, p) in enumerate(zip("12345678LR", pos)):
        x = 84 + k * 4
        s.vline(x + 1, 11, 22, step=2)
        if num == "L":
            top = 22 - round(p * 11)
            mid = 17
            s.rect(x, min(top, mid), x + 2, max(top, mid), fill=True)
        else:
            top = 22 - round(p * 11)
            s.rect(x, top, x + 2, 22, fill=True)
        s.text(x, 24, num, F4)
        if k == 1:
            s.rect(x, 30, x + 2, 31, fill=True)
    return s


def cv_sources_glitch():
    """CV page in M6: the defaults for out 5 and 6 arrive with the glitch engine."""
    s = Screen()
    header(s, "CV", "5 SOURCE", beat=2)
    focus_value(s, "ENV", "")
    footer(s, 1, 4, "POLARITY 0-5V")
    cv_panel(s, sel=4)
    return s


# ------------------------------------------------------------------------------------------- M7: CV, MIDI

def cv_panel(s, sel=0, vals=(2.3, 3.9, 1.0, 0.6, 4.2, -2.0)):
    panel(s)
    for i, v in enumerate(vals):
        x = 81 + i * 8
        n = round(v / 5 * 7)
        y0, y1 = sorted((19, 19 - n))
        s.rect(x, y0, x + 4, y1, fill=True)
        s.text(x, 24, str(i + 1), F4)
        if i == sel:
            s.hline(x, x + 4, 31)
    s.hline(80, 127, 19, step=2)


def cv_out_sel():
    """Proposed: OUT is the first item (1-6, CL, CR), like COMP's BAND; the rest edit that out."""
    s = Screen()
    header(s, "CV", "OUT", beat=3)
    focus_value(s, "3", "")
    footer(s, 0, 4, "3 SOURCE GR HI")
    cv_panel(s, sel=2)
    return s


def cv_source():
    s = Screen()
    header(s, "CV", "3 SOURCE", beat=3)
    focus_value(s, "DIFF M", "")
    footer(s, 1, 4, "POLARITY +-5V")
    cv_panel(s, sel=2, vals=(2.3, 3.9, -1.5, 0.6, 4.2, -2.0))
    return s


def cv_polarity():
    s = Screen()
    header(s, "CV", "3 POLARITY", beat=0)
    focus_value(s, "+-5V", "")
    footer(s, 2, 4, "OFFSET 0.0V")
    cv_panel(s, sel=2, vals=(2.3, 3.9, -1.5, 0.6, 4.2, -2.0))
    return s


def cv_clock_r():
    s = Screen()
    header(s, "CV", "CR SOURCE", beat=1, glitch=True)
    focus_value(s, "GLITCH", "")
    footer(s, 1, 2, "OUT CR")
    panel(s)
    s.text(82, 12, "CL", F4)
    s.text(106, 12, "CR", F4)
    s.rect(82, 19, 99, 30)
    s.rect(106, 19, 123, 30, fill=True)
    return s


def midi_page():
    s = Screen()
    header(s, "MID", "CHANNEL", beat=1)
    focus_value(s, "1", "")
    footer(s, 0, 6, "LEARN OFF")
    panel(s)
    panel_text(s, 12, "CC21 1 100")
    panel_text(s, 19, "CC21 1 101")
    panel_text(s, 26, "CLK 128.0")
    return s


def midi_learn_wait():
    """LEARN ON, a parameter touched (SAT DRIVE, one detent): LRN in every header; waiting for a CC."""
    s = Screen()
    header(s, "SAT", "DRIVE", beat=2, learn=True)
    focus_value(s, "12", "dB")
    s.text(0, 26, "SEND A CC: DRIVE", F4, right=77)
    panel(s)
    x0, x1, y0, y1 = 82, 126, 10, 31
    s.hline(x0, x1, (y0 + y1) // 2, step=3)
    s.vline((x0 + x1) // 2, y0, y1, step=3)
    prev = None
    for x in range(x0, x1 + 1):
        v = (x - x0) / (x1 - x0) * 2 - 1
        o = max(-1.0, min(1.0, ux.sat_curve("TAPE", v, 12.0)))
        y = ux.lround((y0 + y1) / 2 - o * (y1 - y0) / 2)
        if prev:
            ux.c_line(s, prev[0], prev[1], x, y)
        prev = (x, y)
    return s


def midi_learned():
    s = midi_learn_wait()
    for x in range(88, 103):
        for y in range(0, 9):
            s.set(x, y, False)
    return notice(s, "CC21 CH1 > DRIVE")


def midi_clear():
    s = Screen()
    header(s, "MID", "CLEAR LEARN", beat=0)
    focus_value(s, ">>", "")
    s.text(28, 13, "ONE MORE", F4)
    s.text(28, 19, "TURN", F4)
    footer(s, 2, 6, "PROG CHANGE ON")
    panel(s)
    s.text(82, 12, "12", F7)
    panel_text(s, 23, "CCS LEARNT")
    return s


def midi_pc():
    s = Screen()
    header(s, "MID", "PROG CHANGE", beat=3)
    focus_value(s, "ON", "")
    footer(s, 3, 6, "CLOCK IN AUTO")
    panel(s)
    panel_text(s, 12, "PC1-8 F1-8")
    panel_text(s, 19, "PC9+ U1-16")
    panel_text(s, 26, "LAST PC 3")
    return s


def system_boot():
    s = Screen()
    header(s, "SYS", "BOOT", beat=0)
    focus_value(s, "U3", "")
    s.text(28, 13, "GLUE+", F4)
    footer(s, 5, 9, "DEBUG PAGE OFF")
    system_panel(s)
    return s


def system_panel(s):
    panel(s)
    s.text(82, 12, "CPU", F4)
    s.text(127 - s.width("SC1.1%", F4), 12, "SC1.1%", F4)
    s.text(82, 19, "68%", F6)
    s.text(82, 26, "72% PK", F4)


def system_saver():
    s = Screen()
    header(s, "SYS", "SAVER", beat=1)
    focus_value(s, "10", "MIN")
    footer(s, 4, 9, "BOOT LAST")
    system_panel(s)
    return s


def notice_overload():
    s = ux.home(glitch=True)
    return notice(s, "CPU: SCOPE SLOWED")


def notice_clock():
    s = ux.home(glitch=False)
    home_top(s, tempo="128.0", label="HLD", beat=2, state="HOLD")
    return notice(s, "CLOCK STOPPED")


# ------------------------------------------------------------------------------------------- M8: hardening

def debug_soak():
    """A soak build's page (POLLEN_SOAK=1): what the 8-hour run counts, on the module, no computer needed."""
    s = Screen()
    s.text(0, 0, "SOAK 3:12:05  SEED 7", F4)
    s.text(0, 7, "DROP 0  NAN 0  OVER 0", F4)
    s.text(0, 14, "CPU PK 71%  OV 0", F4)
    s.text(0, 21, "EDITS 41.2K TRIG 2210", F4)
    s.text(0, 27 - 0, "SAVES 214 FAIL 0", F4)
    return s


# ------------------------------------------------------------------------------------------- the list

SCREENS = {
    "M5": [
        ("clock-locked", "CLOCK: locked at 24 PPQN; tempo, state, jitter; pulses with the beats taller", clock_locked),
        ("clock-locking", "CLOCK: LOCKING, pips outlined until the tempo settles", clock_locking),
        ("clock-hold", "CLOCK: HOLD, the clock stopped; tempo kept, pips frozen on the last beat", clock_hold),
        ("clock-int", "CLOCK: nothing patched, the internal tempo (tap on SYNC)", clock_int),
        ("clock-downbeat", "CLOCK: DOWNBEAT, each detent moves beat 1 by a beat", clock_downbeat),
        ("clock-barlen7", "CLOCK: BAR LEN 7, pips on two rows", clock_barlen7),
        ("clock-out", "CLOCK: CLK OUT 1/8, in against out", clock_out),
        ("clock-delay", "CLOCK: OUT DELAY AUTO, the pulse lined up with the audio", clock_delay),
        ("clock-source", "CLOCK: SOURCE (M7, with MIDI clock), AUTO", clock_source),
        ("home-int", "HOME: internal tempo (INT in place of BPM)", home_int),
        ("home-locking", "HOME: locking (pips outlined)", home_locking),
        ("home-hold", "HOME: clock stopped (HLD, pips frozen)", home_hold),
        ("home-big-int", "HOME BIG: internal tempo", home_big_int),
        ("notice-clock", "Notice when the clock stops (proposed, optional)", notice_clock),
    ],
    "M6": [("glt-" + n.lower(), "GLITCH: " + cap, (lambda n=n, f=f: glt_page(n, f))) for n, f, cap in GLITCH_TYPES]
    + [
        ("glt-grid", "GLITCH: GRID (D7: a page setting)", glt_grid),
        ("glt-length", "GLITCH: LENGTH of a ONE SHOT (and CHANCE's step)", glt_length),
        ("glt-quantise", "GLITCH: QUANTISE to the next beat", glt_quantise),
        ("glt-playing", "GLITCH: playing, playhead and repeat count", glt_playing),
        ("glt-off", "GLITCH switched off", glt_off),
        ("touch-chance", "K2 CHANCE: per LENGTH step", touch_chance),
        ("touch-type", "K3 TYPE: the bar cut in ten", touch_type),
        ("touch-variation", "K4 VARIATION: what it does to this type", touch_variation),
        ("touch-decay-pitch", "K5 DECAY / PITCH: the middle notch splits the halves", touch_decay_pitch),
        ("home-waiting", "HOME: a trigger waiting for QUANTISE", home_waiting),
        ("knobs-10", "KNOBS with all ten knobs", knobs_m6),
        ("cv-env", "CV 5: the repeat envelope", cv_sources_glitch),
    ],
    "M7": [
        ("cv-out", "CV: OUT first (1-6, CL, CR), like COMP's BAND", cv_out_sel),
        ("cv-source", "CV: out 3 carries the mid band's difference", cv_source),
        ("cv-polarity", "CV: polarity", cv_polarity),
        ("cv-clock-r", "CV: clock R high while a glitch plays", cv_clock_r),
        ("midi", "MIDI: channel; the last messages in the panel", midi_page),
        ("midi-learn", "MIDI learn: LRN in the header, a parameter touched", midi_learn_wait),
        ("midi-learned", "MIDI learn: the CC bound", midi_learned),
        ("midi-clear", "MIDI: CLEAR LEARN, three turns", midi_clear),
        ("midi-pc", "MIDI: program change to presets", midi_pc),
        ("system-boot", "SYSTEM: BOOT from a user preset", system_boot),
        ("system-saver", "SYSTEM: SAVER", system_saver),
        ("notice-overload", "Overload step 1 (scope slowed)", notice_overload),
    ],
    "M8": [
        ("debug-soak", "Soak build: the 8-hour run's counters", debug_soak),
    ],
}


def sheet(imgs, path, title):
    cw, ch = imgs[0][1].size
    cols = 2
    rows = (len(imgs) + cols - 1) // cols
    top = 40
    img = Image.new("RGB", (cols * (cw + 20) + 20, top + rows * (ch + 34) + 10), (32, 34, 40))
    d = ImageDraw.Draw(img)
    d.text((20, 14), title, fill=(235, 238, 245))
    for i, (cap, im) in enumerate(imgs):
        x = 20 + (i % cols) * (cw + 20)
        y = top + (i // cols) * (ch + 34)
        img.paste(im, (x, y))
        d.text((x, y + ch + 6), cap, fill=(200, 205, 215))
    img.save(path)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "docs", "ux", "plan")
    os.makedirs(out, exist_ok=True)
    n = 0
    for ms, screens in SCREENS.items():
        imgs = []
        for name, cap, fn in screens:
            imgs.append((cap, fn().png(os.path.join(out, name + ".png"))))
            n += 1
        sheet(imgs, os.path.join(out, "all-" + ms.lower() + ".png"), "Pollen " + ms + ": proposed screens")
    print("wrote", n, "screens to", out)


if __name__ == "__main__":
    main()
