# Pollen: roadmap

Where Pollen stands, what is left before v1.0, and how each step is checked. Re-planned 2026-12-13 after M7 part 1. Companion documents: [SCOPE.md](SCOPE.md) (what), [ARCHITECTURE.md](ARCHITECTURE.md) (how it's built), [UX.md](UX.md) (how it's used). The finished milestones' original checks are kept at the end, in [Finished milestones](#finished-milestones).

**The idea v1.0 is built around** (the user, 2026-12-12): the knobs match the output to a target quickly while performing, the menus hold only creative choices, and nothing needs fine-tuning on the small screen. Every remaining step is judged against that.

## Where it stands (2026-12-30)

| Milestone | Built | On the module |
|---|---|---|
| M0 Hardware gate | The hello-world pages | Passed 2026-12-06. Closed: its leftovers moved to later checks (below) |
| M1 Foundations | Done | Boots, saves and restores. The 50 power cycles move into M8's 100 |
| M2 Mastering DSP | Done | Listening sign-off 2026-12-07 |
| M3 Mastering on the module | Done | Passed; **v0.1** tagged 2026-12-10. Open: the level at the jacks (M8) |
| M4 Analyser | Done: the FFT, the spectrum on TONE, the band difference for CV | In the builds the user reported working (2026-12-30); figures not recorded |
| M5 Clock | Done (PRs 4, 8) | In the builds the user reported working (2026-12-30); figures not recorded |
| M6 Glitch | Done (PR 9), then reworked for held play in M7 | In the builds the user reported working (2026-12-30); CPU with a glitch not recorded |
| M7 part 1 Target-first controls | Done: targets, the knob map with SHIFT, the held glitch, DETAIL, MAKEUP AUTO (PR 12); MATCH as a list of 17 targets from the user's reference tracks, SHIFT's values shown (PR 14); the analyser always on the output (PR 15); SAT before the EQ, the EQ's frequencies follow a new target (PR 16). Targets renamed by the user 2026-12-14, listed alphabetically; bands kept two octaves apart (PR 16) and no longer pulled to their ends (PR 17) | In the builds the user reported working (2026-12-30); the match drill's figures not recorded |
| M7 part 2 CV and MIDI | CV page done early (PR 16, [notes/M7.md](notes/M7.md)), screen saver done (PR 18, [plans/SAVER.md](plans/SAVER.md)); MIDI built 2026-12-30 ([notes/M7.md](notes/M7.md)). Encoder acceleration and HOME's pixel shift built 2026-12-30. Left: the mock-ups retired | CV page and saver in the builds the user reported working (2026-12-30); the outs' volts not measured; MIDI not yet run, its pins unconfirmed (`make probe`) |
| M8 Hardening, M9 Release | Not started ([plans/M8-M9.md](plans/M8-M9.md)) | |

**v0.4** was released 2026-12-30. v0.2 and v0.3 were never tagged: M4 to M6 went straight into the target-first work, and v0.4 holds all of it. Next is M7 part 2 (v0.5).

## The road to v1.0

```
v0.1  M0-M3      the mastering chain on the module                       done
      M4-M7.1    analyser, clock, glitch, target-first controls          done
v0.4  Catch-up   everything since v0.1 on the module, released           done
v0.5  M7 part 2  MIDI, the last UX pieces, CV volts                       next (beta)
v0.9  M8         hardening: soak, power, torture audio, calibration      release candidate
v1.0  M9         factory presets with targets, polish, docs, clean install
```

**Sizes** are relative effort: **S** about 1-3 focused days, **M** about 1-2 weeks. Estimates to plan with, not promises.

### Done: M7 part 1 (2026-12-13)

MATCH is a plain list of built-in targets (one per reference track; named by the user 2026-12-14, alphabetical), MATCH (three turns) its second item; capture on the module and the plot page are gone; TONE keeps the spectrum against the target; COMP and BALANCE aim at the loaded preset's gain reduction (P11). SHIFT + a knob shows its value. SAT runs before the EQ, and a new target sends the EQ's frequencies to their best fit (PR 16). The CV page was built ahead of M7 part 2 while the module was away.

### Done: catch-up on the module → v0.4 (2026-12-30)

The user tried the test builds on the module as they came (what they found became PRs 15 to 17), reported on 2026-12-30 that everything is working, and released v0.4. The table is what the catch-up set out to check. That report didn't go row by row and no figures were recorded, so nothing here counts as measured: where a row names a figure, take it when a later milestone needs it (CPU with a glitch and the 30-minute session at the latest in M8, the outs' volts in M7 part 2).

