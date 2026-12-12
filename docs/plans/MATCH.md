# MATCH: the reference as a target on each knob

**Approved (the user, 2026-12-12): the plan as recommended, K1 becomes LOW (T1-T6 below).** Not built yet: it waits until PRs 9 and 10 are dealt with, then starts M7. **Widened by [TARGETS.md](TARGETS.md)** (the whole module): where the two differ (R1-R4, REF, HOME's four rows, IN TRIM and SET LEVEL, TILT's place, the user's revised knob map), TARGETS.md is the newer proposal. The user (2026-12-12): the scope and reference workflow is "extremely fiddly"; replace it with something simpler and partly automatic, where **moving a knob shows a target value for that knob, taken from the reference**, so the reference can be matched quickly mid-set. Knob functions may change if the findings call for it.

Screens: [all-match.png](../ux/plan/match/all-match.png), drawn by `python3 tools/ux_match.py` with `ux_mock.py`'s pixel-accurate rules.

![MATCH screens](../ux/plan/match/all-match.png)

## In short

1. **A reference describes the output you want**: its tone (the spectrum, as now) and, new, its dynamics: peak to loudness (crest) and loudness range. A take from IN (a finished track) or OUT (your own good moment) means the same thing.
2. **Every knob the reference can predict shows its target in the touch view**: a tick on the knob's bar, the target value, and which way to turn (`UP 4.5DB`). Within tolerance it says `MATCH`. Today that is TILT, COMP and LIMIT; with the proposed knob map, K1 (LOW) too.
3. **HOME gets a MATCH view**: one row per targeted knob, a centre-zero bar saying which way and how far. That's where to glance to decide which knob to reach for.
4. **Capturing is one item and one turn**: CAPTURE `IN` or `OUT`, a 10 s take with a progress rule, no SOURCE, FROM or AVG TIME to set first.
5. **One automatic step, on request**: MATCH (three turns) sets the BASEs so every targeted knob, where it sits now, lands on its target. Nothing adjusts itself continuously.
6. **Knob map**: K1 becomes **LOW** (a bass shelf, centred on its BASE). IN TRIM goes back to SYSTEM, with a SET LEVEL action that trims the input for you. Tone then has two knobs (LOW and TILT), which is what three band differences normalised to the mid need.

## What is fiddly now

Capturing a reference track and using it, as built in M4:

| Step | Today |
|---|---|
| Point the analyser at the input | SCOPE, click to SOURCE (5th item), turn to IN |
| Choose what to capture | Click to FROM, check it says AVG |
| Wait | Long enough for AVG TIME (5 s default) of the right part of the track; nothing shows when it's ready |
| Capture | Click to CAPTURE, three turns |
| Put the analyser back | Click round to SOURCE, turn to OUT (forget this and every comparison is against the input) |
| Read it | `L+1.5 M-0.5 H-2.0` in 4x6 on SCOPE or HOME, translate each into a band and an amount |
| Act on it | Go to EQ or COMP, click through up to 10 items, turn, go back to SCOPE to see whether it worked, wait for the average to settle |

About a dozen actions before anything changes, and every correction is a round trip between pages. The numbers say what's wrong with the sound, not what to do with the controls. Eleven SCOPE items (VIEW, SLOT, FROM, CAPTURE, SOURCE, AVG TIME, TILT, RANGE, CHANNEL, NORMALISE, FALL) mix the workflow with set-up.

With this plan: SCOPE (one detent from HOME), turn CAPTURE to `IN`, 10 s later `R2 CAPTURED`. Then play: touch a knob, turn it to the tick. HOME's MATCH view says which knob is furthest off.

## Which knobs a reference can predict

A target has to be computable from what the reference stores, and has to stay put while the hand moves. Measured on the synthetic corpus (`python3 tools/match_probe.py`: `mix.wav` and `drums.wav` through GLUE and LOUD with `build/host/render`):

| Knob | Matches | How the target is found | Evidence |
|---|---|---|---|
| Mini L **TILT** | The spectrum's slope | Least squares of the averaged difference (live minus reference, level-matched) on TILT's analog shape, 50 Hz-12 kHz, fitted jointly with LOW | Exact in dB: the EQ's analog shapes are within 0.21 dB of the filters (M3) |
| K1 **LOW** (proposed) | The low band against the mid | The same fit, on the low shelf's shape at LOW FREQ | Exact, as TILT |
| K8 **LIMIT** | Crest: peak to loudness (PLR) at the output | The limiter's input, as 5 ms windows of peak and power over the last 8 s; for a trial drive, gain reduction where the peak passes the ceiling, smoothed by the release, gives the output loudness; bisection finds the drive whose PLR equals the reference's. Anchored to the PLR measured now | Within **0.83 dB** of the rendered PLR across ±8 dB of drive from where it stands (GLUE and LOUD, anchored at 4, 8 and 16 dB). PLR stops falling past about 16 dB of drive on this material (8.8 dB floor), so a target past what the limiter can do shows as reached at the smallest drive within 0.5 dB |
| K6 **COMP** | Loudness range (slow spread, 3 s windows, like EBU LRA) | Per band, the compressor's input levels through its static curve (THRESHOLD, RATIO, KNEE as set: the compressor rule holds) at a trial drive; bisection; anchored | **Not proven yet.** A fast measure fails: the 50 ms spread *rose* with drive (6.8 → 8.1 dB on the mix, 19.6 → 23.7 dB on drums, GLUE's slow attack lets transients through). The slow one needs real music: the synthetic corpus is too steady. Proven on the user's R5 reference tracks in step 1, or COMP shows only the direction (no tick) |
| K7 **SAT** | Nothing | Colour, not a measurable target. SAT also lowers the crest, which LIMIT's target picks up (it is measured at the limiter's input, after SAT) | |
| K2-K5 (glitch), mini R OUTPUT | Nothing | Performance and the rig's level | |

