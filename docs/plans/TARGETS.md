# Target-first UX: the whole module

**Approved (the user, 2026-12-12): P1-P10 as recommended.** Not built yet; it is M7 part 1. It widens [MATCH.md](MATCH.md) (approved 2026-12-12) from the knobs to every page and menu. The user (2026-12-12):

> This should be a design philosophy for the module mastering chain, as fiddling with granular settings is impossible live on such a tiny screen. Presets include a reference spectrum and multi-band RMS target. POLLEN listens to input and calculates rolling targets for limiter, multi band compressor, EQ (low/high shelf, low, med, high bands, tilt). Knobs (apart from glitch) are designed to quickly match input audio to output, but put control in the hands of the user. Shift options can be used for secondary effects. Menu settings are for creative options (e.g. compression type, attack and release, saturation type) but not for anything that would need fine-tuning during a performance.

Revised the same day with the user's knob map (below: glitches held on the button, no CHANCE knob; K1 TYPE, K2 VARIATION; K3, K4 and K5 the EQ together; mini L the input level) and SHIFT on the **left encoder**, whose press then does nothing else (block on/off and the jump to HOME move). Last: "module does not need to attenuate output as long as it isn't clipping. Mini R can be limiter, freeing up K8 for something else." So mini R is LIMIT and K8 is WIDTH. And on the glitch (PR 9 approved): "effects will need to be tweaked when changed to momentary (button held) behaviour so that they work well with a single variable and don't need their own menu screen." So the GLITCH page goes; see [The glitch, held](#the-glitch-held).

Screens: [all-targets.png](../ux/plan/targets/all-targets.png) (20, `python3 tools/ux_targets.py`), plus MATCH.md's 12 ([all-match.png](../ux/plan/match/all-match.png)).

![Target-first screens](../ux/plan/targets/all-targets.png)

## The four rules

| Rule | What it means on the module |
|---|---|
| **A preset is a sound and a target** | Each preset holds its settings *and* a target: the reference spectrum, the three-band RMS balance, the crest (peak to loudness), the loudness range per band and the width. Loading a preset gives you both |
| **Pollen works out the targets as it listens** | Every 250 ms, from the last 8 s of the input running through the chain, Pollen works out where each mastering knob would have to sit to meet the target. These are the **rolling targets**. They're shown and never applied unasked |
| **The knobs match, the hands decide** | Each mastering knob (and its shift layer) moves one thing the target can measure, and its touch view shows the target (tick, value, `UP` / `DOWN`, `MATCH`). The glitch knobs stay as they are |
| **Menus are for creative choices** | Pages keep what you'd *choose* (character, attack, release, ratio, saturation type, frequencies, glitch type), not what you'd have to *trim* live (thresholds, gains, makeup, ceilings). The trims are the knobs' BASEs, which MATCH and the targets look after. Every setting stays reachable with **DETAIL** on (SYSTEM), for building presets at home |

## Targets and the knobs

The knob map is the user's (2026-12-12, after MATCH): "Instead of chance, glitches should be momentary by holding the top button. K2 should control glitch variation which would vary by type, K3 can remain glitch type. K4 and K5 can be used for EQ, freeing up mini L to control input volume (full right should be +12 dB, full left silent)." Then: "Swap K1 and K3 in your plan so all EQ settings are together." So the glitch is on K1-K2 and the EQ on K3-K5.

Nine rolling targets. How each is found is in MATCH.md (Which knobs a reference can predict). The tone targets are fitted in order, so each knob has one job and the targets stay steady: TILT on the broad slope (200 Hz-5 kHz), then the two shelves on what's left at the ends, then MID on what's left in the middle.

