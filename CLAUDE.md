# Pollen: notes for Claude

Eurorack firmware for the dsp.coffee Kali (Daisy Patch SM, STM32H750, 48 kHz). Read the docs before designing anything: `docs/SCOPE.md` (what), `docs/ARCHITECTURE.md` (how; authoritative for layout and real-time rules), `docs/UX.md` (screens and controls), `docs/ROADMAP.md` (order and done-when checks), `docs/HARDWARE.md` (I/O).

## Status

- M2 (mastering DSP, offline) is done: listening sign-off from the user on 2026-12-07. Results: `docs/notes/M2.md`.
- M1 host-side core done (2026-12-07), ahead of the hardware: `core/params.h` (table, ParamSet, ParamStore), `core/engine_map.h`, `core/commands.h`, `core/settings.h` (ring, journalled user presets, autosave, power-cut tested), `core/presets.h` (F1-F8 drafts; `render --preset punch` etc.). Notes: `docs/notes/M1.md`. Also done: Meters seqlock, ScopeRing, `ui/` (canvas, fonts, formatting, input model, widgets, page ring, HOME and SYSTEM, generic edit pages, COMP's BAND) and `make screens`. Board layer and firmware done too, built in CI but not yet run: `board/kali/kali.h` (kali-blank's, with the burst OLED transport, `Blit`, contrast, DWT cycles), `app/` (passthrough callback with fade-in, QSPI storage, main loop), `core/boot.h` (power-up). First boot on the module 2026-12-07, after moving the storage to `0x7E0000` (H750 erratum: never read the QSPI chip's last bytes through the memory map). Flashing: `docs/FLASHING.md` (Daisy bootloader first; dfu-util 0.11, not 0.10 on Windows). Bring-up diagnostics: `make -C app POLLEN_DIAG=1`. Still to do in M1: the rest of the module checks (list in `docs/notes/M1.md`, On the module).
- M3 started: the engine runs in the audio callback with the knobs (`app/audio.cpp`, `docs/notes/M3.md`); every block confirmed audible on the module (2026-12-07). Since then: K1 IN TRIM, wide knob ranges, HOME's IN meters, `make arm-test` (QEMU), the PRESETS page (load/save, three turns); K1, the IN meters, K7, TILT and PRESETS passed on the module (2026-12-07). Touch view and KNOB POP (`ui/touch.h`) passed on the module; accepted limitation: a hand turning over 2 s without a pause loses the view (don't re-engineer it). EQ plot page (curve from `eq::analog`, `ui::EqDb`) passed on the module. SAT and LIMIT panels (`sat::StaticCurve`, LIMIT history), mini R OUTPUT (after the limiter, not on BYPASS; fully anticlockwise silent) and the KNOBS page (every knob's BASE) passed on the module. The overload response (`core/overload.h`) is host-tested only. Limiter makeup (the user, 2026-12-07): CEILING is made up to 0 dBFS (`LimiterSettings::makeup`, on in `ToEngine`), since mini R sets the level; not yet checked on the module. SYSTEM → UPDATE removed (the user: too easy to hit in a performance); the bootloader is the Patch SM's RESET + BOOT buttons only, so don't add a menu route back. v0.1 is M3's release (ROADMAP), so don't tag the M1 build v0.1.
- Knob rule (from the user, 2026-12-07): a control on a knob gets an extreme range (the far end must be obviously audible); page-only settings keep mastering-sensible ranges. K1 is IN TRIM; GRID moves off K1 (ROADMAP D7). Widen ranges by raising min/max and knob_range at the same 0.1 step, so stored values keep their meaning.
- ParamId values are storage keys: append new ones, never renumber or reuse.
- Done: `dsp/util` (math, fastmath, smooth, biquad designs, SVF realisation), `dsp/master/eq.h`, `crossover.h`, `comp_vca.h`, `comp_fet.h`, `comp_opto.h`, `multiband.h` (all three characters per band, crossfaded on a switch), `limiter.h`, `saturator.h` (with `dsp/util/oversampler.h` from KALI SMASH), `dsp/engine.h` (the chain, per-block and global bypass, `Latency()`).
- Compressor rule (from the user, 2026-12-07): THRESHOLD, RATIO, KNEE, ATTACK, RELEASE and MAKEUP are user settings with the same meaning on every character; VCA / FET / OPTO differ only in modelled behaviour (detector, gain dynamics, colour), never by fixing or overriding those values.
- CPU (emulator, KALI SMASH's 1.6 cycles per instruction): 43-56% with the settings still, 69% with every parameter moving, inside M3's budget. Optimisations must keep renders bit-identical unless there's a reason (compare against a build of the previous commit).
- UX decisions from the user (2026-12-07): per-band CHARACTER / THRESHOLD / RATIO / KNEE / ATTACK / RELEASE / MAKEUP on COMP with BAND = ALL; 8 factory + 16 user presets (presets hold the sound, not SYSTEM / CLOCK / CV routing / scope); last state restored at power-up with a fade-in; EQ page shows the spectrum, target and crossover splits. See `docs/UX.md`.
- M0: the existing hello-world pages passed on hardware (2026-12-06). The knobs need rack power; on USB power alone they read +5 V. Still to build on kali-blank: CLOCK IN and SCREEN pages, audio and CV calibration.
- `board/kali/kali.h` is copied from `liamjames/kali-blank` with Pollen's changes listed at its top; copy fixes back by hand.

## Commands

- `make host-test` (add `CXX=clang++` for clang): tests with ASan + UBSan, plus the strict compile of the DSP headers.
- `make arm-check`: DSP headers built with arm-none-eabi-g++ for the Cortex-M7. Locally the toolchain may be at `/home/user/deps/xpack-arm-none-eabi-gcc-14.2.1-1.1/bin`.
- `make renders`: synthetic corpus (`tools/make_corpus.py`, numpy + scipy) through every preset (the character presets and the factory F1-F8) to `build/renders/`; `build/host/render IN.wav OUT.wav --preset fet key=value ...` for anything else.
- `make cpu-emu` (needs `pip install unicorn pyelftools`): instructions per block on a Cortex-M7 in Unicorn; `make cpu-host` times the blocks on this computer.
- `make arm-test` (needs `qemu-system-arm`): the engine built as the firmware builds it, run on QEMU's Cortex-M7 (mps2-an500, with the double FPU Unicorn lacks) against the host's figures. Use it first when the module and the host disagree.
- `python3 tools/ux_mock.py`: UX mock-ups to `docs/ux/` (needs the libDaisy submodule).
- `make screens`: the real `ui/` pages to `build/screens/`; `python3 tools/compare_screens.py build/screens docs/ux comp comp-char comp-all sat-off preset-load preset-save touch-knob eq-plot eq-plot-off sat-tape sat-xfmr sat-tube limit-hist knobs` checks them against the mock-ups (CI does).
- `python3 tools/gen_fonts.py`: regenerates `ui/fonts.h` from libDaisy's fonts.
- `make firmware`: libDaisy, then `build/firmware/Pollen.bin` (BOOT_SRAM), failing over 450 KB. Needs arm-none-eabi-gcc on PATH and `git submodule update --init --recursive` in `lib/libDaisy` (googletest not needed). `make flash` uploads it to the Daisy bootloader.

## Rules

- Only `board/` and `app/` include libDaisy. `dsp/`, `core/`, `ui/` are platform-free, header-only C++17: no libDaisy, no heap, no exceptions, no RTTI. They must pass `make strict` / `make arm-check` (`-Wdouble-promotion -Wfloat-conversion -Wshadow`).
- Process in float; design filters in double. Run filters as SVFs (`dsp/util/svf.h`), not direct form.
- Anything a parameter can move must be smoothed and tested click-free (`run::ClickResidual` in `host/tests/run.h`).
- Every block lands with host tests that check the ROADMAP M2 criteria and print their measurements with `METRIC`.
- Code derived from KALI SMASH keeps its `Required Notice:` header and credits Bribery (see `LICENSE.md`).
- Give DSP classes with non-zero member defaults a user-provided constructor, so static instances land in .bss, not .data (check `make arm-check`).
- Report results as measurements, not code dumps.
- Firmware builds of the DSP need `-fno-tree-loop-distribute-patterns` (newlib-nano's memmove is byte-at-a-time).