**Targets don't chase the hand.** Each target is held in the parameter's own units (dB of drive, dB of tilt), computed from signals the knob doesn't change (LIMIT from the limiter's input, COMP from the compressor's input) or with the knob's known effect taken out (TILT and LOW: the applied EQ is known exactly). While a targeted knob moves, and for 3 s after (until the averages refill), the targets are frozen. After a change the tick goes hollow and the text says `MEASURING` until 3 s of programme have been seen.

**What doesn't count:** windows more than 20 dB under the loudest of the last 8 s (breaks, silence), anything while a glitch plays, and anything while the input gate is closed.

**Chained knobs:** tone changes move COMP's target a little; COMP and SAT move LIMIT's. Match in chain order (tone, COMP, LIMIT): HOME's MATCH view lists them in that order.

## Screens

### Touch view with a target

| Element | Content |
|---|---|
| Big value | The value now, as today |
| Line 1 (4x6) | The slot and the target value: `R2 13.5DB` |
| Line 2 (4x6) | Which way and how far: `UP 4.5DB` / `DOWN 4.5DB`; `MATCH` (inverse 6x8, steady) within tolerance; `MEASURING`; `BASE -6.0DB` when the knob can't reach it |
| Bar | Filled to the knob as today; **a tick with a 3 px cap** at the target, with a 1 px cleared halo; the stretch between knob and target **dithered** (the distance to go). Hollow (dotted) while measuring. Past the knob's travel: an arrowhead at that end of the bar |
| No reference, or a knob with no target | Today's touch view (`NO TARGET` on line 2 only for COMP/LIMIT when the slot holds a curve, which has no dynamics) |

Tolerance (`MATCH`): TILT and LOW 0.5 dB, LIMIT 0.5 dB of PLR, COMP 1 dB of loudness range. The cap sits on row 26, under the big value's glyphs and its unit (which end at row 25), so it never touches them.

![](../ux/plan/match/touch-limit.png) ![](../ux/plan/match/touch-tilt-match.png)
![](../ux/plan/match/touch-low.png) ![](../ux/plan/match/touch-under-base.png)
![](../ux/plan/match/touch-measuring.png) ![](../ux/plan/match/touch-sat.png)

With CV patched into a targeted knob the tick still shows where the reading has to sit; the hardware can't tell knob from CV (HARDWARE.md), so that's all it can say.

### HOME: MATCH view

Replaces SCOPE MINI as HOME's third view (the spectrum stays on SCOPE and EQ). Same rows as the METERS view (4x6 at y 8, 14, 20, 26): `LOW`, `TLT`, `CMP`, `LIM`; a dotted centre-zero bar, filled from the centre the way to turn and as far as the target is in knob travel (full width = the whole knob); the distance in the parameter's units at the right, `OK` with a box at the centre when matched, `--` with no target.

![](../ux/plan/match/home-match.png)

### SCOPE

Items, in right-click order:

| Today | Proposed |
|---|---|
| VIEW, SLOT, FROM, CAPTURE, SOURCE, AVG TIME, TILT, RANGE, CHANNEL, NORMALISE, FALL (11) | **REF**, **CAPTURE**, **MATCH**, VIEW, then set-up: SOURCE, TILT, RANGE, CHANNEL, FALL (9) |

