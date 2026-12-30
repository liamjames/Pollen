# Specifications

## Module

| | |
|---|---|
| Module | dsp.coffee Kali, 24 HP |
| Processor | Electrosmith Daisy Patch SM: STM32H750, Cortex-M7 at 480 MHz |
| Firmware | Pollen, loaded by the Daisy bootloader from QSPI flash |
| Screen | 128 x 32 OLED |

## Audio

| | |
|---|---|
| Inputs and outputs | Stereo in (**IN R** normalled to **IN L**), stereo out |
| Converter | 24-bit stereo, 48 kHz |
| Processing | 32-bit floating point; filters designed in double precision |
| Delay, in to out | About 5 ms at the default lookahead; 4 to 8 ms over `LOOKAHEAD`'s range |
| Saturation | 4x oversampled, linear phase |
| Limiter | Lookahead 1-5 ms, true-peak detection up to 4x |
| Glitch recording | 43 seconds, stereo |
| Levels at the jacks | Not yet measured: 0 dBFS in volts will be added once checked with a calibrated meter |

`BYPASS` delays the input by the same amount as the chain, so switching it doesn't jump in time.

## Control

| | |
|---|---|
| Big knobs | 8, each with a CV input: 0 to +5 V through the knob |
| Small knobs | 2, no CV |
| Encoders | 2, with push |
| Gate inputs | 2, each shared with a button |
| CV outputs | 6, nominally -5 to +5 V (not yet calibrated with a meter); range and polarity per out on the CV page |
| Gate outputs | 2, 0 / +5 V, with LEDs |
| Clock input | 1, 2, 4, 8 or 24 PPQN, 40 to 300 BPM |
| MIDI in | TRS jack: CCs, learn, program change, clock with start, stop and song position. No MIDI out |
| Control rate | 1 kHz (knobs, CV, outputs); clock edges time-stamped as they arrive |

## Storage

| | |
|---|---|
| Presets | 8 factory, 16 user |
| Targets | 17 built in, one from each reference track; a user preset can carry its own |
| Saved state | Stored 3 seconds after the last change; survives a power cut mid-save |

## Processor load

Measured on the module at v0.1 (the mastering chain): 65% of the audio time at the worst moment measured. By stage, at their peaks: input 1.1%, EQ 4.7%, compressor 28.4%, saturation 17.0%, limiter 8.8%. The glitch engine (since v0.4) adds to that while a glitch plays: about 71% at the worst moment is expected from the emulator, not yet measured on the module. SYSTEM shows the load live, and DEBUG by stage.
