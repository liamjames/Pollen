# Pollen: project architecture

How Pollen's firmware is organised: the code layout, what runs where and when, how data moves between the audio callback and the rest, memory and storage, and how it is built and tested. Companion documents: [SCOPE.md](SCOPE.md) (what Pollen does), [UX.md](UX.md) (screens and controls), [ROADMAP.md](ROADMAP.md) (the order it gets built in), [HARDWARE.md](HARDWARE.md) (the module).

## Principles

1. **The audio callback never waits.** No locks, no allocation, no I2C, no flash access, no `printf` in it. The only blocking call allowed is the 2-byte SPI write to the CV DAC, and only when a value changed.
2. **All DSP and UI logic is platform-free C++.** It compiles on a computer as well as the module, so it can be tested, rendered to WAV and drawn to PNG without hardware. Only `board/` and `app/` know about libDaisy.
3. **One table describes every parameter.** Its name, range, default, unit, formatting, page, whether a knob or CV can move it and how it is stored all come from one place. The UI, presets, storage and modulation are all driven by that table, so adding a parameter is one line plus the DSP that uses it.
4. **Measured, not assumed.** CPU per block, latency, crossover flatness, limiter ceiling and screen frame time all have automated checks. The CPU budget in SCOPE.md is a hypothesis until Milestone 3 measures it.
5. **Fail soft.** If the CPU runs short, Pollen sheds optional work (true-peak detection, scope frame rate) before audio glitches. Settings that won't load fall back to defaults; they never crash the module.

## Repository

Pollen gets **its own repository** (`liamjames/pollen`), created from `kali-blank`, licensed **PolyForm Noncommercial 1.0.0**.

Why separate:
- `kali-blank` stays a clean template under whatever licence you choose for it.
- Pollen reuses KALI SMASH code, and that code's noncommercial terms then apply to the project that contains it.

The board layer (`kali.h`) is copied across; it's small and stable, and changes can be copied back by hand.

```
pollen/
├── LICENSE.md                    PolyForm Noncommercial 1.0.0, Required Notice lines (Pollen, and KALI SMASH for reused parts)
├── Makefile                      firmware (BOOT_SRAM) and host targets
├── lib/libDaisy/                 submodule, v9.0.0
├── board/kali/                   hardware: kali.h (from kali-blank) + burst OLED transport, gate edge timestamps
├── dsp/                          platform-free, header-only C++17, float only
│   ├── util/                     fastmath, smoothers, delay lines, ring buffers, biquad/SVF, crossfade, oversampler (KALI SMASH)
│   ├── glitch/                   recorder, read head (voice), glitch types, repeat scheduler
│   ├── master/                   eq, crossover, comp_vca, comp_fet, comp_opto, multiband, saturator, limiter
│   ├── analysis/                 meters, envelope followers, transient detector, spectrum (FFT columns, references)
│   └── engine.h                  pollen::Engine: the whole chain, one Process(block) call
├── core/                         platform-free logic
│   ├── params.h                  ParamId, ParamDef table, ParamSet, ParamStore
│   ├── engine_map.h              parameter values (+ knobs) -> EngineParams
│   ├── presets.h                 the factory presets F1-F8
│   ├── modulation.h              knob + CV + base resolution, smoothing
│   ├── clock.h                   clock tracker: edges -> tempo, phase, grid
│   ├── cv_sources.h              what the CV and clock outs can carry
│   ├── settings.h                tagged storage format, settings ring, user presets (journalled), autosave
│   └── commands.h                multi-parameter actions (preset load, init, capture)
├── ui/                           platform-free
│   ├── canvas.h                  128x32 1-bit framebuffer, libDaisy fonts, text clipped to regions, primitives
│   ├── widgets.h                 header, focus value, footer, panel, meters, bar, touch view, notice, confirm
│   ├── pages/                    one file per page (home, scope, glitch, clock, eq, comp, sat, limit, cv, knobs, presets, system)
│   └── ui.h                      page ring, input events -> edits, overlays, timers
├── app/                          firmware only
│   ├── main.cpp                  init, main loop scheduler
│   ├── audio.cpp                 the audio callback
│   ├── storage_qspi.cpp          settings, presets and references in QSPI flash
│   └── display.cpp               canvas -> OLED, frame pacing
├── host/                         computer only
│   ├── render.cpp                WAV in -> Pollen -> WAV out, with parameters on the command line
│   ├── tests/                    DSP, clock, params, storage and UI tests
│   ├── screens.cpp               every page drawn by the real ui/ code -> PNG
│   └── profile/                  CPU estimate in an emulator (KALI SMASH's boot_emu.py approach)
├── tools/                        halfband.py, flash.sh
└── docs/
```