- **REF** (was SLOT): `R1`-`R4`, then the built-in curves `FLAT`, `WARM`, `BRIGHT` (read-only, tone only: no capture step to use them), then `OFF`. The edit line says what a slot holds: `>REF R2  IN 10S`.
- **CAPTURE**: turn to `IN` or `OUT`. A **take** of 10 s from that source, whatever SOURCE shows; the rule under the edit line fills as it records, and the plot shows what's being recorded. Into an empty slot one turn starts it; over a full one, three turns (UX principle 5). Turning back stops it early (5 s minimum). `CLEAR` as a third value, three turns. Notice `R2 CAPTURED`.
- **MATCH**: three turns, `>MATCH R2  >>`. See below.
- **Retired** (ParamIds kept, hidden): FROM (the curves are REF values now), NORMALISE (always on: level is the limiter's and OUTPUT's job, and every target assumes it), AVG TIME (the take is 10 s; the AVG view and the targets use 8 s).
- At rest the header adds the crest difference: `R2 DIFF L+1.5 M-0.5 H-2.0 PK+2.1`.

![](../ux/plan/match/scope-capture.png) ![](../ux/plan/match/scope-ref.png)
![](../ux/plan/match/scope-rest.png) ![](../ux/plan/match/scope-match.png)
![](../ux/plan/match/notice-captured.png)

The EQ plot keeps the target trace as now.

## Automation

**MATCH (one shot, three turns, SCOPE).** Sets the BASEs of LOW GAIN, TILT, COMP drive and LIMIT drive so that each knob, where it sits now, lands on its target; also BELL GAIN and HIGH GAIN from a least-squares fit of what's left (BELL FREQ chosen from 24 candidates), so the EQ plot's curve follows the target trace. Notice `MATCHED TO R2`. For 10 s after, turning MATCH back one detent restores the previous BASEs (`UNDONE`). It changes the sound like loading a preset does (glides, no jumps), and it's never done unasked.

**SET LEVEL (SYSTEM, next to IN TRIM).** One turn: measures 5 s of input (gated) and sets IN TRIM's BASE so the input sits at the level the factory presets are tuned for (-18 dBFS RMS to start; fixed in M9's tuning). Notice `IN TRIM +6.5 DB`.

**Not proposed: continuous following** (an auto-EQ or gain rider that keeps pulling towards the reference). It would undo the music's own changes: in a breakdown it would add back the bass the drop had, and it would fight the performer's hands. The target is a marker; the hand decides. Could be revisited after the module checks, as an amount on the EQ page.

## Knob map

| | Today | Proposed | Target |
|---|---|---|---|
| K1 | IN TRIM (+0 to +24 dB on the BASE) | **LOW**: bass shelf at LOW FREQ, ±15 dB about the BASE (centre = BASE, like TILT); CV sweeps it (0 V = full cut, +5 V = full boost with the knob up) | Yes |
| K2-K5 | CHANCE, TYPE, VARIATION, DECAY / PITCH | Unchanged | No |
| K6 | COMP | Unchanged | Yes (if step 1 proves it; else direction only) |
| K7 | SAT DRIVE | Unchanged | No |
| K8 | LIMIT | Unchanged | Yes |
| Mini L | TILT | Unchanged | Yes |
| Mini R | OUTPUT | Unchanged | No |
| IN TRIM | K1 | SYSTEM page BASE (as now) + **SET LEVEL** | Shown on SYSTEM (`SET LEVEL` previews `+6.5DB`) |

Why: three band differences normalised to the mid leave two numbers (low and high against the mid). TILT alone moves both in opposite directions, so a reference with more sub *and* more air (a club master against a small-PA one, the R5 pairs) can't be matched from the knobs. IN TRIM is gain staging, set once per source, which SET LEVEL does better than a hand; the drive knobs (COMP, SAT, LIMIT) already push the chain. A bass knob with CV is also a performance control in itself (DJ-style cut and boost).

The cost: the input gain is no longer under a hand, and K1's CV jack stops being an input VCA. If that matters more, keep K1 as IN TRIM: the plan still works with tone matched by TILT plus MATCH for the rest (T1 below).

Knock-on changes: K1's sticker (`LABELS.md`), the MIDI default map (U8: CC 21 = LOW), the manual's knob and scope chapters (PR 10), `kKnobSlots` K1 entry (offset -0.5), LOW GAIN gets `kKnob | kCv` and a ±18 dB range at the same 0.1 step (stored values keep their meaning), IN TRIM loses `kKnob`. Presets are unaffected (IN TRIM was never in them; LOW GAIN already is).

