# Decisions for M5-M9, in one list

**All decided (the user, 2026-12-11).** R2, R4, R5 and R6 were answered one by one (marked below); every other question was taken as recommended. The roadmap's D4, D5, D7 and D8 are folded in (G9, G3, U8, U13) and marked decided in ROADMAP.md; D1 was settled by PR #4 (edge stamps). Two answers still need something from the user when their milestone comes: H2 (whether a smart plug is to hand) and H3 (which interface or scope is available).

Screens: [M5](../ux/plan/all-m5.png), [M6](../ux/plan/all-m6.png), [M7](../ux/plan/all-m7.png), [M8](../ux/plan/all-m8.png).

## M5: clock, after PR #4 ([M5.md](M5.md))

PR #4 built the tracker and settled D1 (edge stamps), HOLD, taps, PPQN, BAR LEN and CLK OUT. What it leaves open:

| ID | Question | Decided |
|---|---|---|
| C1 | HOME's tempo label: `BPM` locked or locking, `INT` for the internal tempo, `HLD` when the clock stopped? (Built: always `BPM`) | Yes |
| C2 | With no clock, move the pips on the internal grid instead of the dash? (The glitch grid runs on it from M6) | Yes |
| C3 | Bars over 4 beats: two rows of pips for 5-8, the beat modulo 8 for 9-16? (Built: modulo 4) | Yes |
| C4 | A DOWNBEAT item on CLOCK, each detent moving beat 1 by a beat (Kali has no reset input)? | Yes |
| C5 | OUT DELAY AUTO, following the engine's latency (it changes with LOOKAHEAD), as the default? | Yes |
| C6 | A notice `CLOCK STOPPED` once when the clock drops to HOLD? | Yes |

## M6: glitch ([M6.md](M6.md))

| ID | Question | Decided |
|---|---|---|
| G1 | Rename the FREEZE glitch type (it clashes with the FREEZE button) | `GRAIN` |
| G2 | Short type names for the big font (≤ 7) | `REPEAT ROLL REVERSE STOP START PITCH SKIP GRAIN CHOP CRUSH` |
| G3 (D7) | Where GRID lives now K1 is IN TRIM | A GLITCH page setting, no CV in v1.0 (the CV jacks belong to their knobs, so there is no free jack to route) |
| G4 | Add LENGTH (how long a ONE SHOT or a CHANCE glitch lasts)? | Yes, 1/16 to 4 BAR, default 1 BEAT |
| G5 | CHANCE rolled once per LENGTH rather than on every GRID step? | Yes |
| G6 | Split VARIATION (K4: each type's amount) from RANDOM (page: the chance a glitch picks a random type)? | Yes |
| G7 | K5: first half DECAY to 100%, second half PITCH 0 to -12 st with DECAY held full? | Yes |
| G8 | MOMENT: releasing FREEZE ends the glitch at once (through SMOOTH), not at the end of the repeat? | At once |
| G9 (D5) | TRANSIENTS trigger in v1.0? | No |
| G10 | QUANTISE as OFF / GRID / BEAT / BAR (not just ON / OFF)? | Yes, default GRID |
| G11 | HOME's box while a trigger waits for QUANTISE: outlined, the type, `WAIT` and a filling bar? | Yes |
| G12 | KNOBS page with ten knobs: 4 px bars, numbers `12345678LR`, the edited one underlined? | Yes |
| G13 | If the glitch engine pushes the peak past 75%: optimise the compressor first, before shedding anything? | Yes; the 75% budget stays |
| G14 | Glitch settings and CHANCE's BASE in presets (so LIVE can have CHANCE up)? | Yes, as UX.md already says |

## M7: UX and I/O ([M7.md](M7.md))

| ID | Question | Decided |
|---|---|---|
| U1 | CV page: OUT (1-6, CL, CR) as the first item, like COMP's BAND, instead of 18 flat items? | Yes: four items |
| U2 | The CV source list | `OFF`, `GR LO/MD/HI`, `GR LIM`, `DIFF L/M/H`, `ENV`, `RANDOM`, `IN LVL`, `OUT LVL`, `BEAT`, `BAR` |
| U3 | Clock out sources; the LED meter on a clock out? | `CLOCK`, `GLITCH`, `BEAT`, `BAR`; no LED meter in v1.0 (a fast pulse train on the jack, and F3 showed digital traffic reaches the input) |
| U4 | CV out calibration: constants measured once with a multimeter, or a SYSTEM calibration page? | Constants, measured once |
| U5 | MIDI hardware check as the first thing in M7 (a diagnostics build showing received bytes)? | Yes; if the pins can't be found, M7 ships without MIDI and says so |
| U6 | MIDI OUT: nothing, clock out, or thru? | Nothing in v1.0 unless the out pin turns up in U5's check for free; then clock out |
| U7 | Clock source setting on the CLOCK page (SOURCE: AUTO / SYNC / MIDI) instead of the MIDI page? | CLOCK page, default AUTO (MIDI clock while it arrives, else SYNC, else INT) |
| U8 (D8) | MIDI's default CC map; a CC on a knob parameter sets its BASE | One channel (default 1), knobs on CC 21-28 in panel order (minis 29-30), the rest in page order from CC 31; a CC sets the BASE |
| U9 | Program change: PC 1-8 → F1-F8, 9-24 → U1-U16, loading at once (no three turns)? | Yes; an empty user slot is ignored with a notice |
| U10 | Learn's screens: an outlined `LRN` in every header, `SEND A CC: name` in the footer, the notice on binding? | Yes |
| U11 | Encoder acceleration: only above 100 steps; 4 steps within 30 ms, 10 within 15 ms? | Yes, tuned on the module |
| U12 | Drop the touch view's `+CV`, NOW and notch from UX.md (the hardware can't tell a patched jack)? | Yes |
| U13 (D4) | SCOPE's default TILT 3 or 4.5 dB/oct; ship FLAT, WARM, BRIGHT as preset curves? | 4.5 and all three, unless M4's checks on the module say otherwise |

## M8 and M9 ([M8-M9.md](M8-M9.md))

| ID | Question | Decided |
|---|---|---|
| H1 | Soak test driven by the module itself (a `POLLEN_SOAK` build with an internal signal and a counters page) rather than a computer over USB? | Yes, plus a host twin in CI |
| H2 | 100 power cycles by hand, or with a smart plug or relay on a timer? | A smart plug if you have one |
| H3 | Latency and jack-level measurements: which audio interface or scope can you use? | Any interface with two inputs for latency; the level needs a calibrated reference (still open from M3) |
| R1 | Manual as the repository's README with screens from `make screens`, and a one-page quick reference PDF? | Yes |
| R2 | Panel overlay: printed card or sticker? | **Decided (the user, 2026-12-11): no overlay for now; stickers on the unit from a list of labels ([LABELS.md](LABELS.md))** |
| R3 | Who installs v1.0 from the quick reference on a clean machine? | Someone who hasn't built Pollen |
| R4 | Where v1.0 is announced, beyond the GitHub release | **Decided (the user, 2026-12-11): only the GitHub release** |
| R5 | Which tracks to tune F1-F8 on | **Decided (the user, 2026-12-11): mix references for DnB, jungle, dubstep and IDM, each as a club mix and as a small PA system mix (eight in all)** |
| R6 | Four genres x two systems makes eight, as many as F1-F8: keep the character presets (CLEAN, GLUE, PUNCH ...) tuned on these references, or make F1-F8 one per genre and system (`DNB CLB`, `DNB PA` ...)? | **Decided (the user, 2026-12-11): keep the character presets, tuned on the eight references; the genre targets go in SCOPE's reference slots** |