**Rule: dependencies only point down.** `app` → `ui` and `core` → `dsp` → `dsp/util`. Nothing in `dsp`, `core` or `ui` includes a libDaisy header. The host build enforces this, because those directories compile without libDaisy on the include path.

## What runs where

```
┌──────────────────────────────────────────────────────────────────────────────────────────┐
│ AUDIO CALLBACK  (SAI DMA interrupt, every 48 samples = 1 ms, highest priority)           │
│  1 read controls          knobs, minis, gates, encoders (kali::ProcessAllControls)        │
│  2 clock                  gate edges -> ClockTracker -> tempo, beat phase, grid position   │
│  3 commands               apply queued multi-parameter actions (preset load...) at once    │
│  4 resolve parameters     ParamStore + knob x CV + bases -> smoothed engine params         │
│  5 engine.Process         glitch -> EQ -> 3-band comp -> sat (4x) -> limiter               │
│  6 publish                meters (seqlock), scope samples (ring), events                   │
│  7 outputs                6 CV outs (SPI on change), 2 clock outs                          │
├──────────────────────────────────────────────────────────────────────────────────────────┤
│ GATE EDGE INTERRUPT (optional, decided in M5)  EXTI on PG13/PG14: timestamp edges with the │
│  SAI sample counter so the clock is sample-accurate instead of 1 ms-accurate              │
├──────────────────────────────────────────────────────────────────────────────────────────┤
│ MAIN LOOP  (everything else, never time-critical)                                         │
│  input events -> UI -> parameter edits / commands                                         │
│  spectrum: when 512 new samples are in, decimate, FFT, update columns (~20 per second)    │
│  draw: the current page into the canvas, then canvas -> OLED, at most 30 frames per second │
│  storage: autosave 3 s after the last edit; preset and reference writes                    │
│  housekeeping: CPU statistics, overload response, screen saver                            │
└──────────────────────────────────────────────────────────────────────────────────────────┘
```

### Budgets

| Context | Budget | Watched by |
|---|---|---|
| Audio callback | < 60% of the 1 ms block on average, < 75% worst case | CPU meter (avg and peak) on SYSTEM; DWT cycle counts per stage in profiling builds |
| Main loop frame | ~33 ms (30 fps); a full OLED frame should be ~5 ms with the burst transport | Frame time on the DEBUG page |
| Gate interrupt | < 1 µs: read a counter, store a timestamp | n/a |

### Overload response

The callback measures itself every block. If its peak passes 85% of the block for more than 100 ms, the main loop steps down, one level each second until it stays below 75%:

1. Scope frame rate halved.
2. True-peak detection off.
3. Per-band saturation (if built in) back to full-band.

A notice says what happened: `CPU: TRUE PEAK OFF`. Audio is never what gets cut.

## Data flow between contexts

```
         main loop                                   audio callback
 ┌───────────────────────┐                     ┌──────────────────────────┐
 │ UI edits one param    │──── ParamStore ────>│ reads values each block  │  single 32-bit words: atomic on M7
 │ preset load / init /  │─ Command queue ────>│ applies at block start,  │  SPSC ring, fixed size
 │ capture reference     │   (SPSC)            │ with a 10 ms crossfade   │
 │                       │<─── Meters ─────────│ writes every block       │  seqlock: never torn, never blocks
 │ spectrum FFT          │<─── ScopeRing ──────│ 48 mono samples a block  │  SPSC float ring, drops if full
 │ event counters        │<─── kali events ────│ encoder turns, presses   │  monotonic counters (kali.h)
 └───────────────────────┘                     └──────────────────────────┘
```

