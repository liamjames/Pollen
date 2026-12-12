# Target-first UX: the whole module

A plan, not built. It widens [MATCH.md](MATCH.md) (approved 2026-12-12) from the knobs to every page and menu. The user (2026-12-12):

> This should be a design philosophy for the module mastering chain, as fiddling with granular settings is impossible live on such a tiny screen. Presets include a reference spectrum and multi-band RMS target. POLLEN listens to input and calculates rolling targets for limiter, multi band compressor, EQ (low/high shelf, low, med, high bands, tilt). Knobs (apart from glitch) are designed to quickly match input audio to output, but put control in the hands of the user. Shift options can be used for secondary effects. Menu settings are for creative options (e.g. compression type, attack and release, saturation type) but not for anything that would need fine-tuning during a performance.

Revised the same day with the user's knob map (below: glitches held on the button, no CHANCE knob; K2 VARIATION, K3 TYPE; K4 and K5 EQ; mini L the input level).

Screens: [all-targets.png](../ux/plan/targets/all-targets.png) (14, `python3 tools/ux_targets.py`), plus MATCH.md's 12 ([all-match.png](../ux/plan/match/all-match.png)).

![Target-first screens](../ux/plan/targets/all-targets.png)

## The four rules

| Rule | What it means on the module |
|---|---|
| **A preset is a sound and a target** | Each preset holds its settings *and* a target: the reference spectrum, the three-band RMS balance, the crest (peak to loudness), the loudness range per band and the width. Loading a preset gives you both |
| **Pollen works out the targets as it listens** | Every 250 ms, from the last 8 s of the input running through the chain, Pollen works out where each mastering knob would have to sit to meet the target. These are the **rolling targets**. They're shown and never applied unasked |
| **The knobs match, the hands decide** | Each mastering knob (and its shift layer) moves one thing the target can measure, and its touch view shows the target (tick, value, `UP` / `DOWN`, `MATCH`). The glitch knobs stay as they are |
| **Menus are for creative choices** | Pages keep what you'd *choose* (character, attack, release, ratio, saturation type, frequencies, glitch type), not what you'd have to *trim* live (thresholds, gains, makeup, ceilings). The trims are the knobs' BASEs, which MATCH and the targets look after. Every setting stays reachable with **DETAIL** on (SYSTEM), for building presets at home |

## Targets and the knobs

The knob map is the user's (2026-12-12, after MATCH): "Instead of chance, glitches should be momentary by holding the top button. K2 should control glitch variation which would vary by type, K3 can remain glitch type. K4 and K5 can be used for EQ, freeing up mini L to control input volume (full right should be +12 dB, full left silent)."

Nine rolling targets. How each is found is in MATCH.md (Which knobs a reference can predict). The tone targets are fitted in order, so each knob has one job and the targets stay steady: TILT on the broad slope (200 Hz-5 kHz), then the two shelves on what's left at the ends, then MID on what's left in the middle.