**Goal:** every feature built since v0.1 confirmed on the module in one or two sessions, so CV, MIDI and hardening build on proven ground. Each area's detailed list is in its notes.

| Area | Check | Detail |
|---|---|---|
| Targets | The match drill: from HOME, every band within ±1 dB, PLR within 1 dB and width within 10% in under a minute. Targets hold still while their knob moves. Choosing a target from the list takes effect at once | [notes/M7.md](notes/M7.md), [plans/TARGETS.md](plans/TARGETS.md) |
| SHIFT | Each shift parameter moves with SHIFT held and shows its value; the main knob doesn't jump on release; SHIFT + left turn goes HOME | TARGETS.md |
| Held glitch | Each of the eleven TYPE positions plays from FREEZE with K1, K2 and their shifts only; VARIATION does what the touch view says; GLT QUANT waits for the beat; Clock R and CV 5 / 6 follow. A 30-minute session with a real clock and no dropout or stuck voice. Listening check of each type held | [notes/M6.md](notes/M6.md) |
| Clock | Tempo within 0.1 BPM and `JIT` under 0.1 ms at PPQN 1, 4 and 24; HOLD; taps; Clock L and OUT DELAY AUTO; DOWNBEAT | [notes/M5.md](notes/M5.md) |
| Analyser | A 1 kHz sine lands in the right place on TONE; 20 frames a second or more; SYSTEM's `SC` under 1% (the emulator says 1.4%) | [notes/M4.md](notes/M4.md) |
| CPU | Worst case with a heavy glitch playing under 75% peak (expected about 71%); the LIMIT solve's main-loop time on DEBUG | |
| Power-up | Last state and page come back; safe boot; each BOOT setting; no thump; the splash and the tab strip as designed | [notes/M1.md](notes/M1.md) |
| F3 | The gate and paced frames: noise only with nothing patched, as before | Fix list |
| EQ fit, CV (PR 16) | A new target moves LOW / MID / HIGH FREQ within about 5 s and the hand overrides it; SAT before the EQ sounds as before. CV page: each out follows its SOURCE, CLOCK R's modes. Volts with a multimeter wait for M7 part 2's hardware session | [notes/M7.md](notes/M7.md) |

What had to be fixed on the way is in [notes/M7.md](notes/M7.md). Q1 (tag v0.4 after the catch-up) is closed.

### Next: M7 part 2, MIDI and the last UX pieces → v0.5 beta (M)

Plan and decisions: [plans/M7.md](plans/M7.md) (U1-U12).

