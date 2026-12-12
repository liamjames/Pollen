# Install

## Stickers

Pollen uses the Kali's controls for different jobs from the stock firmware, so the panel's printed labels no longer match. Put stickers over them. Each knob's CV jack follows its knob, so one label covers both.

| Control | Stock label | Pollen label |
|---|---|---|
| Big knob 1 | META 1 | **TYPE** |
| Big knob 2 | META 2 | **VARIATION** |
| Big knob 3 | LFO RATE | **LOW** |
| Big knob 4 | L TIME | **MID** |
| Big knob 5 | R TIME | **HIGH** |
| Big knob 6 | CUTOFF | **COMP** |
| Big knob 7 | FEEDBACK | **SAT** |
| Big knob 8 | MIX | **WIDTH** |
| Left small knob | LFO ADJ | **IN** |
| Right small knob | DELAY ADJ | **LIMIT** |
| Left encoder | | **PAGE / SHIFT** |
| Right encoder | | **VALUE** |
| SYNC button and jack | SYNC | **CLOCK / TAP** |
| FREEZE button and jack | FREEZE | **GLITCH** |
| CV outs 1-4 | LFO 1-4 | **GR LO**, **GR MID**, **GR HI**, **GR LIM** *(from v0.5)* |
| CV out 5 | LFO 5 | **ENV** |
| CV out 6 | LFO 6 | **RANDOM** |
| Clock out L | L TIME | **CLOCK OUT** |
| Clock out R | R TIME | **GLITCH GATE** |

The audio jacks and the MIDI jack keep their stock labels. The full sticker sheet, with the optional small reminders for each knob's SHIFT setting and the encoders, is in the [appendix](13-appendix.md#sticker-sheet).

## Flashing

Pollen runs from the Daisy bootloader, which replaces the Kali's stock firmware. The first time takes two steps; updates take only the second. [FLASHING.md](../FLASHING.md) has every detail and the fixes for problems on Windows.

You need `Pollen.bin` from the [releases page](https://github.com/liamjames/pollen/releases), a micro-USB **data** cable, and either `dfu-util` 0.11 or later or the Daisy Web Programmer in Chrome or Edge.

> [!WARNING]
> Keep Eurorack power **off** while USB is plugged in. Installing the bootloader replaces the stock firmware; you can put it back later ([FLASHING.md](../FLASHING.md), Back to the stock firmware).

1. **Install the Daisy bootloader (once).** Hold **BOOT** on the Patch SM at the back of the module, plug in USB, let go. Write `dsy_bootloader_v6_4-intdfu-2000ms.bin` to internal flash.
2. **Upload Pollen.** Press **RESET**, then **BOOT** within 2 seconds, so the bootloader waits. Upload `Pollen.bin` to address `0x90040000`.
3. Unplug USB and power the rack.

Your settings and presets (with their targets) live in their own corner of the flash memory, so updating Pollen keeps them.

## First power-up

About 2 seconds after power-up (the bootloader's window), the splash plays: a flower grows out of moving grass and its pollen blows into the word POLLEN, with the version beside it.

![The splash](img/boot.png)
*The splash, 3.6 seconds. Any encoder turn or press skips it.*

On first start Pollen loads its defaults; after that, it comes back as you left it, with the sound fading in over a tenth of a second. The version on the splash reads like `V0.3` for a release, or `V0.3+12` for a test build 12 changes past it.

> [!NOTE]
> The knobs and CV inputs need rack power. On USB power alone every knob reads fully clockwise.
