# Scope: Pollen, glitch and mastering firmware for Kali

Draft scope, 2026-12-06. See also [ARCHITECTURE.md](ARCHITECTURE.md), [UX.md](UX.md) and [ROADMAP.md](ROADMAP.md). Not started: this depends on the `hello-world` test firmware passing on a real module (see [Gate 0](#gate-0-what-the-hello-world-tests-must-show)).

## The idea

Pollen is a stereo end-of-chain module in two halves:

1. **Glitch and beat repeat**, locked to a patched clock: stutters, repeats that roll faster, tape stops, reverses, skips and freezes. Fired by hand, by a gate, or at random with a probability you set.
2. **Mastering**: saturation, then EQ, then a 3-band compressor with an analog-modelled character per band (FET, opto/vactrol or VCA), then width and a lookahead limiter. (Saturation moved ahead of the EQ on 2026-12-13, the user: after it, it changed the tone the EQ targets had aimed at.)

The glitches go *into* the mastering chain, so every stutter and tape stop gets the same glue, colour and ceiling as the rest of the mix.

A **spectrum scope** on the screen shows the final output against a stored **reference trace**, so in a live set you can see whether the mix has drifted from where you want it, and steer the EQ and compressor back towards it.

Either half also works alone: glitch off is a mastering processor, and mastering flat is a clean glitch box.

## Decisions

| Question | Decision |
|---|---|
| Name | **Pollen** |
| Licence and intent | **Noncommercial, never sold** (see [Licence](#licence)) |
| Glitch position | **Before mastering**, fixed |
| Compressor bands | **3** |
| Compressor character | **Per band** |
| Bypass | **A menu setting** |
| Clock | **Patched clock on SYNC**, PPQN set in a menu |
| Compressor settings | **THRESHOLD, RATIO, KNEE, ATTACK, RELEASE and MAKEUP per band**, the same meaning on every character (2026-12-07) |
| Presets | **8 factory whole-mix presets and 16 user slots**; the last state is restored at power-up (2026-12-07) |
| Knob ranges | **A control on a knob reaches extreme settings**; pages keep mastering-sensible ranges. The knobs are for playing, so the end of their travel should be obviously audible (2026-12-07, see [Panel mapping](#panel-mapping)) |
| IN TRIM | ~~On K1~~ (2026-12-07). Since M7: **IN on the left mini**, silent fully left, +12 dB fully right, unity at 80%; IN TRIM is an offset under it in SYSTEM (the user, 2026-12-12) |
| Target-first UX | **Presets carry a target** (a reference's spectrum, band balance, crest, width and per-band gain reduction); Pollen works out **rolling targets** for each mastering knob as it listens and shows them as the knob turns; **MATCH** (three turns) sets the BASEs to them on request; pages keep the creative choices and hide the trims unless **DETAIL** is on (the user, 2026-12-12: [plans/TARGETS.md](plans/TARGETS.md), P1-P11) |
| Glitch trigger | **Held**: FREEZE plays the glitch while down, no CHANCE, no GLITCH page; K1 TYPE, K2 VARIATION (the user, 2026-12-12) |
| GATE | After IN TRIM, keyed from the input as it reaches the converters: silence below the threshold (SYSTEM, -89.9 to -40 dBFS or OFF, default -70), so the up to 79 dB of gain the knobs can add never lifts the input's noise floor (fix list F3, 2026-12-10). Opens at once (2 ms rise), holds 150 ms with 4 dB of hysteresis, closes over 60 ms. Not on BYPASS's path |
| MIDI | **Control of every parameter, with MIDI learn**, on the Kali's TRS MIDI jack (2026-12-07; ROADMAP M7). Program change loads presets; MIDI clock is a clock source |

## Verdict

Doable on this hardware with room to spare.

- **CPU:** the whole chain, including the spectrum scope, should take roughly 30-45% of the STM32H750. The heavy parts are the 4x oversampled saturation and the band-split compressor. KALI SMASH runs a heavier chain on the same module at an estimated 50-60%, which is a useful calibration point.
- **Memory:** 64 MB of SDRAM holds a 30-second stereo record buffer (11.5 MB) many times over.
- **Space:** the firmware needs the Daisy bootloader build (`BOOT_SRAM`, 480 KB). The blank test app already uses 105 KB of the 128 KB internal flash.

The risks are about the hardware, not the DSP:

- How cleanly a clock can be read on a gate input that is shared with a button.
- The audio input's clip level.
- How fast the screen can redraw. The spectrum scope changes every frame, and libDaisy's screen driver is slow (see [Spectrum scope](#spectrum-scope)).

## Signal chain

```
IN L/R ─ IN (mini L, IN TRIM under it) ─ GATE
  └ GLITCH ENGINE (record buffer always running; repeats, reverse, tape stop... crossfaded in)
     └ EQ (TONE): HPF, low shelf, bell, high shelf, TILT
        └ 3-BAND COMPRESSOR: LR4 crossovers; each band FET / OPTO / VCA
           └ SATURATION (4x oversampled): TAPE / TRANSFORMER / TUBE, with MIX
              └ WIDTH: side gain, 0-200%
                 └ LIMITER: lookahead, ceiling made up to 0 dBFS, optional true peak
                    └ OUT L/R ──┬─> jacks
                                └─> SPECTRUM SCOPE (mono or chosen channel, compared to the target)
 Measured all along for the rolling targets: the input, mid/side before WIDTH, each band's
 gain reduction, the limiter's input, the output's spectrum (core/match.h)
```

- **BYPASS** (a menu setting) crossfades to the latency-matched input.
- Each block also has its own bypass.

## Part 1: glitch and beat repeat

### Clock and grid

- **Clock in on the SYNC jack.** PPQN is a menu setting: 1, 2, 4, 8 or 24.
- **Tempo:** averaged over the last few pulses (about two beats at 24 PPQN), so a jittery clock still gives a steady grid; ramps are followed without lag. A tempo jump is followed within a beat at 24 PPQN (see Timing below).
- **Clock stops:** no pulse for 2 s means the grid holds the last tempo. The SYNC button merges with the clock (they share one input), so presses while a clock is patched add stray pulses. That's why the clock is the primary source and tap tempo is only a fallback when nothing is patched. As built (M5): presses read as taps when they come slower than a clock could at the set PPQN (under 40 BPM), and then set INT BPM, the tempo with no clock. At PPQN 8 and 24 that is any tap tempo; at PPQN 4, taps under 160 BPM; at PPQN 2, under 80; at PPQN 1 a tap is a clock pulse (it locks, then HOLDs).
- **Grid** for repeats and quantising: 1 bar down to 1/64, with triplet and dotted options. A **BAR LENGTH** setting (default 4 beats) gives ROLL its bar.
- **Quantise on**: a trigger starts on the next grid line, like Ableton's Beat Repeat. **Quantise off**: it starts at once.

**Timing:** gates are read once per audio block (1 ms), but each edge is timestamped to the sample by an interrupt (ROADMAP D1, decided in M5), so the grid follows a steady clock to about 0.02 ms. A tempo jump is followed within a beat at 24 PPQN; at PPQN 1 and 4, where a beat has only one or four edges, it takes 5 and 1.5 beats (three strays, then a fresh lock).

If that isn't tight enough, the options are:

- A smaller block size.
- A pin-change interrupt on the gate pins (PG13 / PG14) to timestamp each edge to the sample.

Gate 0 (ROADMAP M0) adds a CLOCK IN test to measure this before the clock tracker is built.

### Triggers

| Source | Behaviour |
|---|---|
| **FREEZE button or gate** | Plays the glitch while held or high, from the next GLITCH QUANT point (M7: always MOMENT; a tap plays one grid length) |
| ~~**CHANCE knob**~~ | Retired in M7 (the user, 2026-12-12): glitches are played, not rolled |
| **TRANSIENTS** (option) | Fires on hits detected in the input |

### Glitch types

The TYPE knob (K1) scans through these, then RANDOM (a type rolled for each press), and can be moved by CV. The table is the original scope; as built (M7, held), each type is a recipe plus one continuous VARIATION on K2: [plans/TARGETS.md](plans/TARGETS.md), The glitch, held, and [notes/M7.md](notes/M7.md).

| Type | What it does | VARIATION does |
|---|---|---|
| REPEAT | Captures one grid length and loops it | Faster repeat counts (1/8 → 1/16 → 1/32 roll) |
| ROLL | Repeats that shorten every bar, the classic build-up roll | How fast it accelerates |
| REVERSE | Plays the last slice backwards | Alternates forward and back |
| TAPE STOP | Slows the slice to a stop over its length | Curve, from linear to exponential |
| TAPE START | Runs up from a stop | Curve |
| PITCH | Repeats retuned by -12..+12 semitones (varispeed) | Drops further with each repeat |
| SKIP | Jumps back to an earlier point in the buffer, like a skipping CD | How far back it jumps |
| FREEZE | A short grain held and smeared (small overlapping grains) | Grain size |
| GATE CHOP | Rhythmic on/off pattern across the slice | Pattern density |
| CRUSH | Bit depth and sample rate reduced on the repeat | Amount |

**On every repeat:**

- **DECAY**: each repeat quieter than the last.
- **FILTER**: an LP or HP sweep that moves with each repeat (M7: one bipolar GLITCH FILTER on SHIFT + K8).
- **MIX**: the glitch mode is INSERT (replaces the audio), MIX (on top), or GATE (silence between hits) (M7: fixed per type).

### Keeping it clean

- Every splice is crossfaded with a short window, set by SMOOTH from 0.5 to 10 ms. At the low end, the click is part of the sound.
- The read heads use Hermite interpolation for varispeed.
- When a glitch ends, playback crossfades back to the live input. At most two read heads run at once (outgoing and incoming).

## Part 2: mastering

### EQ

| Band | Range | Notes |
|---|---|---|
| HPF | Off, 20-150 Hz, 12/24 dB | Sub cleanup before the compressor |
| LOW SHELF | 30-300 Hz, ±12 dB | |
| BELL | 100 Hz-8 kHz, ±12 dB, Q 0.3-4 | |
| HIGH SHELF | 2-16 kHz, ±12 dB | "Air" |
| TILT | ±12 dB around 800 Hz (the low and high ends move ±6 dB) | On the left mini knob |

**On screen** the EQ page is a plot: the response curve over SCOPE's live output spectrum and the current reference (the target), with a handle per band and the compressor's crossovers marked, so the move is visible against what it's shaping (UX.md, EQ).

**Analog modelling here means curve shape.** A plain digital (bilinear) high shelf bends out of shape near 20 kHz at 48 kHz. The plan is to use filters designed to match the analog response up to Nyquist (Vicanek's matched second-order filters), and gentle broad shelves of the Baxandall type.

### 3-band compressor

**Bands.** Two Linkwitz-Riley 4th-order crossovers, adjustable at about 60-500 Hz and 1-10 kHz. With every band at unity, the three bands sum back to flat. This will be checked in the offline tests (see Testing).

**Per band:**

| Setting | Range |
|---|---|
| CHARACTER | VCA / FET / OPTO |
| THRESHOLD | -48 to 0 dBFS |
| RATIO | 1:1 to 50:1 (50 reads as ∞) |
| KNEE | 0-24 dB soft knee (default 6) |
| ATTACK and RELEASE | 0.1-100 ms and 10 ms-3 s |
| MAKEUP | -12 to +24 dB |
| SOLO / MUTE | For setting up the bands |

All of these are on the COMP page for each band, and a fourth BAND choice, ALL, moves the three bands together (UX.md, COMP).

**Global:**

- **COMP knob**: drives all three bands at once (0-36 dB into the detectors), the one-knob control.
- **STEREO**: LINK, or M/S (the mid and the sides compressed separately).
- **SC HPF** on the low band, so the kick doesn't pump everything.

**Characters.** These are models of behaviour, not circuit simulations. THRESHOLD, RATIO, KNEE, ATTACK, RELEASE and MAKEUP are the user's and mean the same on every character: on a steady tone all three settle at the same static curve, and ATTACK and RELEASE set each one's times. The character is in what the settings can't change: how the level is sensed, how the gain moves between its targets, and the colour of the gain element.

| Character | Modelled on | How it behaves | How it's modelled |
|---|---|---|---|
| **FET** | 1176-style feedback FET | Reacts to instantaneous peaks, so it grabs transients; release depends on the programme; added harmonics when pushed | Peak-sensing log-domain detector with exact attack and release (a feedback detector with the same curve is the same thing once its times are corrected), and a release stretched by how long it has been compressing. Asymmetric soft clip on the gain element, rising with the square root of the gain reduction; more distortion with fast release (the ripple a peak detector leaves). The 1176's "all buttons" mode is left out: it would override RATIO |
| **OPTO** | LA-2A-style vactrol (T4B cell) | Deep reduction arrives sooner than the ATTACK setting and lets go slowly at first; release in two stages (fast to about half at RELEASE, then 8-80 times slower); recovers more slowly the longer and harder it has been compressing | A light-dependent-resistor model: the gain is 20 log10(1 + c) of the cell's conductance, and the cell charges and empties in conductance, not dB, in a fast and a slow store whose rates depend on its history (after Parker & D'Angelo's vactrol model). A soft second harmonic from the tube make-up stage |
| **VCA** | Clean bus compressor (VCA + RMS detector, THAT 2180 / 2252 style) | Smooth: transients pass before the gain moves, little ripple; exact attack, release, ratio and knee after the detector; no added colour | True-RMS level detector (10 ms, read so a steady sine reads its peak), then a feed-forward log-domain gain computer (Giannoulis, Massberg & Reiss 2012) |

### Saturation

| Setting | Range |
|---|---|
| TYPE | TAPE, TRANSFORMER, TUBE |
| DRIVE (knob) | 0-48 dB into the curve. Up to 24 dB quiet material keeps its level and peaks are rounded harder; past 24 dB the extra drive is gain into the curve's ceiling, so quiet material is saturated too, up to a near-square wave. Output peaks stay bounded (about -10 dBFS for TAPE, -8 for TUBE, up to +2 for TRANSFORMER, whose high branch has 12 dB more headroom) |
| MIX | 0-100% parallel blend (the dry path is latency-matched, so no combing) |
| OUTPUT | -12 to +12 dB after the stage |

All of it runs inside **4x oversampling**.

- **TAPE**: pre-emphasis (+3 dB above 3 kHz), a soft symmetric curve, the exact de-emphasis and a head bump (+2 dB at 70 Hz). No hysteresis: full models (Chowdhury, DAFx 2019) are too heavy, and the cheap ones stall at low levels, which a mastering stage must not do.
- **TRANSFORMER**: saturation that grows at low frequencies and adds even harmonics.
- **TUBE**: an asymmetric curve with a bias shift that follows the programme.
- **Option, PER BAND**: run the saturation on the three compressor bands before they're summed, so lows and highs saturate separately. This costs about three times as much CPU. **Not in v1.0** (D3, 2026-12-10: the measured 65% worst case leaves the headroom for the scope and the glitch engine).

### Limiter

| Setting | Range |
|---|---|
| CEILING | -12 to 0 dBFS: where the limiter holds peaks, then made up to 0 dBFS (the user, 2026-12-07), so lowering it limits harder at the same level. Mini R's OUTPUT sets the level |
| LIMIT (knob) | Drive into the limiter, 0-30 dB: loudness, then crushing |
| LOOKAHEAD | 1-5 ms (changing it fades the output out and back in, ~13 ms) |
| RELEASE | 10-1000 ms, fixed, or AUTO (depends on the programme; RELEASE is then the fast part) |
| TRUE PEAK | Off / 2x / **4x (default, D3)** oversampled detection (4x holds the true peak within 0.1 dB of the ceiling for content up to 20 kHz) |

- **How it works:** the gain comes from a sliding-window peak over the lookahead and is smoothed so it never overshoots. A final safety clip catches anything left.
- **Makeup:** after the safety clip the output is multiplied by 1 / ceiling, following the smoothed ceiling, so limited peaks land on 0 dBFS (true peak within 0.1 dB of it with TRUE PEAK 4x). Switching the LIMIT block off drops the level by the ceiling.
- **Level in volts:** what 0 dBFS means at the jack depends on the codec's output level, which Gate 0 measures.

## Spectrum scope

A small real-time spectrum analyser of the **final output**, after the limiter, drawn against a **reference trace**: something to aim the EQ and compression at during a live set.

**Since M7** the scope is the **MATCH** page and its reference is the current **target** (carried by the preset, or picked on MATCH from built-in targets measured on the host from the reference tracks): the reference slots R1-R4, FROM, AVG TIME and NORMALISE are retired, and the analyser's 8 s average feeds the tone targets (LOW, MID, HIGH, TILT) that the knobs show. **Since 2026-12-13** MATCH is a plain list (TARGET, MATCH): the plot page, its views, freeze and the on-module take are gone (the user: too fiddly); TONE still draws the spectrum against the target. The sections below are the M4 design, kept for its measurements; [UX.md](UX.md) and [plans/TARGETS.md](plans/TARGETS.md) describe the page as built.

### What it shows

```
R2 OVERLAY   L+1.5 M-0.5 H-2.0         <- header, 4x6 font (32 characters across)
    ▂▄▆█▇▆▅▄▃▃▂▂▂▂▁▁▁▁▁▁▁              <- live: filled
·  ·  ·  ·  ·  ·  ·  ·  ·  ·  ·  ·     <- reference: dotted, inverts what it crosses
20 Hz         1 kHz          20 kHz    (log frequency, no axis labels on screen)
```

- **The whole 128 x 32 screen** on its own SCOPE page: 128 columns, one per 1/13 octave from 20 Hz to 20 kHz (log frequency). The header uses libDaisy's small 4x6 font (32 characters, 7 pixels with a gap), leaving a 25-pixel-high plot.
- **Live trace**: drawn filled. Each column rises fast and falls slowly (about 20 dB/s, set by FALL), so it reads like a meter rather than flicker.
- **Reference trace**: drawn as a dotted line that inverts the pixels it crosses, so it stays visible where it passes through the filled live trace.
- **View modes:**

| Mode | Shows |
|---|---|
| OVERLAY | The live trace and the reference on the same axes |
| DIFF | The live trace minus the reference, around a centre line. **Flat means matched**: the clearest "aim for this" view on a tiny screen |
| AVERAGE | A long-term average (3-10 s, set by AVG TIME) in place of the live trace. A mix's tonal balance is a long-term thing, and this view ignores the moment-to-moment drum hits |

- **Band readout** in the header: the average difference from the reference, in dB, in the **same three bands as the compressor** (split at the crossover frequencies), e.g. `L +1.5 M -0.5 H -2.0`. That points straight at which band's EQ or compression to move.
- **Slope tilt** (0, 3 or 4.5 dB per octave, default 4.5). Mixes fall off towards the top, so without tilt the plot is all low end. With it, a well-balanced mix looks roughly flat, as in most mixing analysers. The same tilt applies to the reference, so comparisons are unaffected.
- **Range:** 24, 36 or 48 dB over the 25 pixels.
- **Channel:** MONO (L+R) by default, or L, R, MID or SIDE. SIDE against a reference shows width drifting.
- **Hold:** holding the right encoder on the SCOPE page freezes the display, to read a moment.

### Reference traces

| Source | How |
|---|---|
| **CAPTURE** | Records the long-term average of the output over AVG TIME and stores it in one of **4 reference slots**. Capture during the part of the set that sounds right, then aim for it later |
| **CAPTURE INPUT** | The same, but taken from the input before the chain. Play a reference track into Pollen and capture it, then aim your own mix at it |
| **Preset curves** | A few generic slopes to start from (e.g. flat after tilt, a little warmer, a little brighter). Plain starting points; they don't claim to represent any genre |

**Level matching:** with NORMALISE on (the default), the reference is level-matched to the live signal over 100 Hz-5 kHz before comparing. The trace then shows a difference in tonal shape, not in loudness, since loudness is the limiter's job.

**On the EQ page** the same live trace and the current slot's reference sit behind the EQ curve, so the EQ can be steered towards the target without switching pages.

**Storage:** each trace is 128 values. All four slots fit in a few hundred bytes of the QSPI settings area, saved with the settings and kept across power cycles.

**CV out option:** each band's difference from the reference as a CV (±5 V for ±10 dB), so the drift can drive something else.

### How it works

- **Capture:** the audio callback copies the mono (or chosen) output into a ring buffer in SRAM: 48 samples a block, negligible cost. Everything else happens in the **main loop**, never in the audio callback, so the scope can't cause audio dropouts.
- **Two-resolution FFT:**
  - One 1024-point FFT at 48 kHz (47 Hz per bin) for the columns above about 400 Hz.
  - One 1024-point FFT on the signal decimated by 8 (6 kHz rate, about 6 Hz per bin) for the columns below.
  - A single FFT can't do both: at 47 Hz per bin, the bottom two octaves would have only one or two bins across 25 columns.
- **Window:** Hann, 50% overlap, about 20 frames a second.
- **Library:** CMSIS-DSP's `arm_rfft_fast_f32`. libDaisy ships its headers but doesn't compile the library, so Pollen compiles the few source files it needs.
- **Columns:** each column takes the power of the bins in its band, smoothed over 1/6 octave, converted to dB, tilted, then given the meter ballistics.
- **Cost:** about 0.1 ms per 1024-point real FFT on the M7, so two FFTs at 20 frames a second come to well under 1% of the CPU (to be measured).

### The screen is the bottleneck

libDaisy's SSD1306 transport sends **each byte as its own I2C transaction**, so a full frame takes over 10 ms. The spectrum changes every frame, so every frame is a full frame.

The fix is a burst transport in `kali.h` that sends each 128-byte page as one I2C transaction. That's about 5 ms a frame at 1 MHz, with less bus traffic to leak into the audio as buzz. A DMA transport later would take it off the CPU altogether. The burst transport is a small change and is worth doing in M1 (see ROADMAP.md), because every screen benefits.

## Presets and the saved state

| | |
|---|---|
| **Factory presets** | 8 whole-mix starting points in the firmware, read-only (F1-F8): the mastering chain, glitch settings, block on/off and knob BASEs. Candidates CLEAN, GLUE, PUNCH, WARM, BRIGHT, LOUD, SPLIT (a different character per band), LIVE; tuned by ear at the very end (M9), after the hardware optimisations |
| **User presets** | 16 slots in QSPI (U1-U16), saved and loaded from the PRESETS page with the three-turn confirm. No typed names in v1.0 |
| **What a preset holds** | The sound and, since M7, its **target** (a reference's spectrum, loudness, crest, width and per-band gain reduction; 37 extra pairs, ids from 0x7F00). Not SYSTEM, CLOCK setup, CV out routing or the scope's display settings, so a preset never breaks the patch around it. PRESETS → TAKE loads ALL, the SOUND only or the TARGET only |
| **Loading** | One command between blocks: values glide, switched settings crossfade. Knobs add to the preset's BASE values, so nothing jumps |
| **Autosave and power-up** | The whole state is saved 3 s after the last edit (a 6-sector ring, safe against power cuts) and restored at power-up, then the output fades in. SYSTEM → BOOT can start from a preset or INIT instead; holding the left encoder at power-up starts from defaults |

## Panel mapping

The 8 big knobs carry CV, so they get the performance controls. The minis have no CV, so they get the set-and-forget ones.

**A knob reaches extremes.** Each knob adds to its parameter's BASE (set on the page) across the whole of its travel, and a control on a knob gets a wide range: the far end of the knob should be obviously audible, even when it is more than a mastering engineer would use. Pages keep mastering-sensible ranges for everything that isn't on a knob.

Since M7 (the user, 2026-12-12; [plans/TARGETS.md](plans/TARGETS.md)) the mastering knobs each move one thing a target can measure, and hold the left encoder (SHIFT) for a second setting on each big knob:

| Control | Function | Range of the knob | SHIFT + the knob |
|---|---|---|---|
| K1 | **TYPE**: the ten glitch types, then RANDOM | Wraps from the BASE | GRID |
| K2 | **VARIATION**: the type's one amount | 0-100% | DECAY, then PITCH down |
| K3 | **LOW** shelf | ±12 dB about the BASE (centre = BASE) | HPF |
| K4 | **MID** bell | ±12 dB about the BASE | MID FREQ |
| K5 | **HIGH** shelf | ±12 dB about the BASE | TILT |
| K6 | **COMP**: drive into all bands | 0-36 dB | BALANCE (drive tilted high against low) |
| K7 | **SATURATION** drive | 0-48 dB | SAT MIX |
| K8 | **WIDTH**: side gain before the limiter | 0-200% about the BASE | GLITCH FILTER |
| Mini L | **IN**: the input level | Silent under 2%, then -48 to +12 dB, unity at 80% (IN TRIM's BASE adds) | |
| Mini R | **LIMIT**: drive into the limiter | 0-30 dB | |
| FREEZE + gate | **GLITCH**, while held | | |
| SYNC + gate | **CLOCK** in (tap tempo only with nothing patched) | | |
| Left encoder | Pages; held, SHIFT; SHIFT + a turn, HOME | | |
| Right encoder | Settings | | |
| Both encoders held | Nothing: no UPDATE in the UI (the Patch SM's RESET + BOOT reach the bootloader), so a performance can't fall into it | | |

There is no output level knob: the limiter's ceiling is made up to 0 dBFS, so OUTPUT is a SYSTEM setting (DETAIL, 0 dB). Until M7 the map was K1 IN TRIM, K2 CHANCE, K3 TYPE, K4 VARIATION, K5 DECAY / PITCH, K6 COMP, K7 SAT, K8 LIMIT, mini L TILT, mini R OUTPUT.

GRID (repeat length) is on SHIFT + K1 since M7 (ROADMAP D7).

**Pages, controls and screens:** see [UX.md](UX.md), which is the authority for the page ring, each page's parameters, the encoder and button behaviour, KNOB POP and how BYPASS is shown.

**Outputs** (defaults, each reassignable like KALI SMASH's CV OUTS page):

| Out | Default |
|---|---|
| CV 1-3 | Gain reduction of the low, mid and high bands |
| CV 4 | Limiter gain reduction |
| CV 5 | Repeat envelope, rising and falling with each repeat |
| CV 6 | Random value, stepped on each glitch |
| Clock L | Tempo clock out, re-timed from the clock in |
| Clock R | Gate, high while a glitch is playing. Or an LED meter of limiter gain reduction |

Extra CV sources: band difference from the target (low, mid, high).

**Screen:** HOME shows per-band and limiter gain reduction bars, in/out level, BPM, the grid position, and the glitch in progress; its MATCH view shows how far each mastering knob is from its target.

## Latency

| Stage | Delay |
|---|---|
| Audio blocks | ~2 ms (two 1 ms blocks) |
| Saturation oversampling | 0.83 ms (40 samples: linear-phase filters plus the curve's anti-aliasing) |
| Limiter lookahead | 1-5 ms |
| **In to out** | **~4-8 ms** |

That's fine at the end of a chain. The effect on the clock out:

- The tempo clock out leaves at once, but glitch audio comes out a few ms behind it.
- A **CLOCK OUT DELAY** setting can line the two up.
- Advancing audio isn't possible, so a short lookahead is the default (1.5 ms).

The scope trails the audio by about 50 ms (FFT length plus screen frame), which is fine for a balance display.

## CPU and memory budget (estimates)

At 480 MHz and 48 kHz there are about 10,000 cycles per stereo sample.

| Block | Cycles per stereo sample |
|---|---|
| Glitch engine (record, 2 read heads, crossfades, repeat filter) | 250-400 |
| EQ (5 filters x 2 channels) | 150-250 |
| Crossovers (2 x LR4 + allpass compensation, 2 channels) | 250-350 |
| 3-band compressor detectors (FET/OPTO models, fast log/exp) | 400-700 |
| Saturation at 4x (halfband up/down + curve) | 600-900 |
| Limiter (lookahead line, sliding max, smoothing) | 100-200 |
| True-peak detection, if on | 300-400 |
| Meters, CV outs, clock, UI | 150-250 |
| Spectrum scope (main loop: decimation, 2 FFTs at 20 frames/s, columns) | ~50-100 averaged |
| **Total** | **~2,250-3,550 (~25-35% compute; allow up to ~45% for SDRAM stalls)** |

**Emulator count (M2, after the optimisation pass):** the mastering chain alone comes to about 2,500-3,300 cycles per stereo sample with the settings still and up to 4,000 with every parameter moving, at KALI SMASH's calibration of 1.6 cycles per instruction (41-51% and 65% of the CPU), against the 1,550-2,500 estimated above for the same blocks. Before the pass it was 3,900-5,300. Per-block figures and where the time goes: `docs/notes/M2.md`. The DWT measurement in M3 replaces both.

**Measured on the module (M3, 2026-12-10).** The DEBUG page's DWT cycles, peaks over a minute at the worst-case settings (M/S, OPTO in every band, SC HPF, TUBE at full drive, 5 ms lookahead, TRUE PEAK 4x):

| Stage | Peak share of the CPU | Cycles per stereo sample (of 10,000) |
|---|---|---|
| IN (IN TRIM, gate) | 1.1% | ~110 |
| EQ | 4.7% | ~470 |
| 3-band compressor (crossovers, detectors, gain) | 28.4% | ~2,840 |
| Saturation at 4x | 17.0% | ~1,700 |
| Limiter (TRUE PEAK 4x), OUTPUT, bypass paths | 8.8% | ~880 |
| **The engine** (sum of the stage peaks) | **60.0%** | ~6,000 |
| **The callback** (engine, controls, commands, scope feed), peak | **65%** | |

Inside M3's budget (75% peak). The compressor is the largest stage: with the glitch engine to come (M6), it is the first place to look if headroom runs short.

**Memory:**

- Record buffer: 30 s of stereo float at 48 kHz = 11.5 MB of SDRAM.
- Scope ring buffers and FFT work areas: about 20 KB of SRAM.
- Everything else fits in on-chip RAM.

**Caching:** SDRAM reads go through the data cache. Read heads step through the buffer in order, a block at a time, so they're cache-friendly.

**Verification:** these numbers will be measured with the Cortex-M7 cycle counter (DWT) on the module in M3 (see ROADMAP.md), not trusted.

## Gate 0: what the hello-world tests must show

| Hello-world test | Must show | Feeds into |
|---|---|---|
| AUDIO: THRU, peaks, clip counts | Clean passthrough. **Measure** the input level in volts that reads 0 dBFS, and the output level at 0 dBFS | Input trim range, limiter ceiling in volts |
| PANEL: SYNC and FREEZE counts | Every press and gate counted | Trigger and clock input |
| KNOBS with CV patched | Knob x CV behaves as specified | Modulation ranges |
| CV OUT at fixed voltages | Measured voltage at ±5 V (calibration) | Gain reduction and reference-difference CV scaling |
| CLOCK: BLINK | Clean gate outs | Tempo clock out |
| HELLO: CPU | Baseline load | Headroom check |

**To add to hello-world before the relevant phase:**

- **CLOCK IN page** (M0): BPM and jitter measured from a clock on SYNC, at each PPQN.
- **SCREEN timing** (M0): the time per full frame with the burst I2C transport, and a check for screen buzz in the audio while the screen redraws constantly.

## Build plan

See [ROADMAP.md](ROADMAP.md) (re-planned 2026-12-13): milestones M0-M9, each with "done when" checks. In short:

1. Hardware gate, foundations, the mastering DSP offline and on the module (**v0.1**, done).
2. Analyser, clock, glitch engine and the target-first controls (M4-M7 part 1, done).
3. A catch-up on the module for everything since v0.1 (**v0.4**, released 2026-12-30).
4. MIDI and the last UX pieces (the CV page came early, in v0.4) (**v0.5** beta).
5. Hardening (**v0.9**).
6. Factory presets with targets, polish and release (**v1.0**).

## Testing

**Offline harness**: the same DSP code compiled on a computer, with these checks:

- **Crossovers:** with all bands at unity, the bands sum flat to within ±0.1 dB, with a phase-only response.
- **Compressors:** static curves (threshold, ratio, knee) and attack/release times measured against spec. OPTO's slower recovery after long compression is visible.
- **Limiter:** never exceeds the ceiling, including true peak measured at 4x, across a corpus of test material and torture signals.
- **Glitches:**
  - Every type stays finite and bounded.
  - Splices are click-free (no burst above 4 kHz at the splice beyond a threshold), except at the deliberate low SMOOTH settings.
  - Repeat lengths are sample-accurate against a synthetic clock.
- **Scope:**
  - A sine at each of several frequencies peaks in the right column (±1).
  - Pink noise reads flat (±1.5 dB) with 3 dB/octave tilt.
  - Capturing a signal as the reference and then playing the same signal gives a DIFF within ±0.5 dB everywhere.
  - The low-band and high-band FFTs join without a step at the crossover column.
  - The harness also renders the 128 x 32 screen to a PNG, so the layout can be judged without a module.
- **Bypass:** nulls against the latency-matched dry signal.

**On hardware:** the CPU worst case via the DWT cycle counter; clock-follow accuracy against a reference clock; screen frame time; listening tests.

## Licence

Pollen is noncommercial. That widens what it can use:

- **KALI SMASH code** (PolyForm Noncommercial 1.0.0) can be reused. Useful parts: the halfband oversampler and its coefficient generator, the fast log/exp, the settings and preset storage in QSPI, and the CV out source system. Conditions:
  - Pollen must also be distributed noncommercially.
  - Keep its `Required Notice:` line.
  - Include or link its licence.
  - Credit Bribery's KALI SMASH.

  The simplest way to stay consistent is to license Pollen itself under **PolyForm Noncommercial 1.0.0** too.
- **MIT and Apache 2.0 sources**, with their notices: libDaisy, DaisySP's MIT core, Mutable Instruments (whose Clouds/Beads granular code is useful for FREEZE), Airwindows, and CMSIS-DSP (Apache 2.0) for the FFT.
- **DaisySP's LGPL modules** are allowed in noncommercial use, but LGPL still has conditions when binaries are shared (users must be able to relink). Pollen avoids them unless one is clearly worth it.
- **GPL code** (e.g. CHOWTape) would make the whole firmware GPL, which clashes with PolyForm. Ideas only, no code.

## Still open

1. **Factory targets**: each factory preset gets the target of the reference it is tuned on (M9); the built-in FLAT / WARM / BRIGHT curves as TAKE TARGET choices are still to build.
2. **TRANSIENTS trigger**: in the first release, or later?

## References

| Topic | Source |
|---|---|
| Compressor detector design | D. Giannoulis, M. Massberg, J. D. Reiss, "Digital Dynamic Range Compressor Design: A Tutorial and Analysis", JAES 60(6), 2012 |
| Vactrol dynamics | J. Parker, S. D'Angelo, "A Digital Model of the Buchla Lowpass-Gate", DAFx 2013 |
| Analog-matched EQ | M. Vicanek, "Matched Second Order Digital Filters", 2016 |
| Filter cookbook | R. Bristow-Johnson, "Audio EQ Cookbook" |
| Tape hysteresis | J. Chowdhury, "Real-time Physical Modelling for Analog Tape Machines", DAFx 2019. Ideas only; the CHOWTape code is GPL |
| FET compressor behaviour | Universal Audio 1176 manuals and published measurements (behaviour, not circuits) |
| Beat repeat behaviour | Ableton Live's Beat Repeat (a feature reference, no code) |
| FFT | Arm CMSIS-DSP `arm_rfft_fast_f32` (Apache 2.0), in `lib/libDaisy/Drivers/CMSIS-DSP` |
| Hardware facts | `docs/HARDWARE.md` |
