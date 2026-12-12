# Pollen: roadmap

The order Pollen gets built in, what each milestone delivers, how you know it's done, and where the decisions are. Companion documents: [SCOPE.md](SCOPE.md) (what), [ARCHITECTURE.md](ARCHITECTURE.md) (how it's built), [UX.md](UX.md) (how it's used).

## Shape of the plan

```
M0 Hardware gate ──> M1 Foundations ──> M2 Mastering DSP (offline) ──> M3 Mastering on module ──> v0.1
                                                                         │
                                         M4 Spectrum scope + references ─┴─────────────────────> v0.2
                                         M5 Clock tracker ──> M6 Glitch engine ────────────────> v0.3
                                                                          M7 Full UX + I/O ────> v0.5 beta
                                                                          M8 Hardening ────────> v0.9 RC
                                                                          M9 Release ──────────> v1.0
```

**Why this order:**

- **The risky hardware questions come first (M0).** Clock input jitter, audio levels and screen speed all change designs downstream.
- **A usable instrument as early as possible.** v0.1 (M3) is already a stereo mastering processor, and v0.2 adds the scope to aim it.
- **The glitch half builds on a proven clock (M5)** and a chain that is already tuned. Glitches feed into it, so the chain must be stable first.
- **UX polish (M7) comes after the DSP is real**, so pages show real behaviour, not guesses.

**DSP ahead of the hardware milestones.** M2's offline DSP needed no hardware, so it was built before M0 and M1, block by block, and signed off by ear on 2026-12-07 ([notes/M2.md](notes/M2.md)). M1's host-side core (parameter table, storage with power-cut tests, commands, factory presets) followed the same way ([notes/M1.md](notes/M1.md)); its board, firmware and on-module parts wait for the hardware.

## Fix list

Bugs found on the module, and features found missing that the user expected. Each is fixed in the milestone named, and checked on the module before it is closed.

| ID | Found | Symptom | Cause | Fix | Status |
|---|---|---|---|---|---|
| F1 | 2026-12-07, M3 build | SYSTEM → UPDATE crashes the module: after GO the screen freezes and the audio stops | Probably not a crash. UPDATE resets the chip into the Daisy bootloader, which waits for USB with no timeout; it can't draw, so the OLED kept the last frame, and nothing said what was happening M3: UPDATE removed from the UI (the user, 2026-12-07: too easy to reach by accident in a performance). The bootloader is reached with the Patch SM's RESET and BOOT buttons only (FLASHING.md); holding both encoders does nothing | Closed (removed) |
| F2 | 2026-12-07, M3 build | The frequency spectrum (FFT) isn't working: HOME's SCOPE view shows the meters, and there is no SCOPE page | Not built yet: the analyser, the SCOPE page and HOME's SCOPE MINI view are M4 | M4, straight after M3. Built (analyser, SCOPE page, SCOPE MINI, EQ's spectrum); to check on the module | Built, to check |
| F3 | 2026-12-10, M3 build | High-pitched noise at the output with nothing patched, louder with TILT right; screen refreshes (constantly on HOME's meters) and knob turns add to it; none in BYPASS | The engine adds no noise of its own (zero in gives exactly zero out), but it is all gain on the input's noise floor, where the screen's I2C traffic is picked up: TILT right +5.6 dB at the top, K1 / K7 +24 dB each, K8 +30 dB; every block on and every knob full is +79 dB on a -80 dBFS tone. BYPASS is unity, so the same floor stays below hearing there | A gate after IN TRIM, keyed from the input (SYSTEM → GATE, default -70 dBFS): -90 dBFS noise with every knob full comes out as exactly 0. And a quieter screen: frames paced to 10 a second unless a page shows a live spectrum or something moves (the OLED driver already sent only changed pages). Module check 2026-12-10: the noise remains **only with nothing patched**: it rises as soon as a cable is pulled (an open input picks up more than -70 dBFS, and the compressor and limiter then lift it like an automatic gain), and screen animation is strong in it then. None with a cable in, none in BYPASS | **Deferred to after v0.9** (the user, 2026-12-10: not a big issue). Next ideas: detect an open input (the Kali's jacks may have a normalling or switch pin, HARDWARE.md), or a higher default GATE |

