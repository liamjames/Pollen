# Pollen

Firmware for the dsp.coffee **Kali** (Daisy Patch SM) Eurorack module: clock-synced glitches and beat repeat, played by holding FREEZE, then a mastering chain: EQ, 3-band compressor with FET / opto / VCA character per band, saturation, width and a lookahead limiter. Each preset carries a target taken from a reference mix; Pollen listens and shows each mastering knob where it would have to go to match it.

**Status:** in development. v0.1 (the mastering chain on the module) is released; the clock tracker, the glitch engine and the scope are built (M4-M6), and M7 part 1, the target-first controls, is on its way to the module ([docs/ROADMAP.md](docs/ROADMAP.md)). The user manual is in [docs/manual](docs/manual/README.md). Builds of every branch are on the repository's Actions page (artifact `Pollen-BOOT_SRAM`).

## Documents

| | |
|---|---|
| [Manual](docs/manual/README.md) | How to install and play Pollen; `make manual` builds it and the quick-reference card |
| [SCOPE.md](docs/SCOPE.md) | What Pollen does |
| [ARCHITECTURE.md](docs/ARCHITECTURE.md) | Code layout, real-time rules, data flow, memory, build |
| [UX.md](docs/UX.md) | Screens and controls on the 128x32 OLED, with mock-ups in [docs/ux](docs/ux) |
| [ROADMAP.md](docs/ROADMAP.md) | Milestones and their checks |
| [HARDWARE.md](docs/HARDWARE.md) | The Kali's I/O |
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
