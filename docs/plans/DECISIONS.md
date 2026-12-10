# Decisions for M5-M9, in one list

Every open question from the plans, with a recommended answer. Answering "the recommendations, except ..." is enough; anything not answered goes ahead on the recommendation when its milestone starts, and is recorded in ROADMAP.md's decisions table then. The roadmap's own open decisions (D1, D4, D5, D7, D8) are folded in where they belong.

Screens: [M5](../ux/plan/all-m5.png), [M6](../ux/plan/all-m6.png), [M7](../ux/plan/all-m7.png), [M8](../ux/plan/all-m8.png).

## M5: clock ([M5.md](M5.md))

The tracker is being coded in another thread; if it has already settled one of these, that stands.

| ID | Question | Recommended |
|---|---|---|
| C1 (D1) | EXTI edge timestamps, or block-accurate (1 ms) edges? | EXTI: it is a tiny interrupt, and building it skips a module session measuring jitter first |
| C2 | With nothing patched, run an internal tempo (INT BPM) so the glitch grid works standalone? | Yes, default 120.0; HOME shows `INT` in place of `BPM` |
| C3 | Tap tempo on SYNC when nothing is patched? | Yes: two taps set it, the median of the last four refines it, a 2 s gap starts over; taps write INT BPM |
| C4 | HOLD after a fixed 2 s without a pulse, or after max(2 s, 3 pulse intervals)? | The latter: a fixed 2 s drops 1 PPQN at 30 BPM into HOLD every beat |
| C5 | After HOLD, keep the held tempo until a clock returns (rather than falling back to INT)? | Yes, labelled `HLD` |
| C6 | Downbeat: first pulse after a stop is beat 1, with CLOCK → DOWNBEAT to move it a beat per detent? | Yes (Kali has no reset input) |
| C7 | BAR LEN 1-8, with the pips on two rows above 4? | Yes |
| C8 | HOME's tempo label `BPM` / `INT` / `HLD`, LOCKING as outlined pips? | Yes |
| C9 | A notice `CLOCK STOPPED` when the clock drops to HOLD? | Yes, once per stop |
| C10 | CLK OUT choices 1/32 to 4 BAR plus PPQN (the input re-timed); default? Pulse width? | Default 1/16; OUT WIDTH 1-20 ms or 50%, default 5 ms |
| C11 | OUT DELAY default AUTO (= the engine's latency, following LOOKAHEAD)? | Yes, with 0-20 ms by hand |
| C12 | PPQN choices and default | 1, 2, 4, 8, 24; default 4 |

## M6: glitch ([M6.md](M6.md))

| ID | Question | Recommended |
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

| ID | Question | Recommended |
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

| ID | Question | Recommended |
|---|---|---|
| H1 | Soak test driven by the module itself (a `POLLEN_SOAK` build with an internal signal and a counters page) rather than a computer over USB? | Yes, plus a host twin in CI |
| H2 | 100 power cycles by hand, or with a smart plug or relay on a timer? | A smart plug if you have one |
| H3 | Latency and jack-level measurements: which audio interface or scope can you use? | Any interface with two inputs for latency; the level needs a calibrated reference (still open from M3) |
| R1 | Manual as the repository's README with screens from `make screens`, and a one-page quick reference PDF? | Yes |
| R2 | Panel overlay: printed card or sticker? Can you measure the panel or take a straight photo with a ruler? | Your call on the material; the photo lets the drawing start |
| R3 | Who installs v1.0 from the quick reference on a clean machine? | Someone who hasn't built Pollen |
| R4 | Where v1.0 is announced, beyond the GitHub release | Your call |
| R5 | Which 4-6 tracks to tune F1-F8 on | Your call; mixed genres and levels |