| Control | Turn | Target | Hold the left encoder + turn (SHIFT) | Target |
|---|---|---|---|---|
| **FREEZE button** | **Glitch while held** (momentary, waits for QUANTISE); its gate jack the same | | | |
| **K1** | **TYPE** (the ten, then RANDOM) | (glitch) | **GRID** | (glitch) |
| **K2** | **VARIATION**: what it does depends on the type (UX.md's per-type table) | (glitch) | **DECAY / PITCH** (was K5: DECAY to full over the first half, then PITCH down) | (glitch) |
| **K3** | **LOW** (low shelf, centred on BASE) | Low band against the mid | **HPF** (a sub-cut sweep, OFF to 300 Hz) | none |
| **K4** | **MID** (bell gain at MID FREQ, centred on BASE) | Mid band against its neighbours | **MID FREQ** (a sweep of the bell, 100 Hz-8 kHz) | none |
| **K5** | **HIGH** (high shelf, centred on BASE) | High band against the mid | **TILT** | The broad slope |
| **K6** | **COMP** (drive into all bands) | The preset's gain reduction (P11; was the loudness range, which COMP turned out not to move: `docs/notes/M7.md`) | **BALANCE**: drive tilted between the low and high bands (mid as the pivot) | The low band's gain reduction against the high band's, as the preset has it (P11) |
| **K7** | SAT DRIVE | none (colour) | **SAT MIX** | none |
| **K8** | **WIDTH** (side against mid, 0-200%; new, see below) | The side-to-mid energy of the target | **GLITCH FILTER** (centred: off; left low-pass, right high-pass, on the repeats) | (glitch) |
| **Mini L** | **IN**: the input level, fully left silent, fully right +12 dB | The level the presets expect (-18 dBFS RMS to start, fixed in M9) | (no shift: the minis have no CV and stay set-and-forget) | |
| **Mini R** | **LIMIT** (drive into the limiter, 0-30 dB on its BASE) | Crest (peak to loudness) | | |

- **Glitches:** the button is the trigger, held for as long as you want the glitch. Everything else about a glitch is on K1, K2 and their shifts (and SHIFT + K8's filter); see [The glitch, held](#the-glitch-held).
- **IN on mini L:** silent below 2% of the travel (under the knob's noise), then -48 dB to +12 dB in even dB steps, unity at 80% (about two o'clock). IN TRIM's BASE stays in SYSTEM with DETAIL on, as an offset for a very hot or quiet source, 0 by default. This replaces MATCH.md's SET LEVEL: the mini's target tick shows the level, and the hand sets it. The input gate still keys before it (fix list F3).
- **EQ on three neighbouring big knobs** (K3 LOW, K4 MID, K5 HIGH, DJ-style, each with a target and CV) is what the three-band RMS target needs; TILT moves to SHIFT + K5, where it still has its target. The shifts on K3 and K4 are the performance sweeps (HPF, MID FREQ): secondary effects, no targets.
- **No OUTPUT knob.** The limiter's CEILING is made up to 0 dBFS (M3), so the output never clips and needs no attenuating. OUTPUT stays a SYSTEM setting with DETAIL on (default 0 dB) for a rig that wants less. BYPASS is untouched.
- **LIMIT on a mini** loses its CV jack (the minis have none); its target makes up for the hand being the only way in. **K8 becomes WIDTH**, with CV, which is a target that had no knob of its own. Its shift is the glitch's filter, the one glitch effect left without a knob; say if you'd rather have something else there (P10).
- **GRID** gets a knob at last (SHIFT + K1, under TYPE); D7 / G3 kept it page-only for want of one.

**WIDTH** is the one new piece of DSP: a mid/side gain on the side signal before the limiter (smoothed, about 20 instructions a sample, under 0.1% of the CPU). A reference's side energy is something the scope already measures (CHANNEL SIDE), and width drifting is one of the things a small PA mix and a club mix differ in.

### SHIFT on the left encoder

The user (2026-12-12): hold an encoder as shift "if (and only if) that encoder press isn't needed for a menu function. Left menu click currently used to disable chain, this should be moved." So the **left encoder's press is SHIFT and nothing else**:

| Left encoder | Today | Proposed |
|---|---|---|
| Turn | Change page | Change page (as now) |
| Click | Block on/off (GLITCH, EQ, COMP, SAT, LIMIT); elsewhere back to the first item | **Nothing.** Block on/off is the **first item** on each block page (`ON` / `OFF`, the parameters already exist: `kGlitchOn`, `kEqOn` ...), reached with a right click and a turn, so a stray press can't drop a block mid-set. BYPASS (all of Pollen) stays on SYSTEM |
| Hold | Back to HOME (after 0.8 s) | **SHIFT** for as long as it is held, from the moment it goes down. Back to HOME is now **SHIFT + a left turn** (either way, one detent) |
| Held + knob | | The knob's shift parameter |

The right encoder is unchanged: turn edits, click moves to the next item, hold resets (on MATCH: freeze).

- While the left encoder is down, the header shows `SHIFT`, outlined (on HOME it takes the preset name's place), at once, with no 0.8 s wait. The touch view shows the shift parameter, with its target if it has one.
- **No jumps either way.** While SHIFT is held, the primary parameter stays where it was, and the knob moves the shift parameter by as much as it travels (relative, from its BASE). On release the primary's BASE takes up the knob's move, so the primary carries on from the value it had. MATCH resets BASEs anyway.
- CV on a knob's jack always drives the primary parameter.
- Safe boot still holds the left encoder at power-up (before the UI runs, so it doesn't clash).
- Why not a panel button: each shares its input with its jack, and the hardware can't tell a press from a gate (HARDWARE.md). FREEZE is now the glitch, held; SYNC with a clock patched would merge into the clock and break the lock.

## The glitch, held

The user (2026-12-12, approving PR 9): the effects "will need to be tweaked when changed to momentary (button held) behaviour so that they work well with a single variable and don't need their own menu screen."

**Playing it:** hold FREEZE (or its gate high). The glitch starts at the next GLITCH QUANT point (GRID by default), runs for as long as it is held, and ends at once on release through a short splice (G8). Nothing to set first.

| Control | Does |
|---|---|
| K1 TYPE | Which glitch: the ten, then **RANDOM** (a type drawn at each press; replaces the RANDOM setting) |
| SHIFT + K1 GRID | The slice length, 1/64 to 1 BAR with T and D |
| K2 VARIATION | The type's one amount (below); its touch view names it for the type (`STOP TIME`, `PITCH STEP`) |
| SHIFT + K2 DECAY / PITCH | As M6's K5: each repeat quieter, then lower |
| SHIFT + K8 GLITCH FILTER | One bipolar control for FILTER + FILTER AMT: centred off, left a low-pass closing each repeat, right a high-pass opening |

**Each type, reworked for a held button and one continuous VARIATION.** Today several VARIATIONs jump between three settings, and some types depend on page settings. Proposed, each type's whole behaviour is its recipe plus VARIATION, with what used to be page settings fixed per type:

| Type | While held | VARIATION, left to right | Fixed in the recipe (was a page setting) |
|---|---|---|---|
| REPEAT | The slice from the press, looped | Repeat length: 2 x GRID, GRID, 1/2, 1/4, 1/8 (five zones, so it stays on the grid) | INSERT |
| ROLL | Starts at GRID and halves, the longer you hold the faster | How soon it halves: every 2 bars to every 1/4 bar (continuous) | INSERT, down to 1/64 |
| REVERSE | Backwards from the press | The reversed slice: the whole hold (one tape reverse) down to GRID, past 3/4 alternating forwards and back | INSERT |
| STOP | The tape slows to a stop, then stays stopped while held | Stop time: 1/16 to 2 bars | INSERT; release spins straight back |
| START | Drops out at once, then runs up to speed | Run-up time: 1/16 to 2 bars | INSERT |
| PITCH | Repeats retuned a step further each repeat | Centred: no step; left down to -12 st a repeat, right up to +12 (was down only) | INSERT, back to the root after an octave |
| SKIP | A CD skipping forwards with jumps back | How far back and how often: one GRID every 4 steps to three GRIDs every 2 | INSERT |
| GRAIN | The last moment held and smeared | Grain: 10 to 200 ms (continuous) | MIX at 70%, so it sits under the live audio |
| CHOP | A gate pattern across the repeats | Density: 7 of 8 steps open down to 1 of 8 (Euclidean) | GATE |
| CRUSH | The repeats crushed | Amount: 12 bits at 24 kHz down to 2 bits at 1.5 kHz (continuous) | INSERT; replaces the CRUSH setting |

**What goes** (ParamIds kept as storage keys, never reused): GLITCH ON (a held button needs no on/off), TRIGGER and LENGTH (always held), CHANCE (no auto-glitch: F8 LIVE gets a new character in M9), RANDOM (now a TYPE), MIX MODE and SMOOTH (fixed per type), FILTER and FILTER AMT (merged into GLITCH FILTER), CRUSH (the type). **What moves:** QUANTISE to CLOCK as **GLITCH QUANT** (OFF / GRID / BEAT / BAR), and GRID's BASE to CLOCK too (DETAIL), since both are about time. So the GLITCH page leaves the ring: HOME's glitch box and the header's glitch marker show what plays.

Every type's new recipe gets renders and a listening sign-off, as M6's did (`make glitch-renders`, held triggers of 1 beat and 2 bars at VARIATION 0, 50 and 100%).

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
 HOME ─ MATCH ─ CLOCK ─ TONE ─ COMP ─ SAT ─ LIMIT ─ PRESETS ─ CV ─ MIDI ─ KNOBS ─ SYSTEM
```

- **MATCH** is SCOPE renamed (it's where targets come from and get applied). **TONE** is EQ renamed (`EQ` stays its tag); `TON` in the tab strip.
- **PRESETS** moves from the far end to sit after the sound pages, since loading a target is now part of playing. CV, MIDI, KNOBS and SYSTEM are the rig pages at the end.
- 12 pages (GLITCH goes: the glitch is all on the knobs), no submenus.

### What each page shows

DETAIL **off** (the default) shows the creative items; **on** shows everything, as today. The footer's `n/N` counts what's shown.

| Page | DETAIL off: creative | Added with DETAIL on |
|---|---|---|
| HOME | Views: METERS, BIG, **MATCH** (eight targets; IN's is on its touch view) | |
| MATCH | TARGET (whose target is in use: `P3 PUNCH*  IN 10S`), CAPTURE, MATCH (three turns), VIEW | SOURCE, CHANNEL, TILT, RANGE, FALL |
| CLOCK | INT BPM, DOWNBEAT, **GLITCH QUANT**, CLK OUT | PPQN, BAR LEN, OUT DELAY, GRID BASE |
| TONE (EQ) | HPF, LOW FREQ, MID FREQ, MID WIDTH, HIGH FREQ (HPF and MID FREQ are also on SHIFT + K1 and K4). The plot also draws the **targets' curve** dotted: the gap to the solid curve is what LOW / MID / HIGH / TILT are asking for | HPF SLOPE; LOW, MID, HIGH and TILT BASEs |
| COMP | BAND, CHARACTER, RATIO, ATTACK, RELEASE, STEREO (6, was 14) | THRESHOLD, KNEE, MAKEUP, SOLO, MUTE, XOVER LO, XOVER HI, SC HPF |
| SAT | TYPE, MIX | DRIVE BASE, OUTPUT |
| LIMIT | RELEASE, LOOKAHEAD | CEILING, TRUE PEAK, LIMIT BASE (mini R adds to it) |
| PRESETS | SLOT, TAKE, LOAD, SAVE | |
| CV, MIDI, KNOBS | As planned (rig pages) | |
| SYSTEM | BYPASS, **DETAIL**, GATE, BRIGHTNESS, SAVER, BOOT, INIT ALL | IN TRIM BASE (an offset under mini L), OUTPUT (0 dB), DEBUG PAGE |

- **Block pages start with ON** (TONE, COMP, SAT, LIMIT): the block's on/off, which the left click used to do. Counted in addition to the lists above.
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
| G3 / D7: GRID page-only, no knob | GRID on SHIFT + K1 |
| UX.md: left click switches a block, left hold goes HOME | Left press is SHIFT only; block on/off is each block page's first item; SHIFT + left turn goes HOME |
| M6 knobs: K2 CHANCE, K3 TYPE, K4 VARIATION, K5 DECAY / PITCH | K1 TYPE (+ RANDOM), K2 VARIATION, DECAY / PITCH on SHIFT + K2; glitches held on the button; the GLITCH page retired (QUANTISE to CLOCK) |
| K8 LIMIT, mini R OUTPUT (fully left silent) | Mini R LIMIT, K8 WIDTH; OUTPUT a SYSTEM setting (DETAIL), 0 dB |
| MATCH.md T1: K1 LOW, IN TRIM to SYSTEM with SET LEVEL; TILT on mini L | K3 LOW, K4 MID, K5 HIGH, TILT on SHIFT + K5; IN on mini L (silent to +12 dB) with a level target; SET LEVEL dropped |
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
| 3 | The knob map (K1 TYPE, K2 VARIATION, K3 LOW, K4 MID, K5 HIGH, K8 WIDTH, mini L IN, mini R LIMIT), SHIFT on the left encoder (its click and hold retired, block on/off as each page's first item, SHIFT + left turn to HOME), the eight shift parameters, BASE take-up, WIDTH (DSP, click test) | Host: no jump on shift or release (`run::ClickResidual`); a left press changes nothing on its own |
| 3b | The glitch, held: MOMENT only, the ten recipes reworked for one continuous VARIATION, RANDOM in TYPE, GLITCH FILTER, GLITCH QUANT on CLOCK | Host tests as M6's; renders and the user's listening sign-off |
| 4 | Pages: DETAIL, the creative lists, MAKEUP AUTO, the ring order and names, TONE's targets' curve, HOME MATCH (8), MATCH page | `make screens` against the mock-ups |
| 5 | Docs: UX.md (controls table), SCOPE.md, the manual (PR 10's chapters), LABELS.md (new stickers for K1-K5, K8, both minis, the shift legend and the left encoder's `SHIFT`), the MIDI default map | |
| 6 | The match drill on the module (MATCH.md), now with all eight targets | The module |

**Done when** (replacing MATCH's line in ROADMAP M7): the match drill brings every band within ±1 dB, PLR within 1 dB and width within 10% in under a minute from HOME; DETAIL off leaves no page with more than 9 items; every glitch type plays from the button with only K1, K2 and their shifts, and has passed a listening check; SHIFT never moves a parameter that isn't the shifted one; old presets load (with no target: `NO TARGET` until one is captured or taken).

## Decisions

| ID | Question | Decided (the user, 2026-12-12) |
|---|---|---|
| P1 | SHIFT = hold the left encoder, its press doing nothing else: block on/off becomes each block page's first item, HOME is SHIFT + a left turn? | Yes (the user's condition, 2026-12-12) |
| P2 | Presets carry their target; R1-R4 retire; PRESETS gets TAKE (ALL / SOUND / TARGET); F1-F8 carry their reference's target? | Yes |
| P3 | DETAIL in SYSTEM, off by default: pages show creative items only, every setting stays reachable? | Yes |
| P4 | The shift layer as in the table: GRID, DECAY / PITCH, HPF, MID FREQ, TILT, BALANCE, SAT MIX, GLITCH FILTER; none on the minis? | Yes |
| P5 | The ring: SCOPE → MATCH, EQ → TONE, PRESETS after LIMIT? | Yes |
| P6 | MAKEUP AUTO per band, the default? | Yes |
| P7 | All of this as M7 part 1 (M7 grows to L), before CV and MIDI? | Yes |
| P8 | The glitch, held: the GLITCH page goes; each type reworked for one continuous VARIATION as in the table; RANDOM a TYPE position; GLITCH FILTER on SHIFT + K8; QUANTISE and GRID's BASE to CLOCK; CHANCE, ONE SHOT, LENGTH, MIX MODE, SMOOTH and CRUSH retired? | Yes (the user's direction, 2026-12-12) |
| P9 | Mini L's taper: silent under 2%, then -48 to +12 dB, unity at 80%? | Yes |
| P10 | Mini R LIMIT (no CV), K8 WIDTH (new DSP, with CV), SHIFT + K8 the GLITCH FILTER, OUTPUT to SYSTEM behind DETAIL? | Yes |
| P11 | COMP's target: the preset holds an average gain reduction per band (taken with the sound, F1-F8 tuned in M9), and the tick shows the drive (and BALANCE) that meets it. A reference's loudness range can't be turned into a COMP drive (step 1 on the user's 17 tracks) | Asked 2026-12-12; recommended |