- **ParamStore**: `int32_t` raw values (steps), one per `ParamId`, read and written as single words. A single edit is atomic by nature.
- **Commands** change many parameters at once (load preset, init all, load reference). The UI never writes them field by field while audio runs. It posts a command, and the callback applies it between blocks under a short crossfade, so a preset change never plays half-old, half-new settings.
- **Meters** (band and limiter gain reduction, in/out peaks, glitch state, tempo, beat phase) are a small struct behind a sequence counter: the writer bumps it before and after writing, and the reader retries if it changed. The writer never waits.
- **ScopeRing** carries post-limiter mono (or the chosen channel) to the spectrum analyser, 1 s deep. A slow main loop drops old samples rather than ever blocking audio.

## Parameters

```cpp
struct ParamDef {                // core/params.h
    ParamId            id;       // stable number, never reused: it is the storage key (and the table index)
    const char*        name;     // <= 10 characters (<= 7 for per-band ones: the UI prefixes LO/MD/HI/ALL)
    int32_t            min, max, def;
    Curve              curve;    // LINEAR (raw x a), LOG (a x 10^(raw / b): b steps a decade), ENUM
    Unit               unit;     // DB, HZ, MS, PCT, RATIO, MIN, NONE
    float              a, b;
    const char* const* names;    // for ENUM, each <= 7 characters
    Page               page;
    uint8_t            order;    // place on the page
    uint16_t           flags;    // KNOB, CV, SAVED, PRESET, SMOOTH, XFADE, BAND, OFF_AT_MIN
    int32_t            knob_range; // KNOB: raw steps across the knob's travel
};
```

- A compile-time check covers every id (defined once, at its index), range, default and name length.
- **Frequencies** step 80 to the decade (about 1/24 octave), **times** 40, so 100 Hz, 1 kHz, 10 ms land exactly. A host test checks that every raw step of every parameter maps to physical units and back exactly.
- **Per-band** compressor settings are three consecutive ids each (`BandId(kCompThresh, band)`).

- **Raw steps, mapped in one place.** Values are stored as integer steps (as KALI SMASH does), so display, storage and presets are exact. `ToPhysical(id, raw)` maps steps to Hz, dB, seconds and so on, in one place.
- **Formatting** follows the UX rules: units in capitals in the small font, and at most 7 characters for a focus value (see UX.md).
- **Knob parameters** have a **BASE** (the stored value, set from the encoder on the KNOBS page) and a live **knob x CV** term:

  `value = clamp(BASE + knob_reading x range)`

  The knob reading is 0..1 unpatched, or knob x CV/5 V (bipolar) when patched. This is the KALI SMASH CV BASE approach, made general.
- **Smoothing.** Continuous parameters glide with a one-pole at block rate, ~10 ms. Gain parameters also glide per sample.
- **Discrete changes.** Parameters marked NEEDS_XFADE (compressor character, saturation type, glitch type mid-glitch) crossfade old and new over 10 ms.

## The engine

`pollen::Engine` (`dsp/engine.h`) owns all DSP state. `Set(const EngineParams&)` takes new settings (each block smooths its own), and `Process(in, out, n, EngineMeters&)` runs the chain. It processes a block at a time (48 samples), with stereo state in arrays and coefficients updated once per block.

```
in ─> trim ─> GlitchEngine ─> Eq ─> Multiband ──────────────────────> Saturator ─> Limiter ─> out
                                     ├ Crossover (2x LR4 + allpass)    (4x OS)       (lookahead)
                                     ├ Comp[3] : CompCharacter
                                     └ sum
dry (bypass) ─> latency-matched delay ─────────────────────────────────────────────────────┘ (crossfade)
```