**Sizes** are relative effort: **S** about 1-3 focused days, **M** about 1-2 weeks, **L** about 2-4 weeks. They are estimates to plan with, not promises. Each milestone ends with a tagged build from CI and, from M3 on, a hardware check.

## M0: Hardware gate (S)

**Goal:** confirm the module does what Pollen assumes, and measure what Pollen needs to know.

**Deliverables** (on kali-blank's `hello-world` branch):

- Results of the existing hello-world pages (HARDWARE.md updated with them). **Done 2026-12-06:** every page passed on hardware. The big knobs need rack power (on USB power alone they all read +5 V), and are calibrated from measured ends in `GetKnob()`.
- **CLOCK IN page:** tempo and jitter measured from a clock on SYNC at PPQN 1, 4 and 24. Also shows missed or extra pulses, and how a SYNC press merges with a running clock.
- **SCREEN page:** the frame time for a full redraw with libDaisy's driver and with a burst I2C transport; a mode that redraws constantly, to listen for screen buzz in the audio.
- **Audio level measurement:** the input voltage that reads 0 dBFS and the output voltage at 0 dBFS, with a sine and a meter or scope.
- **CV out calibration:** measured volts at -5 / 0 / +5 V settings on all six outs.

**Done when:**

| Check | Pass |
|---|---|
| Every hello-world page | Behaves as specified |
| Clock tempo | Reads within 0.5% of the source at 1 and 24 PPQN |
| Jitter | Figures recorded |
| Burst transport frame time | ≤ 6 ms |
| Screen buzz | No audible buzz at normal levels, or the cause is identified |
| Calibration | Audio and CV calibration numbers in HARDWARE.md |

**Decisions it feeds:**

- **D1 Clock timing:** block-accurate (1 ms) is enough, or EXTI edge timestamps are needed (built in M5).
- **D2 Screen transport:** burst is enough, or DMA is needed.

## M1: Foundations (M)

**Status:** everything that can be checked without the module is done, and CI builds the firmware; the checks on the module remain ([notes/M1.md](notes/M1.md)).

**Goal:** the Pollen repository with every piece of infrastructure in place before any DSP.

**Deliverables:**

- `liamjames/pollen` created from kali-blank; PolyForm Noncommercial 1.0.0 with Required Notices; README stub.
- The ARCHITECTURE.md layout: `board/`, `dsp/`, `core/`, `ui/`, `app/`, `host/`.
- **Board layer:**
  - The burst OLED transport (or DMA, from D2).
  - DWT cycle counting.
  - A contrast setting.
- **Core:**
  - The parameter table with a handful of real parameters.
  - ParamStore, Command queue, Meters seqlock, ScopeRing.
  - The tagged storage format with the 6-sector settings ring, tested on the host with simulated power cuts (truncated writes). The record also holds the loaded preset, its edited flag, the page and the HOME view.
  - User preset slots in the same format (16, 2 per sector), and the factory preset table in the firmware.
  - Boot restore: the newest valid record, else the one before, else defaults with a notice; output held silent until the engine has its settings, then faded in; safe boot (left encoder held at power-up) starts from defaults without erasing anything.
- **UI:**
  - The canvas with clipped text and padded inverse text.
  - The widgets: header, focus value, footer, panel, notice, three-turn confirm.
  - The page ring and the input model (turn, click, hold, both-hold).
  - Two real pages (HOME skeleton, SYSTEM).
- **Host:**
  - `make host-test` with sanitizers.
  - `make screens` → PNG.
  - The WAV render skeleton (passthrough).
- **CI:**
  - Host tests.
  - Screen PNGs as an artifact.
  - BOOT_SRAM firmware with the 450 KB size check.
  - Releases on tags.
- **On the module:** passthrough with the HOME skeleton and SYSTEM page, settings saved and restored across power cycles, no thump at power-up.

**Done when:** CI is green on all three jobs; settings survive 50 power cycles, including pulls during a save; screen renders match on host and module; the audio callback with passthrough uses under 5% CPU.

## M2: Mastering DSP, offline (L)

**Status:** done; listening sign-off 2026-12-07 ([notes/M2.md](notes/M2.md)).

**Goal:** the whole mastering chain, correct and measured, before it touches hardware.

**Deliverables** (all in `dsp/master/`, all with host tests):

| Block | Tests |
|---|---|
| EQ: HPF + 4 bands, matched biquads | Responses within 0.5 dB of the analog targets to 20 kHz; parameter sweeps click-free |
| Crossover: 2 x LR4 + allpass | Bands sum flat ±0.1 dB, 20 Hz-20 kHz, at any crossover setting |
| VCA compressor | Static curve within 0.5 dB of spec; attack and release time constants within 10% |
| FET compressor | The above, plus: release depends on programme; distortion rises with gain reduction and fast release (measured THD) |
| OPTO compressor | Two-stage release measured; recovery after 10 s of heavy compression slower than after 1 s (the memory effect) |
| Saturator at 4x | Aliasing of a 15 kHz sine at full drive below -60 dB; each type's harmonic signature checked; MIX nulls at 0% |
| Limiter | Output never exceeds the ceiling on the test corpus; true peak (4x) never above ceiling + 0.1 dB with TRUE PEAK on |
| Engine + bypass | Bypass nulls against latency-matched input below -90 dB; `Latency()` matches measured delay exactly |

**Also:**

- Renders of a small listening corpus (drum loop, full mix, sparse synth, vocal) through presets of each compressor character, for listening.
- Host CPU figures per block, as a first sanity check.

**Done when:** all tests pass in CI, and the renders sound right to you. That's an explicit listening sign-off, recorded in the milestone's notes.

## M3: Mastering on the module (M) → **v0.1**

**Status:** done, released as v0.1 (2026-12-10), with the jack-level check open. On the module: the engine runs in the callback and every block is audible; K1 IN TRIM, wide knob ranges, HOME's input meters and the PRESETS page (load and save) passed there too; so did the touch view and KNOB POP. So did the EQ plot page. So did the SAT and LIMIT panels, mini R OUTPUT and the KNOBS page (CV BASE). The overload response is tested on the host; the limiter's makeup (CEILING to 0 dBFS) is built, to check there. Worst case measured on the module (2026-12-10): **65% peak** CPU, and the 2-hour run passed with no dropouts. D3 taken at the defaults (2026-12-10). CPU per stage measured on the DEBUG page (2026-12-10; SCOPE.md, CPU budget): IN 1.1%, EQ 4.7%, CMP 28.4%, SAT 17.0%, LIM 8.8% peak. **v0.1 released 2026-12-10** (the user's OK). Still open: the level at the jacks (no calibrated equipment yet, the user 2026-12-10). The output noise with nothing patched (fix list F3) is deferred to after v0.9 ([notes/M3.md](notes/M3.md)).

**Goal:** the mastering chain running on Kali with enough UI to use it.

**Deliverables:**

- The engine in the audio callback.
- Knob mapping for K1 IN TRIM, K6 COMP, K7 SAT, K8 LIMIT, mini L TILT, mini R OUTPUT, with CV BASE. Knob ranges reach extremes (SCOPE.md, Panel mapping).
- Pages: HOME (input and output meters, gain reduction, loaded preset), EQ (the plot page: response, band handles and the compressor's crossover splits; the spectrum and target join in M4), COMP (BAND LO/MD/HI/ALL; per band CHARACTER, THRESHOLD, RATIO, KNEE, ATTACK, RELEASE, MAKEUP, SOLO, MUTE), SAT, LIMIT, PRESETS (load, and save to U1-U16), SYSTEM (with BYPASS).
- The 8 factory whole-mix presets (F1-F8, drafts until M9), loaded with the three-turn confirm through the Command queue.
- Block on/off on left click.
- Overload response steps.
- **Measured CPU per stage** (DWT) for worst-case settings, written into SCOPE.md in place of the estimates.

**Done when:**

| Check | Pass |
|---|---|
| CPU worst case | Under 60% average, 75% peak. **Passed** 2026-12-10: 65% peak (M/S, OPTO every band, SC HPF, TUBE full drive, 5 ms lookahead, TRUE PEAK 4x) |
| Stability | No dropouts in a 2-hour run at worst-case settings. **Passed** 2026-12-10 |
| Ceiling | Limited peaks measured at the jacks are at 0 dBFS's level whatever the ceiling (the makeup, 2026-12-07), and mini R lowers them. **Outstanding:** no calibrated equipment yet (the user, 2026-12-10) |
| v0.1 | Released through CI. **Tagged 2026-12-10**, with the Ceiling check still outstanding (the user's call) |

**Decision gate D3:** with the measured CPU, choose whether to build **per-band saturation**, whether **true peak** defaults on, and the oversampler phase (linear or minimum). Recorded in SCOPE.md. **Decided 2026-12-10 (the user): the defaults.** No per-band saturation (the headroom goes to the scope and the glitch engine), TRUE PEAK 4X by default, linear-phase oversampler.

## M4: Spectrum scope and references (M) → **v0.2**

**Status:** built, to check on the module ([notes/M4.md](notes/M4.md)): the analyser, the SCOPE page, HOME's SCOPE MINI, the EQ plot's spectrum and target, the 4 reference slots (CAPTURE from the average or a preset curve, NORMALISE, stored in QSPI sector 14 through the journal) and the band difference as a CV source (routed to the jacks with M7's CV page). Left: the overload response's scope step, and the checks on the module.

**Goal:** the scope page and reference slots, so the mastering chain has a target.

**Deliverables:**

- CMSIS-DSP real FFT built in, with a host FFT behind the same interface.
- Two-resolution analysis, the column tables, tilt, ballistics.
- OVERLAY / DIFF / AVG views; the SCOPE edit line; freeze.
- 4 reference slots: capture from OUT or IN with three-turn confirm, NORMALISE, the band readout using live crossover frequencies, preset curves.
- References stored in QSPI.
- HOME's SCOPE MINI view.
- The EQ page's output spectrum and target trace behind the EQ curve.
- CV sources: band difference from the reference.

**Done when:**

| Check | Pass |
|---|---|
| Sine at 10 test frequencies | Lands in the right column ±1 |
| Pink noise | Flat ±1.5 dB with 3 dB/oct tilt |
| Capturing a signal and replaying it | DIFF within ±0.5 dB |
| Join between the two FFTs | No step at the hand-over column |
| Scope cost | Under 1% CPU, measured |
| Frame rate | ≥ 20 frames a second on the module |

## M5: Clock tracker (S-M)

**Status:** built and host-tested 2026-12-10, every check below passes on the host; not yet run on the module ([notes/M5.md](notes/M5.md)). D1 decided for the edge stamps.

**Goal:** a tempo and grid that can be trusted, before anything is built on it.

**Deliverables:**

- `core/clock.h` with median interval, PLL phase, the NO CLOCK / LOCKING / LOCKED / HOLD states, and PPQN.
- EXTI edge timestamps if D1 said so.
- CLOCK page.
- Clock L out (re-timed, with DIV and DELAY).
- Beat pips everywhere.
- Host tests with synthetic clocks: steady, jittered (±2 ms), drifting tempo, stray extra pulses, dropouts.

**Done when:**

| Check | Pass |
|---|---|
| Lock | Within 2 beats |
| Grid error | Under 0.5 ms against a steady external clock over 10 minutes |
| Stray pulse (a SYNC press) | Doesn't move the tempo by more than 0.5% |
| Clock stops | HOLD keeps the tempo |

## M6: Glitch engine (L) → **v0.3**

**Goal:** the glitch and beat-repeat half, offline first, then on the module.

**Status:** started 2026-12-12 ([notes/M6.md](notes/M6.md)): the recorder, the two spliced voices playing REPEAT, MOMENT and ONE SHOT, QUANTISE and CHANCE, offline. Repeat lengths sample-accurate, splices click-free from SMOOTH 1 ms, CHANCE within 0.6% of the setting over 10,000 lines, bounded and always ending over 20 simulated minutes. All ten types since, with PITCH, FILTER, CRUSH, MIX MODE and RANDOM, each checked against its recipe. `render` takes a clock and triggers, and `make glitch-renders` puts the corpus through every type for the listening sign-off. The glitch is in the engine before the EQ (block bypass, the clock's grid and FREEZE's edges, meters for Clock R and CV 5/6), with its parameters and K2-K5's mapping; the chain holds the ceiling with glitches, and the emulator puts a heavy glitch at about 20k instructions a block (worst moving 79% emulated, about 71% expected on the module). The firmware wiring (FREEZE's edge stamps, Clock R, CV 5/6, the recorder in SDRAM) and the UI (the GLITCH page's panels, HOME's glitch box and WAIT bar, the K2-K5 touch views, KNOBS with ten knobs) are built and host-tested. Listening sign-off of every type's renders 2026-12-12. Next: the module checks.

**Deliverables:**

- Recorder (30 s, SDRAM), RepeatScheduler, two crossfaded Voices.
- All 10 glitch types, with DECAY, FILTER, CRUSH and MIX MODE.
- QUANTISE, CHANCE, RANDOM / VARIATION.
- FREEZE button and gate in MOMENT and ONE SHOT.
- Knobs K2-K5, and GRID wherever D7 puts it.
- Clock R out (glitch gate); CV 5 and 6 (repeat envelope, random per glitch).
- GLITCH page with its panel.
- HOME glitch box and BIG view.

**Tests (host):**

- Every type stays finite and bounded.
- Repeat lengths sample-accurate against the synthetic clock.
- Splices click-free above SMOOTH 1 ms (no >4 kHz burst at a splice).
- CHANCE statistics match the setting over 10,000 steps.
- The glitch → mastering chain stays under the ceiling.

**Done when:** host tests pass; on the module a 30-minute session with a real clock and CHANCE at 50% runs without a dropout or a stuck voice; CPU still within the M3 budget; you sign off the sound of each type.

## M7: Full UX and I/O (M) → **v0.5 beta**

**Goal:** everything in UX.md, on the module.

**Deliverables:**

- **First: MATCH** ([plans/MATCH.md](plans/MATCH.md), approved 2026-12-12): the reference as a target on each knob (TILT, K1 LOW, COMP, LIMIT) in the touch view, HOME's MATCH view, a one-turn 10 s CAPTURE from IN or OUT, SCOPE's items cut to REF / CAPTURE / MATCH first, MATCH (three turns), SET LEVEL; K1 becomes LOW and IN TRIM moves to SYSTEM. After M4's module checks; before the CV page and MIDI. Proposed to widen into the target-first UX for the whole module ([plans/TARGETS.md](plans/TARGETS.md): presets with targets, SHIFT, DETAIL, the new ring), with the user's knob map of 2026-12-12 (glitches held on FREEZE; K1 TYPE, K2 VARIATION, K3 LOW, K4 MID, K5 HIGH; mini L the input level, silent to +12 dB; SHIFT on the left encoder, whose click no longer switches blocks; mini R LIMIT, K8 WIDTH, no OUTPUT knob; the glitch held on FREEZE with one VARIATION, no GLITCH page); decided (P1-P10, the user, 2026-12-12).
- **Remaining pages:** SCOPE settings complete, CLOCK, CV, KNOBS, PRESETS, SYSTEM.
- **Overlays:** touch view with knob vs CV, notices, three-turn confirms everywhere they're specified.
- **Navigation:** encoder acceleration, KNOB POP modes.
- **Outputs and storage:** CV out sources, polarities and offsets for all six outs; the 16 user preset slots with SAVE and the edited marker; SYSTEM → BOOT (LAST / a preset / INIT).
- **Display care:** screen saver and burn-in shift; brightness.
- **MIDI** on the Kali's TRS MIDI jack (requested 2026-12-07):
  - First, a hardware check: find the jack's pins. The stock firmware runs MIDI through libDaisy's USART1, and the only USART1 pins the Patch SM brings out are A8 / A9 (PB14 TX / PB15 RX, also the USB HS data pins, not the micro-USB used for uploads), so that is the likely route. A test build that shows received bytes on the screen settles it.
  - **MIDI control of every parameter:** CC in on a chosen channel, to any parameter in the table (a default map, D8), applied in the main loop like a page edit, so it is smoothed, saved and held in presets as a page edit is. Knob parameters take the CC as their BASE.
  - **MIDI learn for every parameter:** LEARN on the MIDI page, touch a parameter (its page item or its knob), send a CC: bound. Any CC on any channel; several CCs may drive one parameter; CLEAR LEARN with the three-turn confirm. The learnt map is a setting of the rig, not of the sound: saved with the settings, not in presets.
  - Program change loads F1-F8 / U1-U16 (on, off). MIDI clock and start / stop as a CLOCK source, through M5's tracker.
  - A MIDI page (MID) in the ring between KNOBS and PRESETS: CHANNEL, LEARN, CLEAR LEARN, PROG CHANGE, CLOCK SOURCE.
- `make screens` in CI replaces the mock-ups.

**Done when:**

- MATCH's checks (plans/MATCH.md): the match drill (every band within ±1 dB and PLR within 1 dB in under a minute from HOME, with a host twin in CI), targets steady through a knob sweep, capture from IN without touching SOURCE, version-1 references still load.
- Every row of UX.md's controls table checked on the module.
- The UX checks pass: arm's-length read, 30-minute set looking only at HOME, and anything hard to find noted and fixed.
- Presets round-trip every parameter they hold, and loading one never changes SYSTEM, CLOCK, CV routing or the scope's settings.
- Power-up comes back to the last state, page included, every time.
- MIDI: every parameter reachable by CC and by learn; a learnt map survives power cycles and preset loads; a dense CC stream (every CC on one channel, continuously) costs the audio nothing and moves no parameter with a click; CC to the engine within 2 ms.

## M8: Hardening (M) → **v0.9 release candidate**

**Goal:** nothing surprising on stage.

| Area | Test |
|---|---|
| Soak | 8 hours running with random parameter changes and triggers (a host-driven fuzz on the module via a debug build), no dropouts, no leaks, no stuck states |
| Power | 100 power cycles including during saves; settings, presets and references always valid (old or new, never corrupt) |
| Torture audio | Full-scale square waves, DC, silence, white noise at +6 dB over the input, ultrasonic content: everything bounded, the limiter holds |
| Clock abuse | Unplug and replug the clock mid-glitch, tempo jumps from 60 to 200 BPM, 24 PPQN at 300 BPM |
| CPU | Worst case re-measured with everything on; the overload steps checked by forcing them |
| Latency | Measured in to out at each lookahead; clock-out delay lines up with glitch audio |

**Done when:** all of the above pass and the issues found are fixed; there are no open bugs that affect audio.

## M9: Release (S) → **v1.0**

**Deliverables:**

- **Factory preset tuning:** F1-F8 tuned by ear on the module, on real material, once every hardware optimisation is in (so they're tuned on the sound that ships). Decided 2026-12-07.
- README manual: install, every page, every control.
- A one-page quick reference: the controls table, the page ring, the HOME layout.
- A panel overlay graphic for the knob labels.
- The v1.0 tag: CI release with `.bin`, checksums, licences.
- Flashing instructions tested from a clean machine.

**Done when:** someone other than you can install it and play a set from the quick reference alone.

## Decisions along the way

| ID | When | Question | Default if no strong reason |
|---|---|---|---|
| D1 | M0 | Block-accurate clock or EXTI timestamps? | EXTI only if 24 PPQN jitter fails the M5 targets. **Decided 2026-12-10 (M5): EXTI timestamps.** Block-accurate reads give up to 1.4 ms of grid error on a steady clock, and exactly 0.5 ms at tempos whose pulses fall on whole milliseconds; with the stamps, 0.02 ms |
| D2 | M0 | Burst I2C or DMA for the screen? | Burst |
| D3 | M3 | Per-band saturation? True peak on by default? Linear or minimum-phase oversampler? | No / on / linear. **Decided 2026-12-10: no / on (4X) / linear** |
| D4 | M4 | Default tilt 3 or 4.5 dB/oct; which preset curves ship | 4.5; flat, warm, bright. **Decided 2026-12-11: the default**, unless M4's checks on the module say otherwise (plans/DECISIONS.md U13) |
| D5 | M6 | TRANSIENTS trigger in v1.0? | Only if M6 finishes inside its size. **Decided 2026-12-11: no** (plans/DECISIONS.md G9) |
| D6 | M7 | Number of user preset slots | 16 (plus 8 factory, in the firmware) |
| D7 | M6 | Where GRID goes now that K1 is IN TRIM (2026-12-07) | A GLITCH page setting, with CV from the CV page if M7 adds CV routing to settings. **Decided 2026-12-11: a GLITCH page setting, no CV in v1.0** (every CV jack belongs to its knob; plans/DECISIONS.md G3) |
| D8 | M7 | MIDI's default CC map, and whether a CC on a knob parameter sets its BASE or adds like the knob | One channel (default 1), knob parameters on CC 21-28 in panel order, the rest in page order from CC 30; a CC sets the BASE. **Decided 2026-12-11:** channel 1, the big knobs on CC 21-28, the minis on 29-30, the rest in page order from CC 31; a CC sets the BASE (plans/DECISIONS.md U8) |

## Risks

| Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|
| Gate input jitter too high for 24 PPQN | Medium | Glitch timing feels loose | M0 measures; EXTI timestamps (D1); averaging in the tracker |
| CPU over budget with everything on | Low-medium | Features cut | M3 measures early; overload steps; per-band saturation optional; fast math |
| Screen buzz in the audio | Medium | Audible noise | M0 checks; only send changed frames; burst/DMA transport; option to slow the scope |
| Input clips on hot Eurorack levels | Medium | Distortion before Pollen can do anything | M0 measures; HOME's IN meters show converter clips; K1 IN TRIM brings quiet sources up |
| OPTO / FET models don't feel right | Medium | Characters sound generic | Listening sign-off in M2; models are parametric, tunable without rewrites |
| QSPI write disturbs audio | Low | Dropout on save | Code runs from SRAM; saves are small; measured in M1 |
| OLED burn-in on long sets | Medium over years | Ghost labels | Saver and pixel shift (M7) |
| SYNC button merges with the clock | Certain (hardware) | Stray pulses | Median filter in the tracker; documented; tap only with no clock |
| Scope too slow or too small to be useful | Low-medium | Feature ignored | BIG / MINI views; DIFF view designed for glance; tested in the M7 UX checks |

## Not in v1.0

These were considered and left for later to keep v1.0 focused:

- Audio-rate CV outs.
- More than 3 bands.
- Per-band saturation (D3, 2026-12-10: no).
- TRANSIENTS trigger (unless D5 says yes).
- Saving glitch recordings to flash.
- Typed preset names (a user slot is labelled by the preset it started from, `U2 GLUE+`).
- A second reference capture source (USB).

## Versions and releases

- `v0.x` tags at the milestones above, built and published by CI. Each one lists what changed and what's known not to work yet.
- `main` always builds; work happens on branches per milestone (`m2-master-dsp`, ...). It's merged when the milestone's "done when" holds.
- The settings format version goes up whenever a parameter's *meaning* changes (not when one is added, since tagged storage handles that). Old settings then migrate or reset cleanly.
