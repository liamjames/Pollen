# Kali hardware and I/O spec

The dsp.coffee **Kali** is a Eurorack module built around an Electrosmith **Daisy Patch SM**. This page lists every input and output, how it is wired, the range you get in code, and how sure we are of each fact. The code names are from `include/kali/kali.h`.

**Status key**

| Mark | Meaning |
|---|---|
| **HW** | Confirmed on a real Kali with test firmware |
| **INIT** | Seen in the stock firmware's start-up code only, not tested on hardware |
| **SPEC** | From the Patch SM / libDaisy documentation, not measured on Kali |
| **?** | Unknown, needs checking |

The pin map was recovered by the KALI SMASH project ([thisisbribery/kaliv1](https://github.com/thisisbribery/kaliv1), `docs/PINMAP.md`). Its author booted the stock firmware in an emulator, logged the peripheral setup and confirmed it on a module with hardware test firmware.

## The platform

| | |
|---|---|
| Module | Daisy Patch SM |
| MCU | STM32H750IB, Cortex-M7 at 480 MHz, double-precision FPU |
| Memory | 128 KB internal flash, 1 MB on-chip RAM in several banks (480 KB of AXI SRAM holds the code under the Daisy bootloader), 64 MB SDRAM, 8 MB QSPI flash |
| Codec | PCM3060, 24-bit stereo, run at 48 kHz |
| Library | libDaisy v9.0.0 (`lib/libDaisy` submodule), `daisy::patch_sm::DaisyPatchSM` |
| Control rate | Controls are read in the audio callback: 48 kHz / 48-sample blocks = 1 kHz |

## Summary of the I/O

| Group | Count | Code |
|---|---|---|
| Audio in / out | 2 + 2 | `in[0..1]`, `out[0..1]` in the audio callback |
| Big knobs, each with a CV jack | 8 | `GetKnob(KNOB_1..KNOB_8)` 0..1, `GetKnobCv()` -1..+1 when patched |
| Small knobs (no CV) | 2 | `GetMini(MINI_LEFT / MINI_RIGHT)` |
| Buttons, each sharing a gate jack | 2 | `GetButton(BUTTON_SYNC / BUTTON_FREEZE)` |
| Push encoders | 2 | `encoder[ENC_LEFT / ENC_RIGHT]`, `TakeEncoderTurns()`, `TakeEncoderClicks()` |
| Screen, 128x32 OLED | 1 | `display` |
| CV outs (stock label LFO 1-6) | 6 | `SetCvOut(CV_OUT_1..CV_OUT_6, volts)` |
| Clock outs with LEDs | 2 | `SetClockOut(CLOCK_L / CLOCK_R, bool)` |

## Audio

| Jack | Patch SM | Code | Range in code | Status |
|---|---|---|---|---|
| IN L | B4 | `in[0][i]` | -1..+1 | HW |
| IN R | B3 | `in[1][i]` | -1..+1. Normalled to IN L in hardware, so a mono patch reaches both channels | HW |
| OUT L | B2 | `out[0][i]` | -1..+1 | HW |
| OUT R | B1 | `out[1][i]` | -1..+1 | HW |

- 48 kHz, 48-sample blocks by default (`Kali::Init(block_size, sample_rate)` changes both).
- **?** The input clip point in volts on hot Eurorack levels hasn't been measured on Kali.

## Big knobs and their CV jacks

| Knob, left to right | Stock label | Patch SM pin | MCU pin | Code | Status |
|---|---|---|---|---|---|
| 1 | META 1 | C5 (CV_1) | PA3 | `KNOB_1` | HW |
| 2 | META 2 | C4 (CV_2) | PA6 | `KNOB_2` | HW |
| 3 | LFO RATE | C3 (CV_3) | PA2 | `KNOB_3` | HW |
| 4 | L TIME | C2 (CV_4) | PA7 | `KNOB_4` | HW |
| 5 | R TIME | C6 (CV_5) | PB1 | `KNOB_5` | HW |
| 6 | CUTOFF | C7 (CV_6) | PC4 | `KNOB_6` | HW |
| 7 | FEEDBACK | C8 (CV_7) | PC0 | `KNOB_7` | HW |
| 8 | MIX | C9 (CV_8) | PC1 | `KNOB_8` | HW |

**How knob and CV combine (important).** Each knob is a passive attenuator on its CV jack, and the jack is normalled to +5 V.

- With nothing patched, `GetKnob()` reads the knob position, **0..1**. **HW**
- With a cable in, `GetKnobCv()` reads **knob x CV / 5 V** (-1..+1), so the knob sets how much CV gets through. A bipolar CV reads negative; it isn't rectified. `GetKnob()` clamps that to 0..1. **HW**
- The knob and the CV can't add, because that's how the hardware is wired. A common fix is a per-knob BASE offset set from the encoders: `value = BASE + GetKnobCv(k)`.

libDaisy reads these as bipolar CV inputs (`InitBipolarCv`): -5..+5 V maps to -1..+1, with its usual one-pole smoothing. That is `GetKnobCv()`.

**Calibration (measured, rack power).** Fully left reads -0.04 V (raw ~33000); fully right reads +4.93 to +4.98 V (raw 110 to 485, varying from knob to knob). `GetKnob()` maps `kKnobZeroVolts` (0.06 V) to 0 and `kKnobFullVolts` (4.88 V) to 1, so every knob reaches both ends, with about 2% of travel to spare at each. Hello World's RANGE page shows the raw ends for checking another unit.

**Knobs and CV ins need rack power.** The CV input stages run from the rack's ±12 V. On USB power alone every knob reads raw 0 to 23 (+5 V) whatever its position; Hello World's KNOBS page flags this.

## Small knobs

| Knob | Stock label | Patch SM pin | MCU pin | Code | Range | Status |
|---|---|---|---|---|---|---|
| Left mini | LFO ADJ | A2 (ADC_9) | PA1 | `MINI_LEFT` | 0..1 | HW |
| Right mini | DELAY ADJ | A3 (ADC_10) | PA0 | `MINI_RIGHT` | 0..1 | HW |

These have no CV jacks. On a plain Patch SM, A2 and A3 are the UART1 pins; on Kali they are knobs.

## Buttons and gate inputs

| Control | Patch SM pin | MCU pin | Code | Status |
|---|---|---|---|---|
| SYNC button + its gate jack | B10 (GATE IN 1) | PG13 | `BUTTON_SYNC`, `som.gate_in_1` | HW |
| FREEZE button + its gate jack | B9 (GATE IN 2) | PG14 | `BUTTON_FREEZE`, `som.gate_in_2` | HW |

- Each button and its jack share **one** input. You can't tell a press from a gate, so the firmware treats them as one control. **HW**
- `GetButton()` is true while the button is held or the gate is high. `TakeButtonPresses()` counts rising edges for the main loop. The Patch SM input stage inverts, and libDaisy's `GateIn` undoes it.
- **SPEC** Gate threshold and input range are the Patch SM's.
- **Edge timestamps (Pollen M5, D1):** `kali::GateStamps` puts an EXTI interrupt on PG13 and PG14 (falling: the input inverts) at priority 0 and lowers the SAI DMA streams (DMA1 streams 0 and 1, the audio callback) to 1, so each rise is stamped with the DWT cycle counter as it happens, never held up by the callback. libDaisy leaves `EXTI15_10_IRQHandler` to the default handler; Pollen defines it (`app/clock.cpp`). **SPEC** until checked on the module.

## Encoders

| Encoder | A | B | Click | Code | Status |
|---|---|---|---|---|---|
| Left | D6 (PC12) | D7 (PD2) | D5 (PC8) | `ENC_LEFT` | HW |
| Right | D2 (PC11) | D3 (PC10) | D4 (PC9) | `ENC_RIGHT` | HW |

- GPIO inputs with pull-ups. Clockwise counts up on both. **HW**
- They are debounced in `ProcessAllControls()` at the control rate. `Increment()` and the edges are only valid in the same callback, so for main-loop code use `TakeEncoderTurns()` and `TakeEncoderClicks()`. Those collect events from every callback and miss nothing while the screen redraws.
- These pins are the Patch SM's SDMMC pins, so the **SD card interface can't be used** on Kali.

## Screen

| | |
|---|---|
| Part | SSD1306 OLED, 128 x 32, monochrome |
| Bus | I2C1: SCL B7 (PB8), SDA B8 (PB9), address 0x3C, 1 MHz (libDaisy default) |
| Code | `display`, a `daisy::OledDisplay<kali::OledDriver>` |
| Status | HW |

- **Quirk:** libDaisy's own `SSD130x` driver starts each page at column 32, which is meant for 64x32 panels. Kali's panel starts at column 0, and `kali::OledDriver` handles this.
- `Update()` is a blocking I2C write of 512 bytes. libDaisy's transport sends each byte as its own I2C transaction, so a full frame takes over 10 ms. Call it from the main loop, never from the audio callback. The driver skips the write when the frame hasn't changed.
- `Font_6x8` gives 4 lines of 21 characters.

## CV outs

| Out (panel order) | Stock label | Driven by | Pins | Code | Status |
|---|---|---|---|---|---|
| 1 | LFO 1 | DAC7554 channel 0 | SPI2 (below) | `CV_OUT_1` | HW |
| 2 | LFO 2 | DAC7554 channel 1 | | `CV_OUT_2` | HW |
| 3 | LFO 3 | DAC7554 channel 2 | | `CV_OUT_3` | HW |
| 4 | LFO 4 | DAC7554 channel 3 | | `CV_OUT_4` | HW |
| 5 | LFO 5 | Patch SM DAC, CV_OUT_1 | C10 (PA4) | `CV_OUT_5` | HW |
| 6 | LFO 6 | Patch SM DAC, CV_OUT_2 | C1 (PA5) | `CV_OUT_6` | HW |

**TI DAC7554** (outs 1-4): 4-channel, 12-bit, on SPI2, transmit only. SCK D10 (PD3), MOSI D9 (PC3), CS D1 (PB4, hardware NSS). Mode: 8-bit frames, CPOL high, first edge, prescaler 8. Each update is one 16-bit word sent as two bytes: `(0b10 << 14) | (channel << 12) | code`, which writes the channel and updates its output at once. D9 is also the Patch SM's ADC_11 pin; `Kali::Init()` sets it up for SPI after `som.Init()`, so that order matters. **HW**

**Patch SM DAC** (outs 5-6): the module's own 12-bit DAC, 0..5 V, refreshed by libDaisy's DAC callback at 48 kHz. **HW**

**Output stage and scaling.** Kali's output stages **invert**: a higher DAC code gives a lower voltage at the jack. `SetCvOut(o, volts)` takes the voltage you want at the jack, **-5..+5 V**, and does the flip:

| Outs | Code sent |
|---|---|
| 1-4 | `code = 2048 - volts x 409.4` |
| 5-6 | `dac_volts = 2.5 - 0.5 x volts` |

These scale factors are the ones KALI SMASH ships with. They haven't been measured independently here: its design notes describe the DAC7554 outs as "about +-7 V" full range, which doesn't fully agree with them. **Check with a meter** and adjust `kDac7554CodesPerVolt` in `kali.h` if needed.

**Timing.** Outs 1-4 use a blocking SPI write, a few microseconds each. `SetCvOut` only sends when the 12-bit code changes, so call it from the audio callback at the control rate (1 kHz) and nothing is wasted. Updating all four at audio rate (48 kHz) is possible on paper (3 Mbit/s) but **?** untested.

Each CV out has an LED that shows its voltage.

## Clock outs

| Jack | Patch SM pin | MCU pin | Code | Status |
|---|---|---|---|---|
| Clock L (stock: L time) | B5 (GATE OUT 1) | PC14 | `CLOCK_L`, `som.gate_out_1` | HW |
| Clock R (stock: R time) | B6 (GATE OUT 2) | PC13 | `CLOCK_R`, `som.gate_out_2` | HW |

- Digital 0 / +5 V gates. `SetClockOut(c, true)` sets the jack high.
- Pollen (M6): Clock L carries the tempo clock (CLOCK page), Clock R is high while a glitch plays. CV 5 is the glitch's repeat envelope and CV 6 its random value, 0 to +5 V each (until M7's CV page reroutes them). FREEZE's rises are stamped like SYNC's (EXTI line 14).
- **The LED is wired to the jack's own signal.** It lights when the gate is high, and there's no separate LED pin.
- To dim the LED (for a level meter, say) you have to switch the jack itself quickly, and then the jack carries the pulse train too. KALI SMASH does this from a 32 kHz timer interrupt (TIM5) with first-order sigma-delta modulation rather than plain 1 kHz PWM, which keeps the switching noise high and spread out instead of a steady whine.

## Other parts of the Patch SM

| Part | On Kali | Notes |
|---|---|---|
| SDRAM, 64 MB | Free | Put big buffers there with `DSY_SDRAM_BSS`. They aren't zeroed at boot |
| QSPI flash, 8 MB | Partly used by the bootloader | For saving settings, KALI SMASH uses the last 64 KB (offset `0x7F0000`). Pollen uses the 64 KB below it (`0x7E0000`): on the H750, a memory-mapped read of the chip's final bytes leaves the QUADSPI stuck and the next read never returns (errata ES0392, "Memory-mapped read of last memory byte fails"), which hung Pollen's power-up when its storage was the last 64 KB. Both regions are outside the areas the Daisy bootloader writes. With `APP_TYPE=BOOT_SRAM` the app image itself is stored from `0x90040000` |
| USB (micro-B on the Patch SM) | Firmware upload | libDaisy's USB CDC serial also works for debug logging |
| MIDI, TRS in/out | **?** | The stock firmware sets up MIDI through libDaisy's `MidiUartHandler` on USART1 (its MIDI.md: "libDaisy MIDI queue"). libDaisy's default USART1 pins (PB6 / PB7) aren't brought out on the Patch SM, and A2/A3 (labelled UART1, really UART4 on PA0 / PA1) are the small knobs here. The only USART1 pins the Patch SM brings out are **A8 / A9** (PB14 = USART1_TX, PB15 = USART1_RX, also the USB HS data pins), so that is the likely route. Pollen receives on **A9** at 31250 baud (`kali::MidiUart`). Unconfirmed until it reads bytes from the jack: `make probe` builds a check that watches A8, A9 and D8 and tries both UART pins, each normal and inverted |
| ADC_12 (D8, PC2) | Unused | Left as an analog input. Also SPI2 MISO, not connected |
| User LED (PC7) | On the Patch SM board | Probably not visible from the front panel (`som.SetLed()`) |
| BOOT and RESET buttons | On the Patch SM board | Reachable on the back of the module, used for DFU uploads |

## Open questions

1. The audio input clip level in volts.
2. The CV out calibration (see above; `make probe` holds the outs at -5, 0 and +5 V to measure).
3. The MIDI pins (`make probe`).
4. The DAC7554 at audio rate.
5. Physical knob layout against the panel labels for any new firmware: an overlay is probably needed.
