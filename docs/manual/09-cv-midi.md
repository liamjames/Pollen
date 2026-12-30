# CV and MIDI

## CV inputs

Each big knob has a CV jack, and the knob sets how much of the CV gets through ([Knobs](04-playing.md#cv)). With a cable in, 0 to +5 V sweeps the setting from its BASE across the knob's range; negative voltages count as zero. Some ideas:

- An envelope into **K6 COMP** to compress harder on the drops.
- A slow LFO into **K1 TYPE** to step through the glitch types.
- A random voltage into **K2 VARIATION** so each glitch comes out a little different.
- An LFO into **K4 MID** for a slow, filter-like sweep of the mid bell.

A CV jack always drives the knob's first setting, never its SHIFT one. The two small knobs, **IN** and **LIMIT**, have no CV jacks.

## Gate inputs

| Jack | Does |
|---|---|
| **CLOCK / TAP** (SYNC) | Clock in ([Clock](06-clock.md)); the button taps tempo when nothing is patched |
| **GLITCH** (FREEZE) | The glitch plays while the gate is high, as while the button is held ([Glitch](07-glitch.md#playing-it)) |

## Outputs

What each out sends is yours to choose on the [CV page](05-pages.md#cv). By default:

| Jack | Sends by default |
|---|---|
| CV 1-4 | Gain reduction of the LO, MID and HI bands and the limiter (**GR LO**, **GR MID**, **GR HI**, **GR LIM**), 0 to +5 V for 0 to 12 dB |
| CV 5 **ENV** | The glitch's repeat envelope, 0 to +5 V |
| CV 6 **RANDOM** | A random voltage at each glitch, −5 to +5 V |
| Clock L **CLOCK OUT** | The clock, as `CLK OUT` on CLOCK sets it, 0 / +5 V |
| Clock R **GLITCH GATE** | High while a glitch plays (`CLOCK R` on the CV page) |

Each CV out has an LED that shows its voltage; the clock outs' LEDs light with their gates.

### The CV page

`OUT` first (1-6), then that out's `SOURCE`, `POLARITY` and `OFFSET`; last, `CLOCK R`.

| Source | Sends |
|---|---|
| `OFF` | Nothing but OFFSET: a fixed voltage |
| `GR LO`, `GR MD`, `GR HI`, `GR LIM` | Gain reduction of a compressor band or the limiter: 0 to 12 dB over the range |
| `DIFF L`, `DIFF M`, `DIFF H` | How much more the target has in a band than the output, over the compressor's bands: ±10 dB over ±5 V. 0 V with no target |
| `ENV`, `RANDOM` | The glitch's envelope and random value |
| `IN LVL`, `OUT LVL` | The level into the chain (after **IN**) and at the outputs: −60 to 0 dBFS over the range, quick to rise, slow to fall |
| `BEAT`, `BAR` | A ramp over each beat or bar of the clock: an LFO locked to the tempo |

| Polarity | Volts |
|---|---|
| `0-5V` | 0 to +5 V (a two-way source sits at 2.5 V when it reads 0) |
| `+-5V` | −5 to +5 V (a one-way source starts at −5 V) |
| `0--5V` | 0 to −5 V |
| `INV` | +5 V down to 0 V |

`OFFSET` adds after that, and the jack stops at ±5 V. `CLOCK R` chooses **CLOCK R**'s gate: `GLITCH` (high while a glitch plays), `BEAT` or `BAR` (a 10 ms pulse on every beat, or on the first beat of each bar), `CLOCK` (the same as **CLOCK L**) or `OFF`. The settings belong to your rig: saved with the state, never in a preset.

The voltages are KALI SMASH's scale, not yet measured on a Kali running Pollen: allow a few percent.

## MIDI

> [!NOTE]
> MIDI is new and hasn't been heard from on a real Kali yet: which pin its jack reaches is still to be confirmed. The panel on the MIDI page lists every message that arrives, so it tells you at once.

Plug a controller or sequencer into the TRS MIDI jack. The MIDI page lists what arrives. If nothing does, try the other type of TRS adapter (A or B).

### CCs

Pollen listens on channel 1 (`CHANNEL` on the MIDI page). The knobs are on CC 21-30, in panel order:

| CC | Knob | CC | Knob |
|---|---|---|---|
| 21 | **TYPE** | 26 | **COMP** |
| 22 | **VARIATION** | 27 | **SAT** |
| 23 | **LOW** | 28 | **WIDTH** |
| 24 | **MID** | 29 | **IN** (its offset) |
| 25 | **HIGH** | 30 | **LIMIT** |

The other settings follow from CC 31, listed setting by setting in the [appendix](13-appendix.md#every-parameter). A CC sets the BASE, as turning **VALUE** on the page does; the knob still works from there. On a range, 0 is the bottom, 64 the middle and 127 the top; a list is split evenly, and a switch is on from 64.

### Learn

To put a setting on a CC of your choice:

1. On the MIDI page, turn `LEARN` to `ON`. Every page now shows `LRN`.
2. Touch the setting: one detent of **VALUE** on its item, or a turn of its knob (with **PAGE** held for the knob's second setting). You can move round the pages first.
3. Send the CC. A notice confirms it: `CC23 CH1 > LOW`.

![Learning a CC](img/midi-learn.png)
*LOW has been touched: Pollen waits for a CC.*

Turning to another page after step 2, or `LEARN` to `OFF`, calls it off. With `BAND` at ALL, the band shown is the one learned.

One CC drives one setting, and a learned CC replaces the default one of the same number. A setting can have several CCs, up to 64 in all. The CV page and TONE's display settings (`TILT`, `RANGE` and `FALL` on MATCH) have no CC until you learn one. `CLEAR LEARN` (three turns) forgets them all.

### Program change

Programs 1-8 load F1-F8 and 9-24 load U1-U16, at once and with their targets: there are no three turns to confirm. An empty user slot changes nothing and says so. `PRG CHANGE` on the MIDI page turns this off. Some controllers count programs from 0: then 0 loads F1.

### Clock

MIDI clock drives the grid while it arrives, unless `SOURCE` on CLOCK is `SYNC` ([Clock](06-clock.md#midi-clock)).

The learned CCs belong to your rig, like the CV routing: saved with the state, never in a preset. SYSTEM → `INIT ALL` clears them.