## What a reference stores

Today: 128 shape bytes and a level. Added (record version 2, the same 1 KB slots in sector 14, through the presets' journal): loudness (0.1 dB), PLR (0.1 dB), loudness range per band (3 x 0.25 dB), source (IN/OUT), take length. About 12 bytes. Version-1 records still load: tone targets only, COMP and LIMIT say `NO TARGET` until recaptured.

## Engineering

| Piece | Where | Cost |
|---|---|---|
| Per block: peak and power at the limiter's input; power per band at the compressor's input (its crossover outputs) | `dsp/engine.h` meters, pushed through a small single-producer ring | ~300 cycles a block, about 0.06% |
| 8 s of 5 ms windows (1,600 x peak and power, int16 0.1 dB), 3 s band levels, the solvers (bisection, ~8 steps) at 4 Hz | `core/match.h` (new, platform-free, host-tested), main loop | ~6.4 KB in D2 or SDRAM (DTCM is full); well under 0.5% |
| Record v2, take, MATCH, SET LEVEL | `core/scope.h`, `core/settings.h`, `ui/ui.h` | |
| Screens | `tools/ux_mock.py` (from `ux_match.py`), `make screens`, CI compare | |

## Where it goes in the roadmap

**First part of M7, before the CV page and MIDI**, once PRs 9 and 10 are merged. Before MIDI because the default CC map follows the knob map; before the CV page because its DIFF sources become the same targets; and the manual's scope chapter gets rewritten once instead of twice. M4's own module checks (the analyser has never run on the module) go first, as step 0. Size: M, about M5's.

| Step | What | Checked by |
|---|---|---|
| 0 | M4's module checks: the trace moves with the music, frame rate ≥ 20, SYSTEM's `SC` figure | The module |
| 1 | Measure: the callback statistics, `core/match.h`, record v2, the 10 s take from IN or OUT | Host: LIMIT predictor within 1 dB of the rendered PLR across ±8 dB on the corpus and on the user's reference tracks; COMP predictor within 1.5 dB on the reference tracks, or COMP goes direction-only |
| 2 | Targets and screens: the touch view, HOME MATCH, SCOPE's items, MATCH and its undo, SET LEVEL | Host: a target holds within 0.1 dB through a knob sweep; screens match their mock-ups |
| 3 | The knob map (if T1 is yes): K1 LOW, IN TRIM to SYSTEM; labels, MIDI map, manual | Host tests, `make screens` |
| 4 | On the module: the match drill | The module |

**Done when** (added to ROADMAP M7):

- **The match drill**: a 10 s take of a reference track from IN; the same track played through a chain set wrong on purpose (LOW +6, TILT -3, COMP 0, LIMIT 0); following each knob's tick to `MATCH`, without leaving HOME, brings every band difference within ±1 dB and PLR within 1 dB, in under a minute. A host twin of the drill runs in CI (render, measure, solve, render again).
- Capturing from IN never needs SOURCE touched; an empty slot captures on one turn.
- Version-1 references still load.
- The callback costs at most 0.1% more; the analyser and MATCH together stay under 2% in the main loop.

## Decisions

| ID | Question | Decided (the user, 2026-12-12) |
|---|---|---|
| T1 | K1: LOW (bass shelf with a target), IN TRIM to SYSTEM with SET LEVEL? Or keep K1 as IN TRIM? | LOW |
| T2 | HOME: the MATCH view replaces SCOPE MINI, or is added as a fourth view? | Replaces |
| T3 | MATCH as a one-shot, three-turn action (with 10 s undo); no continuous following in v1.0? | Yes |
| T4 | SCOPE items as above: REF / CAPTURE / MATCH first; FROM, NORMALISE, AVG TIME retired; curves become REF values? | Yes |
| T5 | CAPTURE as a 10 s take from IN or OUT, one turn into an empty slot, three over a full one? | Yes |
| T6 | Placement: the first part of M7, after PRs 9 and 10 and M4's module checks? | Yes |

## Limits

- A target reflects the last 8 s of programme. In a breakdown it will ask for bass the drop has; the loudness gate keeps silence out, but not musical contrast. That is why nothing follows the target automatically.
- A reference taken at a drop is a target for drops. Several slots (R1-R4) are for several sections or systems.
- COMP's target is the least certain; step 1 decides whether it gets a tick.
- Matching tone and crest doesn't make two mixes sound alike; it makes their balance and density alike, which is what the scope was for (SCOPE.md: "steer the EQ and compressor back towards it").