| Block | Structure |
|---|---|
| **GlitchEngine** | `Recorder` writes stereo floats into a 30 s SDRAM ring. `RepeatScheduler` decides on each grid step, from the clock grid, CHANCE, quantise and triggers, whether a glitch starts and its type and length. Two `Voice`s (read heads: start, length, rate, direction, envelope, per-repeat filter and crush) are crossfaded with an equal-power window (SMOOTH). Hermite interpolation for varispeed. All types are voice settings, not separate engines |
| **Eq** | HPF, low shelf, bell, high shelf, tilt. Bell and shelves matched to their analog shapes up to 20 kHz (after Vicanek); every section runs as a trapezoidal SVF. Parameters smoothed per block, coefficients redesigned only when a parameter moves and ramped across the block |
| **Crossover** | Two LR4 splits (LP/HP pairs of 2nd-order Butterworths, as SVFs), allpass compensation so the three bands sum flat |
| **CompCharacter** | Common interface: detector level in dB per sample in, gain reduction in dB per sample out (`Process(level_db, gr_db, n)`); the multiband wrapper (`Multiband`) owns the detectors' inputs (LINK or M/S, SC HPF, DRIVE) and applies the gain. All three take the same `CompSettings` and settle at the same static curve (`comp::CurveGr`); the character is in the behaviour. `CompVca` (true-RMS detector, then feed-forward, log domain), `CompFet` (peak-sensing log-domain detector, programme-dependent release; the wrapper adds the gain-element distortion, `fet::FetColour`), `CompOpto` (vactrol state model: the curve's reduction as a conductance target, a fast and a slow conductance store charging with ATTACK and emptying with RELEASE and 8-80 x RELEASE, history-dependent release, gain = 20 log10(1 + c); the wrapper adds the tube stage, `opto::TubeColour`). Each band holds all three per detector path; the selected one runs, and a switch starts the new one from the old one's state and crossfades them in dB over 10 ms |
| **Saturator** | `Oversampler4xT` (KALI SMASH's halfband pair, linear phase) around TAPE / TRANSFORMER / TUBE curves built on v/sqrt(1+v^2) with first-order ADAA, a whole-sample delay at 192 kHz and a 7-tap droop correction, so the wet path is an exact 40-sample delay for small signals. MIX against the latency-matched dry, then OUTPUT |
| **Limiter** | Delay line = lookahead + 8 (the detector's centre). Required gain held over the lookahead (sliding minimum, monotonic deque), released (fixed, or AUTO: fast release bounded by a slow envelope), then two cascaded moving averages in exact fixed point, so it reaches each target exactly at the delayed sample. Optional true peak: 4x polyphase interpolation (16 taps per phase) on the detector path only. Then a safety clip at the ceiling each sample was detected against |
| **Bypass** | Equal-gain crossfade (10 ms raised cosine) to the input delayed by `Engine::Latency()`, so bypass nulls exactly against the processed path's timing. Equal gain, not equal power, because both sides are latency-matched and mostly the same signal. Each block also has its own bypass, crossfaded against its own latency-matched input. The dry delays fade through a LOOKAHEAD change as the limiter does |

`Engine::Latency()` reports the total (oversampler + lookahead) so the bypass path, the clock-out delay setting and the tests all use the same number.

### Clock tracker (`core/clock.h`)

| Function | How |
|---|---|
| **Input** | Edge timestamps. Block-accurate (1 ms) by default; sample-accurate if the EXTI timestamping is adopted in M5 |
| **Tempo** | Interval between edges x PPQN → beat period. A median of the last 5 intervals rejects stray pulses (such as a SYNC press merged into the clock); a one-pole then smooths it |
| **Phase** | A simple PLL nudges the beat phase towards each edge, so the grid stays aligned without jumping |
| **States** | NO CLOCK → LOCKING (2 edges) → LOCKED → HOLD (no edge for 2 s: keep the tempo, freewheel). Shown on the UI |
| **Output** | `samplesPerStep(grid)`, `stepPhase`, `isStepBoundary(sampleIndex)` for the scheduler; a re-timed clock for Clock L |

### Spectrum (`dsp/analysis/spectrum.h`, main loop)

| Step | How |
|---|---|
| **Input** | From ScopeRing: full-rate frames of 1024, Hann window, 50% overlap |
| **Low band** | Decimated by 8 (halfband cascade): 1024-point frames at 6 kHz |
| **FFT** | `arm_rfft_fast_f32` (CMSIS-DSP, compiled into Pollen from libDaisy's copy). The host build uses a plain C++ FFT behind the same interface |
| **Columns** | Precomputed tables map bins to the 128 log-spaced columns (low-band FFT below ~400 Hz, full-band above). Power is summed per column, smoothed over 1/6 octave, converted to dB, tilted, then given ballistics (fast rise, FALL dB/s) |
| **References** | 4 slots of 128 int8 values in 0.5 dB steps. Capture averages AVG TIME's worth of frames. NORMALISE aligns the 100 Hz-5 kHz mean before comparing. The band difference uses the compressor's live crossover frequencies |

## Memory

| Region | Size | Holds |
|---|---|---|
| DTCM | 128 KB | Stack, engine hot state (filter states, detectors, voices) via a section attribute |
| AXI SRAM | 480 KB usable under BOOT_SRAM | Code and most data (the app is copied here by the Daisy bootloader) |
| D2 SRAM | 288 KB | Audio DMA buffers (libDaisy), ScopeRing, FFT work areas (~20 KB) |
| SDRAM | 64 MB | Glitch recorder 11.5 MB (30 s stereo float); limiter and oversampler lines if DTCM gets tight. **Not zeroed at boot**: the engine clears what it uses |
| QSPI flash | 8 MB | Daisy bootloader's area, the app image (from `0x90040000`), Pollen's storage in the last 64 KB (below) |

### Storage (`core/settings.h`, `app/storage_qspi.cpp`)

The last 64 KB of QSPI is sixteen 4 KB sectors:

| Sectors | Use |
|---|---|
| 0-5 | **Current settings**, a ring of 6. Each save goes to the next sector with sequence number + 1. At boot the newest valid one wins, so a power cut mid-write loses at most the last change |
| 6-13 | **User presets**: 16 slots, 2 per sector |
| 14 | **Reference traces**: 4 x 128 bytes + names |
| 15 | Spare |

- **Format:** a header (`'POLN'`, format version, payload size, sequence, CRC-32), then **tagged** values: `(ParamId, int32)` pairs.
  - Unknown IDs are skipped, and missing ones take their defaults.
  - So adding or removing parameters never breaks old saves. That's an improvement on storing a raw struct, which forces a reset whenever its layout changes.
- **What goes where:** the current-settings record holds every parameter flagged SAVED, plus the UI state that comes back at power-up: the loaded preset (F1-F8, U1-U16 or none), its edited flag, the page and the HOME view. A user preset holds only the parameters flagged PRESET (the sound: glitch, EQ, COMP, SAT, LIMIT, block on/off, knob BASEs) and the preset it started from, for its label. SYSTEM, CLOCK, CV routing and SCOPE settings are SAVED but not PRESET.
- **Factory presets** (F1-F8, `core/presets.h`) are `constexpr` tables in physical units (dB, Hz, ms), converted to raw steps as they load. Like a user preset, a load starts every PRESET parameter from its default, then applies the preset's values.
- **Loading** a preset posts one Command; the callback applies it at a block start. Continuous values glide (their own smoothing), NEEDS_XFADE ones crossfade. The edited flag is set by any change to a PRESET parameter after a load or save.
- **Power-up:** read the ring, take the newest record whose CRC checks, else the one before, else defaults (and post the `SETTINGS RESET` notice). SYSTEM → BOOT may load a preset over it, or INIT. The engine gets its settings (`Set`, then `Snap`) before the first block, the output is held silent until then and faded in over about 100 ms. Holding the left encoder at power-up skips the ring (defaults, nothing erased).
- **Writing while audio runs:** under BOOT_SRAM all code runs from SRAM, so erasing and writing QSPI doesn't stall the processor. libDaisy leaves memory-mapped mode while it writes, so nothing may read QSPI-mapped memory during a write. Under BOOT_SRAM nothing does; this is enforced by a check in the storage layer.
- **Wear:** autosave waits 3 s after the last edit, so a session of tweaking is a handful of saves, not hundreds. The flash is rated for about 100,000 erases per sector, so the 6-sector ring gives about 600,000 saves. At a heavy 100 saves a day, that is over 15 years.

## Display path

- `ui::Canvas` is a 512-byte framebuffer in SSD1306 page order. Pages draw into it with libDaisy's font data, using the [UX.md](UX.md) rules: clipped text regions, padded inverse text, no inverted small font.
- The firmware copies the canvas to the OLED with the **burst transport**, one I2C transaction per 128-byte page, and only when the frame changed. The host copies the same canvas to a PNG.
- The `tools/ux_mock.py` mock-ups are retired once `host/screens.cpp` draws the real pages.
- **Contrast and saver:** the SSD1306 contrast command (`0x81`) sets brightness. The screen saver dims the screen, and HOME shifts by 1 px every few minutes against OLED burn-in (see UX.md).

## Build and CI

| Target | Command | Notes |
|---|---|---|
| Firmware | `make` | `BOOT_SRAM` only: Pollen won't fit in 128 KB |
| Host tests | `make host-test` | Native C++17, `-fsanitize=address,undefined`, runs `host/tests` |
| DSP on the target | `make arm-check` | Every DSP block compiled by arm-none-eabi-g++ for the Cortex-M7 with the firmware's warnings |
| Render | `make host` then `host/render in.wav out.wav key=value...` | Listening tests |
| Screens | `make screens` | Every page → `build/screens/*.png` |
| Flash | `make program-boot` once, then `make program-dfu` | Daisy bootloader |

**GitHub Actions** (extends the kali-blank workflow):

1. **host**: build and run the tests with sanitizers, render the screens, upload the PNGs as an artifact (screens can be reviewed on every pull request).
2. **firmware**: Arm GNU 14.2.Rel1, `BOOT_SRAM` build. **Fails if the image passes 450 KB** (headroom under 480 KB), and writes the memory use to the run summary.
3. **release** on `v*` tags: `.bin`, checksums, `LICENSE.md` with the Required Notices, libDaisy's licence, release notes.

## Code conventions

- C++17, `-fno-exceptions -fno-rtti`, no heap after init (`new`/`malloc` banned after `main` starts audio, checked by a link-time wrap in debug builds).
- Float in DSP processing: `-Wdouble-promotion`, `f`-suffixed literals, fast log/exp/tanh from `dsp/util/fastmath.h`. Filter design (coefficients, only when a parameter moves) is in double: the H750 has a double-precision FPU, and low corners need it.
- Filters run as trapezoidal SVFs (`dsp/util/svf.h`), not direct form: direct form cannot hold low corners in float, and SVFs behave better when coefficients move.
- Denormals: flush-to-zero is on (FPSCR FZ), plus DC-offset guards in feedback loops.
- `constexpr` tables wherever possible (parameter table, column maps, window).
- Every file that derives from KALI SMASH keeps its `Required Notice:` header and says what it came from.
- clang-format file in the repo, checked in CI.

## Reuse map

| From | What | Licence / notice |
|---|---|---|
| kali-blank | `kali.h` board layer, Makefiles, CI | Your choice for kali-blank |
| KALI SMASH | `oversampler.h`, `halfband_coefs.h`, `tools/halfband.py`, `util.h` fast math, the harness structure, the CV out source and polarity handling (`outs.h`), the QSPI settings approach, `boot_emu.py` | PolyForm NC 1.0.0: keep the Required Notice, credit Bribery's KALI SMASH |
| libDaisy | Platform, drivers | MIT |
| CMSIS-DSP | Real FFT | Apache 2.0 |
| Mutable Instruments (Clouds/Beads) | Grain windowing ideas for FREEZE, if code is used | MIT |
| Airwindows | Saturation / console ideas, if code is used | MIT |

## Observability

| Tool | Shows |
|---|---|
| **SYSTEM page** | CPU now and peak, firmware version, settings format version |
| **DEBUG page** (off by default; SYSTEM → DEBUG PAGE ON adds it to the page ring) | Cycles per engine stage (DWT), frame time, clock state and jitter, overload level, storage sequence numbers |
| **USB serial log** (debug builds only) | libDaisy's logger, for development |
| **Host renders** | Every bug report about sound starts as a WAV render with the same parameters |
