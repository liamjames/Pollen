# Pollen

Firmware for the dsp.coffee **Kali** (Daisy Patch SM) Eurorack module: clock-synced glitches and beat repeat, then a mastering chain: EQ, 3-band compressor with FET / opto / VCA character per band, saturation, lookahead limiter. A small spectrum scope shows the output against a stored reference trace.

**Status:** in development. The offline mastering DSP is done ([docs/notes/M2.md](docs/notes/M2.md)); the firmware builds (passthrough, HOME and SYSTEM pages, settings storage) but hasn't yet been run on the module ([docs/notes/M1.md](docs/notes/M1.md)).

## Documents

| | |
|---|---|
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
python3 tools/ux_mock.py     # redraw the UX mock-ups (needs the libDaisy submodule for its fonts)
make firmware                # build/firmware/Pollen.bin (arm-none-eabi-gcc on PATH)
make flash                   # upload it through the Daisy bootloader: see docs/FLASHING.md
```

Clone with `--recursive` (or `git submodule update --init`) for libDaisy v9.0.0.

## Licence

PolyForm Noncommercial 1.0.0. See [LICENSE.md](LICENSE.md).