| Control | Turn | Target | Hold an encoder + turn (SHIFT) | Target |
|---|---|---|---|---|
| **FREEZE button** | **Glitch while held** (momentary, waits for QUANTISE); its gate jack the same | | | |
| **K1** | **LOW** (low shelf, centred on BASE) | Low band against the mid | **HPF** (a sub-cut sweep, OFF to 300 Hz) | none |
| **K2** | **VARIATION**: what it does depends on the type (UX.md's per-type table) | (glitch) | **DECAY / PITCH** (was K5: DECAY to full over the first half, then PITCH down) | (glitch) |
| **K3** | **TYPE** | (glitch) | **GRID** | (glitch) |
| **K4** | **MID** (bell gain at MID FREQ, centred on BASE) | Mid band against its neighbours | **MID FREQ** (a sweep of the bell, 100 Hz-8 kHz) | none |
| **K5** | **HIGH** (high shelf, centred on BASE) | High band against the mid | **TILT** | The broad slope |
| **K6** | **COMP** (drive into all bands) | Loudness range | **BALANCE**: drive tilted between the low and high bands (mid as the pivot) | Low band's loudness range against the high band's |
| **K7** | SAT DRIVE | none (colour) | **SAT MIX** | none |
| **K8** | **LIMIT** | Crest (peak to loudness) | **WIDTH** (side against mid, 0-200%; new, see below) | The side-to-mid energy of the target |
| **Mini L** | **IN**: the input level, fully left silent, fully right +12 dB | The level the presets expect (-18 dBFS RMS to start, fixed in M9) | (no shift: the minis have no CV and stay set-and-forget) | |
| **Mini R** | OUTPUT (as now) | none (the rig's level) | | |

- **Glitches:** the button is the trigger, held for as long as you want the glitch (MOMENT, the default since M6). CHANCE leaves the knobs, and so does ONE SHOT's need for a knob. CHANCE, TRIGGER (ONE SHOT) and LENGTH stay on the GLITCH page with DETAIL on (CHANCE at 0 by default), so F8 LIVE's auto-glitch can still be built; drop them entirely if you'd rather (P8).
- **IN on mini L:** silent below 2% of the travel (under the knob's noise), then -48 dB to +12 dB in even dB steps, unity at 80% (about two o'clock). IN TRIM's BASE stays in SYSTEM with DETAIL on, as an offset for a very hot or quiet source, 0 by default. This replaces MATCH.md's SET LEVEL: the mini's target tick shows the level, and the hand sets it. The input gate still keys before it (fix list F3).
- **EQ on three big knobs** (LOW, MID, HIGH, DJ-style, each with a target and CV) is what the three-band RMS target needs; TILT moves to SHIFT + K5, where it still has its target. The shifts on K1 and K4 are the performance sweeps (HPF, MID FREQ): secondary effects, no targets.
- **GRID** gets a knob at last (SHIFT + K3); D7 / G3 kept it page-only for want of one.

**WIDTH** is the one new piece of DSP: a mid/side gain on the side signal before the limiter (smoothed, about 20 instructions a sample, under 0.1% of the CPU). A reference's side energy is something the scope already measures (CHANNEL SIDE), and width drifting is one of the things a small PA mix and a club mix differ in.

### SHIFT

- **Hold either encoder** and turn a knob: the knob moves its shift parameter. Header: `SHIFT`, outlined, while the encoder is held (on HOME it takes the preset name's place). The touch view shows the shift parameter, with its target if it has one.
- If a knob moved while the encoder was down, letting go does nothing (no click, no 0.8 s hold action). Otherwise the encoder works exactly as now.
- **No jumps either way.** While SHIFT is held, the primary parameter stays where it was, and the knob moves the shift parameter by as much as it travels (relative, from its BASE). On release the primary's BASE takes up the knob's move, so the primary carries on from the value it had (it keeps its value; its BASE has shifted). MATCH resets BASEs anyway.
- CV on a knob's jack always drives the primary parameter.
- Why not a panel button: each shares its input with its jack, and the hardware can't tell a press from a gate (HARDWARE.md). FREEZE is now the glitch, held; SYNC with a clock patched would merge into the clock and break the lock, which is when you're performing. The encoders are the only buttons that are always free (decision P1).

## Presets carry their target

| | Today | Proposed |
|---|---|---|
| A preset holds | The sound (no scope or reference) | The sound **and** its target (about 150 bytes more; a user slot has 2 KB) |
| Reference slots | R1-R4 in sector 14 | **Retired.** Captures go into the current target; SAVE keeps it with the sound in U1-U16 |
| Capturing | Into a slot | **Replaces the current target** (the preset shows `*`, as for any edit). CAPTURE `IN` / `OUT`, 10 s, as in MATCH.md |
| PRESETS page | SLOT, LOAD, SAVE | SLOT, **TAKE** (`ALL` / `SOUND` / `TARGET`), LOAD, SAVE. `TARGET` loads another preset's target with your sound as it is; `SOUND` keeps the target you have |
| Factory F1-F8 | Character presets tuned on the eight R5 references (R6) | The same, each now carrying the target of the reference it was tuned on (M9). Loading PUNCH gives PUNCH's sound and a target that suits it; `TAKE TARGET` borrows any other one's |
| Built-in curves FLAT / WARM / BRIGHT | FROM values | `TAKE TARGET` choices at the end of SLOT's list (tone only: no dynamics) |

This replaces R6's split ("character presets, genre targets in SCOPE's slots"): genre targets now live in the presets themselves (decision P2).

## Pages and menus

### The ring

```
 HOME ─ MATCH ─ GLITCH ─ CLOCK ─ TONE ─ COMP ─ SAT ─ LIMIT ─ PRESETS ─ CV ─ MIDI ─ KNOBS ─ SYSTEM
```

- **MATCH** is SCOPE renamed (it's where targets come from and get applied). **TONE** is EQ renamed (`EQ` stays its tag); `TON` in the tab strip.
- **PRESETS** moves from the far end to sit after the sound pages, since loading a target is now part of playing. CV, MIDI, KNOBS and SYSTEM are the rig pages at the end.
- Still 13 pages, no submenus.

### What each page shows

DETAIL **off** (the default) shows the creative items; **on** shows everything, as today. The footer's `n/N` counts what's shown.

| Page | DETAIL off: creative | Added with DETAIL on |
|---|---|---|
| HOME | Views: METERS, BIG, **MATCH** (eight targets; IN's is on its touch view) | |
| MATCH | TARGET (whose target is in use: `P3 PUNCH*  IN 10S`), CAPTURE, MATCH (three turns), VIEW | SOURCE, CHANNEL, TILT, RANGE, FALL |
| GLITCH | TYPE, GRID, QUANTISE, MIX MODE, FILTER, CRUSH, RANDOM | SMOOTH, FILTER AMT, LENGTH, TRIGGER, CHANCE, and the knobs' BASEs (VARIATION, DECAY) |
| CLOCK | INT BPM, DOWNBEAT, CLK OUT | PPQN, BAR LEN, OUT DELAY |
| TONE (EQ) | HPF, LOW FREQ, MID FREQ, MID WIDTH, HIGH FREQ (HPF and MID FREQ are also on SHIFT + K1 and K4). The plot also draws the **targets' curve** dotted: the gap to the solid curve is what LOW / MID / HIGH / TILT are asking for | HPF SLOPE; LOW, MID, HIGH and TILT BASEs |
| COMP | BAND, CHARACTER, RATIO, ATTACK, RELEASE, STEREO (6, was 14) | THRESHOLD, KNEE, MAKEUP, SOLO, MUTE, XOVER LO, XOVER HI, SC HPF |
| SAT | TYPE, MIX | DRIVE BASE, OUTPUT |
| LIMIT | RELEASE, LOOKAHEAD | CEILING, TRUE PEAK, LIMIT BASE |
| PRESETS | SLOT, TAKE, LOAD, SAVE | |
| CV, MIDI, KNOBS | As planned (rig pages) | |
| SYSTEM | BYPASS, **DETAIL**, GATE, BRIGHTNESS, SAVER, BOOT, INIT ALL | IN TRIM BASE (an offset under mini L), DEBUG PAGE |

- **MAKEUP gets an AUTO value** at the bottom of its range, and AUTO is the default: each band's makeup follows its own average gain reduction (slow, 3 s), so compressing harder doesn't drop a band and the band balance stays with the EQ knobs. It's the OUT DELAY AUTO pattern (`flag::kAutoAtMin`). A number is still there with DETAIL on. The compressor rule holds: the same on every character, and nothing is overridden behind the user's back (P6).
- **BAND = ALL** stays on COMP. With fewer items it's quicker: CHARACTER, RATIO, ATTACK and RELEASE for all three bands are four turns.
- **Nothing is removed.** DETAIL hides items; it doesn't reset them. Presets keep every value.

## Rolling targets

| | |
|---|---|
| Listens to | The chain's own signals: the EQ's output for tone and width, the compressor's input per band, the limiter's input. Targets are worked out from what the knob doesn't change, so they don't run after the hand (MATCH.md) |
| Window and rate | The last 8 s, every 250 ms. Frozen while a targeted knob moves and for 3 s after. `MEASURING` after a change, until 3 s of programme |
| Ignores | Windows more than 20 dB under the loudest of the last 8 s; glitches while they play; a closed input gate |
| Shown | The touch view (tick, value, direction, `MATCH`); HOME's MATCH view (eight, two columns: tone left, dynamics and width right; IN's level only in its touch view); TONE's dotted targets' curve |
| Applied | Only by you: turning knobs; MATCH (three turns, sets every BASE so the knobs where they sit land on their targets, 10 s undo; not IN, whose ends are fixed). No continuous following (MATCH.md, Automation) |

## What changes from earlier decisions

| Earlier | Now |
|---|---|
| UX.md: presets hold the sound, not the scope's references | Presets hold the sound and its target (scope *settings* still stay out) |
| R6: genre targets in SCOPE's slots | In the presets; R1-R4 retired |
| G3 / D7: GRID page-only, no knob | GRID on SHIFT + K3 |
| M6 knobs: K2 CHANCE, K4 VARIATION, K5 DECAY / PITCH | K2 VARIATION, DECAY / PITCH on SHIFT + K2, CHANCE page-only (DETAIL); glitches held on the button |
| MATCH.md T1: K1 LOW, IN TRIM to SYSTEM with SET LEVEL; TILT on mini L | K1 LOW, K4 MID, K5 HIGH, TILT on SHIFT + K5; IN on mini L (silent to +12 dB) with a level target; SET LEVEL dropped |
| MATCH.md T2: HOME MATCH with four rows | Eight targets in two columns |
| MATCH.md T4: REF with R1-R4 and curves | TARGET (the preset's), curves via TAKE |
| UX.md page ring | MATCH and TONE renamed; PRESETS after the sound pages |

## Where it goes

All of it is **M7, part 1** in place of MATCH alone (after PRs 9 and 10 and M4's module checks, before the CV page and MIDI). M7 grows from M to L. The order inside it:

| Step | What | Checked by |
|---|---|---|
| 0 | M4's module checks | The module |
| 1 | Targets: measurement, `core/match.h`, all eight solvers (tone fit in order, LIMIT, COMP and BALANCE, WIDTH), the target record | Host: MATCH.md's predictor checks, plus HIGH, MID and WIDTH within 0.5 dB on the corpus |
| 2 | Presets v2 (sound + target), TAKE, R1-R4 retired (their contents offered as user presets on first boot), factory targets as placeholders until M9 | Host: round trip, power-cut tests as for presets today |
| 3 | The knob map (K2 VARIATION, K4 MID, K5 HIGH, mini L IN), SHIFT (either encoder), the eight shift parameters, BASE take-up, WIDTH (DSP, click test) | Host: no jump on shift or release (`run::ClickResidual`), encoder actions suppressed after a shifted turn |
| 4 | Pages: DETAIL, the creative lists, MAKEUP AUTO, the ring order and names, TONE's targets' curve, HOME MATCH (8), MATCH page | `make screens` against the mock-ups |
| 5 | Docs: UX.md, SCOPE.md, the manual (PR 10's chapters), LABELS.md (new stickers for K1, K2, K4, K5, mini L and the shift legend), the MIDI default map | |
| 6 | The match drill on the module (MATCH.md), now with all eight targets | The module |

**Done when** (replacing MATCH's line in ROADMAP M7): the match drill brings every band within ±1 dB, PLR within 1 dB and width within 10% in under a minute from HOME; DETAIL off leaves no page with more than 9 items; SHIFT never moves a parameter that isn't the shifted one; old presets load (with no target: `NO TARGET` until one is captured or taken).

## Decisions

| ID | Question | Recommended |
|---|---|---|
| P1 | SHIFT = hold either encoder (the panel buttons share their jacks, so SYNC would break a patched clock)? | Yes |
| P2 | Presets carry their target; R1-R4 retire; PRESETS gets TAKE (ALL / SOUND / TARGET); F1-F8 carry their reference's target? | Yes |
| P3 | DETAIL in SYSTEM, off by default: pages show creative items only, every setting stays reachable? | Yes |
| P4 | The shift layer as in the table: HPF, DECAY / PITCH, GRID, MID FREQ, TILT, BALANCE, SAT MIX, WIDTH (new DSP); none on the minis? | Yes |
| P5 | The ring: SCOPE → MATCH, EQ → TONE, PRESETS after LIMIT? | Yes |
| P6 | MAKEUP AUTO per band, the default? | Yes |
| P7 | All of this as M7 part 1 (M7 grows to L), before CV and MIDI? | Yes |
| P8 | CHANCE, ONE SHOT and LENGTH kept on the GLITCH page behind DETAIL (CHANCE 0 by default), or removed? | Kept behind DETAIL |
| P9 | Mini L's taper: silent under 2%, then -48 to +12 dB, unity at 80%? | Yes |
