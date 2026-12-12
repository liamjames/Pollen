# CV and MIDI

## CV inputs

Each big knob has a CV jack, and the knob sets how much of the CV gets through ([Knobs](04-playing.md#cv)). With a cable in, 0 to +5 V sweeps the setting from its BASE across the knob's range; negative voltages count as zero. Some ideas:

- An envelope into **K6 COMP** to compress harder on the drops.
- A slow LFO into **K3 TYPE** to step through the glitch types.
- A random voltage into **K2 CHANCE** to vary how busy the glitches are.

The two small knobs, **TILT** and **OUTPUT**, have no CV jacks.

## Gate inputs

| Jack | Does |
|---|---|
| **CLOCK / TAP** (SYNC) | Clock in ([Clock](06-clock.md)); the button taps tempo when nothing is patched |
| **GLITCH** (FREEZE) | Glitch trigger: held or high is a held button ([Glitch](07-glitch.md#triggering)) |

## Outputs

| Jack | Now | From v0.5, by default |
|---|---|---|
| CV 1-4 | Nothing yet | Gain reduction of the LO, MID and HI bands and the limiter (**GR LO**, **GR MID**, **GR HI**, **GR LIM**) |
| CV 5 **ENV** | The glitch's repeat envelope, 0 to +5 V | The same |
| CV 6 **RANDOM** | A random voltage at each glitch, 0 to +5 V | The same |
| Clock L **CLOCK OUT** | The clock, as `CLK OUT` on CLOCK sets it, 0 / +5 V | The same |
| Clock R **GLITCH GATE** | High while a glitch plays | The same |

Each CV out has an LED that shows its voltage; the clock outs' LEDs light with their gates.

### The CV page *(from v0.5)*

The CV page will let you choose what each out sends: `OUT` first (1-6, CL, CR), then that out's `SOURCE`, `POLARITY` and `OFFSET`.

| Source | Sends |
|---|---|
| `GR LO`, `GR MD`, `GR HI`, `GR LIM` | Gain reduction of a compressor band or the limiter |
| `DIFF L`, `DIFF M`, `DIFF H` | How far a band is from the scope's reference: ±5 V for ±10 dB |
| `ENV`, `RANDOM` | The glitch's envelope and random value |
| `IN LVL`, `OUT LVL` | The input and output level |
| `BEAT`, `BAR` | A ramp over each beat or bar |

The clock outs choose from `CLOCK`, `GLITCH`, `BEAT` and `BAR`. The settings belong to your rig: saved with the state, never in a preset.

## MIDI

*(From v0.5, once the Kali's MIDI jack has been confirmed working with Pollen.)*

- **CCs.** One channel (1 by default). The big knobs on CC 21-28 in panel order, the small knobs on CC 29 and 30, the other settings from CC 31 in page order. A CC on a knob's setting sets its BASE.
- **Learn.** MIDI → `LEARN` → `ON`; every header shows `LRN`. Touch a setting (one detent on its item, or move its knob), then send a CC. A notice confirms it (`CC21 CH1 > DRIVE`). A setting can have several CCs; a CC drives one setting. **PAGE hold** cancels. `CLEAR LEARN` (three turns) forgets them all.
- **Program change.** PC 1-8 load F1-F8, PC 9-24 load U1-U16, at once (no three turns). An empty user slot is ignored, with a notice.
- **Clock.** MIDI clock drives the grid when CLOCK → `SOURCE` is `MIDI`, or `AUTO` while it arrives.

The CC map belongs to the rig, like the CV routing: saved with the state, never in a preset.
