# Pollen

Firmware for the dsp.coffee **Kali** (Daisy Patch SM) Eurorack module: clock-synced glitches and beat repeat, played by holding FREEZE, then a mastering chain: saturation, EQ, 3-band compressor with FET / opto / VCA character per band, width and a lookahead limiter. Pick a target measured from a reference mix; Pollen listens and shows each mastering knob where it would have to go to match it.

**Status:** in development. **v0.4** is the current release ([download](https://github.com/liamjames/pollen/releases), [what's new](docs/releases/v0.4.md)): the mastering chain, the clock tracker, the held glitch, the target-first controls with MATCH, the CV page and the screen saver. Next is v0.5, which adds MIDI ([docs/ROADMAP.md](docs/ROADMAP.md)). The user manual is in [docs/manual](docs/manual/README.md). Builds of every branch are on the repository's Actions page (artifact `Pollen-BOOT_SRAM`).

## Documents

| | |
|---|---|
| [Manual](docs/manual/README.md) | How to install and play Pollen; `make manual` builds it and the quick-reference card |
| [SCOPE.md](docs/SCOPE.md) | What Pollen does |
| [ARCHITECTURE.md](docs/ARCHITECTURE.md) | Code layout, real-time rules, data flow, memory, build |
| [UX.md](docs/UX.md) | Screens and controls on the 128x32 OLED, with mock-ups in [docs/ux](docs/ux) |
| [ROADMAP.md](docs/ROADMAP.md) | Milestones and their checks |
| [HARDWARE.md](docs/HARDWARE.md) | The Kali's I/O |
| [Release notes](docs/releases) | What each release adds, and what's known not to work yet |
| [FLASHING.md](docs/FLASHING.md) | Putting the firmware on a Kali (Daisy bootloader, then Pollen) |

## Build and test

```sh
make host-test               # DSP tests on your computer (C++17, ASan + UBSan)
make host-test CXX=clang++
make arm-check               # DSP compiled for the Cortex-M7 (arm-none-eabi-g++ on PATH)
make arm-test                # the engine as the firmware builds it, on QEMU's Cortex-M7 (qemu-system-arm)
python3 tools/ux_mock.py     # redraw the UX mock-ups (needs the libDaisy submodule for its fonts)
make firmware                # build/firmware/Pollen.bin (arm-none-eabi-gcc on PATH)
make flash                   # upload it through the Daisy bootloader: see docs/FLASHING.md
```

Clone with `--recursive` (or `git submodule update --init`) for libDaisy v9.0.0.

## Licence

PolyForm Noncommercial 1.0.0. See [LICENSE.md](LICENSE.md).