- **One hardware session first:** a diagnostics build (`make probe`, built 2026-12-30: `app/probe.cpp`) finds the MIDI pins (needs a MIDI controller with a TRS cable or adapter) and holds each CV out at -5, 0 and +5 V (needs a multimeter). If MIDI can't be reached, v1.0 ships without it and says so (U5).
- **CV page:** OUT (1-6, CL, CR), then SOURCE, POLARITY, OFFSET. Sources: gain reduction per band and the limiter's, the difference from the target in three bands, the glitch envelope and random, input and output level, beat and bar ramps. Defaults: 1-4 gain reduction, 5 envelope, 6 random, CL clock, CR glitch gate. Built 2026-12-13 as OUT 1-6 plus a CLOCK R setting (OFF / GLITCH / BEAT / BAR / CLOCK); Clock L stays on CLOCK's CLK OUT.
- **MIDI:** CC control of every parameter (a CC sets a knob's BASE), learn, program change for F1-F8 and U1-U16, MIDI clock as a clock source (CLOCK → SOURCE: AUTO / SYNC / MIDI). The learnt map belongs to the rig, never to a preset. Built 2026-12-30, ahead of the hardware session.
- **The last UX pieces:** HOME's pixel shift (the screen saver is built: `ui/saver.h`), encoder acceleration tuned on the module, every page drawn by `make screens` and compared in CI (the mock-ups retired). Slowing the analyser as the overload response's first step was taken off the roadmap 2026-12-30: the analyser runs in the main loop, so slowing it frees no time in the audio callback, whose overload this answers, and it would delay TRUE PEAK OFF by a second ([notes/M7.md](notes/M7.md)).

**Done when:**

- Every row of UX.md's controls table checked on the module.
- The UX checks: readable at arm's length; a 30-minute set looking only at HOME; anything hard to find noted and fixed.
- Presets round-trip everything they hold; loading one never changes SYSTEM, CLOCK, CV routing or the MIDI map.
- CV outs within 0.05 V of their setting at -5, 0 and +5 V after calibration.
- MIDI (all but the module's part passes on the host): every parameter reachable by CC and by learn; the learnt map survives power cycles and preset loads; a dense CC stream costs the audio nothing and moves nothing with a click; a CC reaches the engine within 2 ms.

### M8: Hardening → v0.9 release candidate (M)

**Goal:** nothing surprising on stage. Plan: [plans/M8-M9.md](plans/M8-M9.md).

| Area | Test |
|---|---|
| Soak | 8 hours of random edits, preset loads, target changes, held glitches and tempo jumps from a `POLLEN_SOAK` build that drives itself (no computer); no dropouts, no stuck states. A host twin runs in CI |
| Power | 100 power cycles, some during saves: settings and presets always valid (old or new, never corrupt) |
| Upgrade | A unit's saved state and user presets from v0.1 load in v0.9 (with NO TARGET), or reset cleanly with a notice |
| Torture audio | Full-scale squares, DC, silence, noise at +6 dB over the input, ultrasonic content: everything bounded, the limiter holds |
| Clock abuse | Unplug and replug mid-glitch, 60 → 200 BPM jumps, 24 PPQN at 300 BPM |
| CPU and memory | Worst case re-measured with everything on; the overload steps forced; stack high-water marks measured (DTCM is nearly full) |
| Latency | In to out at each LOOKAHEAD; OUT DELAY AUTO lines up Clock L with the audio |
| Levels | The open check from M3, with no calibrated gear: a diagnostics build plays a 100 Hz sine at -6 dBFS and a multimeter's AC volts gives the output's scale; OUT patched to IN gives the input's. Limited peaks sit at 0 dBFS's level whatever CEILING is, and mini R lowers them. The figures go in HARDWARE.md |

**Done when:** all of the above pass, and no open bug affects the audio.

### M9: Release and polish → v1.0 (S-M)

- **Factory presets F1-F8** tuned by ear on the module, on the R5 references (DnB, jungle, dubstep, IDM; club and small PA), after the last optimisation. Each carries the target of the reference it was tuned on. F8 LIVE gets a new character (CHANCE is gone). The input level the presets expect is fixed (-18 dBFS RMS until then).
- **Output noise with nothing patched** (fix list F3, deferred to after v0.9): an open-input detector if the jacks allow one, else a higher default GATE.
- **The polish list** below.
- **Docs:** the manual's last pass on the final firmware (screens regenerated, the *(from v0.5)* marks gone, PDFs), the quick-reference card, the sticker sheet ([plans/LABELS.md](plans/LABELS.md)), release notes.
- **Clean install:** FLASHING.md followed on a machine that has never built Pollen, by someone other than the user (R3).
- **v1.0:** CI's release on the tag, with the `.bin`, checksums and licences; announced only through the GitHub release (R4).

**Done when:** someone other than you can install Pollen and play a set from the quick reference alone.

## Polish for v1.0

Small things that make it feel finished, gathered from the notes. Each lands in the milestone named.

| Item | Why | When |
|---|---|---|
| HOME's pixel shift | The screen saver is in v0.4; HOME's labels still sit still while you play | M7 part 2 |
| Encoder acceleration tuned | Long ranges (frequencies, BPM) should cross in a flick, one slow detent always one step | M7 part 2 |
| Retired settings out of sight | Their ids stay as storage keys, but no page, manual table or MIDI map should show them | M7 part 2 |
| Analyser under 1% CPU | The emulator says 1.4%. If the module agrees: 20 frames a second, or the two FFTs on alternate frames | M7 part 2 |
| CPU margin | About 71% expected of the 75% budget with a heavy glitch; if over, optimise the compressor first (G13) | M8 |
| Memory headroom | DTCM holds 108 of its 112 KB: new buffers go to SDRAM or D2; measure the stacks | M8 |
| Built-in target names | Allude to the songs, not their titles (Q2) | Done (v0.4) |
| One pass over every screen word | Spelling, units, notices; the same names as the manual and stickers | M9 |
| Release notes on every tag | What changed and what's known not to work yet | From v0.4 |

**Known and accepted, don't re-engineer:** a hand turning a knob for over 2 s without a pause loses the touch view; the SYNC button merges with a patched clock (hardware: the tracker ignores strays); the bootloader is reached only with the Patch SM's buttons, never from a menu.

## Decided 2026-12-13

| ID | Question | Decided (the user) |
|---|---|---|
| Q1 | Tag **v0.4** once the catch-up passes? | Yes |
| Q2 | Names of the built-in targets, measured from the user's reference tracks (the repository is public) | Names that allude to the songs without being their titles (for example `RETINA`, `VENETIAN`). Renamed by the user 2026-12-14 to mostly artist or genre (`CHASE`, `SNARES 1`, `FOUR TET`), listed alphabetically. Only measurements ship, never audio |

## What the module sessions need

| Session | Equipment |
|---|---|
| M7 part 2 hardware check | A MIDI controller with TRS (or a DIN-to-TRS adapter, type A or B), a multimeter |
| M8 | A multimeter, an audio interface with two inputs (latency), a smart plug on a timer helps with the power cycles (H2) |

## Fix list

Bugs found on the module, and features found missing that the user expected. Each is checked on the module before it is closed.

| ID | Found | Symptom | Status |
|---|---|---|---|
| F1 | 2026-12-07 | SYSTEM → UPDATE froze the module | **Closed:** UPDATE removed (the bootloader waited for USB with no screen). The bootloader is reached with the Patch SM's RESET and BOOT buttons only (FLASHING.md) |
| F2 | 2026-12-07 | No spectrum | **Built** (M4): the analyser feeds TONE and the targets. The SCOPE / MATCH plot page is being retired (the user, 2026-12-12). In v0.4 |
| F3 | 2026-12-10 | High-pitched noise at the output with nothing patched | The engine adds none: it is gain on the input's floor, where the screen's I2C traffic is picked up. A gate after IN and paced screen frames fixed it with a cable in and in BYPASS; it remains only with nothing patched. **Deferred to after v0.9** (the user, 2026-12-10): M9. Details in [notes/M3.md](notes/M3.md) |

## Decisions

Earlier decisions are in [plans/DECISIONS.md](plans/DECISIONS.md) (C, G, U, H, R; all decided 2026-12-11) and [plans/TARGETS.md](plans/TARGETS.md) (P1-P11, 2026-12-12).

| ID | Question | Decided |
|---|---|---|
| D1 | Block-accurate clock or EXTI timestamps? | EXTI stamps (2026-12-10): block reads gave up to 1.4 ms of grid error, the stamps 0.02 ms |
| D2 | Burst I2C or DMA for the screen? | Burst (in use since M1) |
| D3 | Per-band saturation? True peak on by default? Oversampler phase? | No / on (4X) / linear (the user, 2026-12-10) |
| D4 | SCOPE's default tilt and preset curves | 4.5 dB/oct (2026-12-11, U13). The curves leave with the plot page |
| D5 | TRANSIENTS trigger in v1.0? | No (2026-12-11, G9) |
| D6 | User preset slots | 16, plus 8 factory |
| D7 | Where GRID goes | SHIFT + K1 since M7 (was a GLITCH page setting, G3) |
| D8 | MIDI's default CC map | Channel 1, big knobs on CC 21-28, minis 29-30, the rest in page order from CC 31; a CC sets the BASE (U8) |

## Risks

| Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|
| Targets don't settle on real material on the module | Medium | The core idea of v1.0 weakened | Seen and fixed before v0.4 (PRs 15 to 17); the host twins (`make match`, `make match-sim`) to reproduce what the module shows |
| MIDI pins can't be found | Medium | No MIDI | The diagnostics build first; v1.0 ships without it and says so (U5) |
| CPU over budget with a glitch and everything on | Low-medium | Features slowed or shed | Overload steps; compressor optimised first (G13) |
| Out of fast memory | Certain if ignored | Firmware won't link | New buffers in SDRAM or D2 (`POLLEN_D2_BSS`); `make firmware` stops past 112 KB of DTCM |
| Input clips on hot Eurorack levels | Medium | Distortion before Pollen can act | HOME's IN meters; mini L IN from silent to +12 dB |
| QSPI write disturbs audio | Low | Dropout on save | Code runs from SRAM; saves are small; checked in M8's soak |
| OLED burn-in on long sets | Medium over years | Ghost labels | Saver and pixel shift (M7 part 2) |
| SYNC button merges with the clock | Certain (hardware) | Stray pulses | The tracker ignores strays; documented |

## Not in v1.0

Considered and left for later, to keep v1.0 focused:

- Capturing a reference on the module (removed 2026-12-12: targets come built in or with presets).
- Continuous target following (MATCH applies once, when asked, with an undo).
- MIDI out (unless the pin turns up free in the hardware check: then clock out).
- Audio-rate CV outs; an LED meter on a clock out.
- A CV calibration page (constants measured once instead, U4).
- More than 3 bands; per-band saturation (D3).
- TRANSIENTS trigger (D5); CHANCE's automatic glitches.
- Saving glitch recordings to flash.
- Typed preset names (a user slot is labelled by the preset it started from, `U2 GLUE+`).

## Versions and releases

- Tags: v0.1 (2026-12-10), v0.4 (2026-12-30), **v0.5** beta, **v0.9** release candidate, **v1.0**. CI builds and publishes each one, with the notes in [releases/](releases) (`docs/releases/<tag>.md`: what changed and what's known not to work yet; write it before tagging) and the manual and quick reference as PDFs.
- `main` always builds; work happens on branches and lands through pull requests.
- The settings format version goes up whenever a parameter's *meaning* changes (not when one is added: tagged storage handles that). Old settings then migrate or reset cleanly.

## Finished milestones

The checks each milestone was built against. The host tests and notes refer to them (for example "ROADMAP M2").

### M0: Hardware gate

**Status:** the hello-world pages passed on hardware 2026-12-06 (the big knobs need rack power: on USB power alone they read +5 V). **Closed 2026-12-13**, its leftovers moved: the CLOCK IN page's tempo and jitter are M5's CLOCK page (the catch-up), the SCREEN page's frame time is DEBUG's (and burst I2C has served since M1, D2), the audio calibration is M8's Levels row, the CV calibration M7 part 2's hardware session.

### M1: Foundations

**Status:** done. Board layer, core (parameter table, ParamStore, commands, meters, the settings ring with power-cut tests, presets, boot restore with fade-in and safe boot), UI (canvas, widgets, page ring, input model), host tests, `make screens`, CI with firmware and releases ([notes/M1.md](notes/M1.md)).

**Done when:** CI green on all jobs (done); settings survive 50 power cycles, including pulls during a save (moved into M8's 100); screens match on host and module; passthrough under 5% CPU (overtaken: the engine runs).

### M2: Mastering DSP, offline

**Status:** done; listening sign-off 2026-12-07 ([notes/M2.md](notes/M2.md)).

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

Plus renders of a listening corpus through each compressor character, and host CPU figures per block.

### M3: Mastering on the module → v0.1

**Status:** done; v0.1 released 2026-12-10 ([notes/M3.md](notes/M3.md)). Per-stage peak CPU on DEBUG: IN 1.1%, EQ 4.7%, CMP 28.4%, SAT 17.0%, LIM 8.8%.

| Check | Pass |
|---|---|
| CPU worst case | Under 60% average, 75% peak. **Passed** 2026-12-10: 65% peak (M/S, OPTO every band, SC HPF, TUBE full drive, 5 ms lookahead, TRUE PEAK 4x) |
| Stability | No dropouts in a 2-hour run at worst-case settings. **Passed** 2026-12-10 |
| Ceiling | Limited peaks at the jacks at 0 dBFS's level whatever the ceiling, and mini R lowers them. **Open:** moved to M8's Levels row |
| v0.1 | Released through CI. **Tagged 2026-12-10** |

### M4: Analyser (was: spectrum scope and references)

**Status:** done, in v0.4 ([notes/M4.md](notes/M4.md)). The SCOPE page, its views and the reference slots were built, then retired by the target-first work: targets come with presets and built in, and TONE shows the spectrum against them.

| Check | Pass |
|---|---|
| Sine at 10 test frequencies | Lands in the right column ±1 (host: passed) |
| Pink noise | Flat ±1.5 dB with 3 dB/oct tilt (host: passed) |
| Capturing a signal and replaying it | DIFF within ±0.5 dB (host: passed; capture since retired) |
| Join between the two FFTs | No step at the hand-over column (host: passed) |
| Scope cost | Under 1% CPU, measured on the module (not recorded yet) |
| Frame rate | ≥ 20 frames a second on the module (not recorded yet) |

### M5: Clock tracker

**Status:** built and host-tested, follow-ups C1-C6 merged, in v0.4; the module checklist's figures not recorded ([notes/M5.md](notes/M5.md)).

| Check | Pass |
|---|---|
| Lock | Within 2 beats |
| Grid error | Under 0.5 ms against a steady external clock over 10 minutes (host: 0.02 ms) |
| Stray pulse (a SYNC press) | Doesn't move the tempo by more than 0.5% |
| Clock stops | HOLD keeps the tempo |

### M6: Glitch engine

**Status:** built, listening sign-off of the renders 2026-12-12, then reworked for held play in M7 part 1 (one VARIATION per type, no GLITCH page, no CHANCE), in v0.4; the module checklist's figures not recorded ([notes/M6.md](notes/M6.md)).

Host tests: every type finite and bounded; repeat lengths sample-accurate against a synthetic clock; splices click-free above SMOOTH 1 ms; the glitch → mastering chain under the ceiling. (CHANCE's statistics passed too, before CHANCE was retired.)

**Done when** (updated for the held glitch): host tests pass; a 30-minute session on the module with a real clock and held glitches, no dropout or stuck voice; CPU within M3's budget; a listening check of each type.
