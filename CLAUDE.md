# Pollen: notes for Claude

Eurorack firmware for the dsp.coffee Kali (Daisy Patch SM, STM32H750, 48 kHz). Read the docs before designing anything: `docs/SCOPE.md` (what), `docs/ARCHITECTURE.md` (how; authoritative for layout and real-time rules), `docs/UX.md` (screens and controls), `docs/ROADMAP.md` (order and done-when checks), `docs/HARDWARE.md` (I/O).

## Status

- Working on M2 DSP offline, ahead of M0/M1 (no hardware in the loop yet). Progress and measured results: `docs/notes/M2.md`. Keep it updated as blocks land.
- Done: `dsp/util` (math, fastmath, smooth, biquad designs, SVF realisation), `dsp/master/eq.h`, `crossover.h`, `comp_vca.h`, `comp_fet.h`, `comp_opto.h`, `multiband.h` (all three characters per band, crossfaded on a switch), `limiter.h`, `saturator.h` (with `dsp/util/oversampler.h` from KALI SMASH), `dsp/engine.h` (the chain, per-block and global bypass, `Latency()`).
- Compressor rule (from the user, 2026-12-07): THRESHOLD, RATIO, KNEE, ATTACK, RELEASE and MAKEUP are user settings with the same meaning on every character; VCA / FET / OPTO differ only in modelled behaviour (detector, gain dynamics, colour), never by fixing or overriding those values.
- M2 still to do: the listening sign-off. Renders and CPU figures are in `docs/notes/M2.md`; after the optimisation pass the emulator puts the chain at 43-56% with the settings still, 69% with every parameter moving (KALI SMASH's 1.6 cycles per instruction), inside M3's budget. Optimisations must keep renders bit-identical unless there's a reason (compare against a build of the previous commit).
- M0: the existing hello-world pages passed on hardware (2026-12-06). The knobs need rack power; on USB power alone they read +5 V. Still to build on kali-blank: CLOCK IN and SCREEN pages, audio and CV calibration.
- The board layer (`board/kali/kali.h`), firmware and UI come from `liamjames/kali-blank` in M1.

## Commands

- `make host-test` (add `CXX=clang++` for clang): tests with ASan + UBSan, plus the strict compile of the DSP headers.
- `make arm-check`: DSP headers built with arm-none-eabi-g++ for the Cortex-M7. Locally the toolchain may be at `/home/user/deps/xpack-arm-none-eabi-gcc-14.2.1-1.1/bin`.
- `make renders`: synthetic corpus (`tools/make_corpus.py`, numpy + scipy) through every preset to `build/renders/`; `build/host/render IN.wav OUT.wav --preset fet key=value ...` for anything else.
- `make cpu-emu` (needs `pip install unicorn pyelftools`): instructions per block on a Cortex-M7 in Unicorn; `make cpu-host` times the blocks on this computer.
- `python3 tools/ux_mock.py`: UX mock-ups to `docs/ux/` (needs the libDaisy submodule).

## Rules

- `dsp/`, `core/`, `ui/` are platform-free, header-only C++17: no libDaisy, no heap, no exceptions, no RTTI. They must pass `make strict` / `make arm-check` (`-Wdouble-promotion -Wfloat-conversion -Wshadow`).
- Process in float; design filters in double. Run filters as SVFs (`dsp/util/svf.h`), not direct form.
- Anything a parameter can move must be smoothed and tested click-free (`run::ClickResidual` in `host/tests/run.h`).
- Every block lands with host tests that check the ROADMAP M2 criteria and print their measurements with `METRIC`.
- Code derived from KALI SMASH keeps its `Required Notice:` header and credits Bribery (see `LICENSE.md`).
- Give DSP classes with non-zero member defaults a user-provided constructor, so static instances land in .bss, not .data (check `make arm-check`).
- Report results as measurements, not code dumps.
- Firmware builds of the DSP need `-fno-tree-loop-distribute-patterns` (newlib-nano's memmove is byte-at-a-time).
