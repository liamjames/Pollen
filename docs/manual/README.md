# Pollen user manual

Pollen is firmware for the dsp.coffee **Kali** Eurorack module. It turns the Kali into a glitch and beat-repeat engine followed by a mastering chain (saturation, EQ, a three-band compressor and a limiter), that listens to your mix and shows each knob where it would have to go to match a target.

![The power-up screen](img/boot.png)

## Chapters

1. [Meet Pollen](01-meet-pollen.md): what it does, the signal path, what's on the panel
2. [Install](02-install.md): stickers, flashing, first power-up
3. [First patch](03-first-patch.md): sound through in five steps
4. [Playing it](04-playing.md): encoders, pages, knobs, SHIFT, targets, three turns
5. [The pages](05-pages.md): every page and every setting, in ring order, MATCH among them
6. [Clock](06-clock.md): patching a clock, taps, HOLD, Clock L
7. [Glitch](07-glitch.md): holding FREEZE, the ten types, VARIATION, GLT QUANT
8. [Presets and the saved state](08-presets.md): the sound and its target, TAKE, power-up, safe boot
9. [CV and MIDI](09-cv-midi.md): the outputs and the CV page; MIDI CCs, learn, program change
10. [In a set](10-in-a-set.md): short recipes
11. [Updating and troubleshooting](11-updating-troubleshooting.md)
12. [Specifications](12-specifications.md)
13. [Appendix](13-appendix.md): every parameter, the sticker sheet, the MIDI map

The **quick reference** is a two-sided A4 card with every control, jack, page and setting. `make manual` builds it as `build/manual/Pollen-quick-reference.html` (and `make manual-pdf` as a PDF); from v0.4 the PDFs of both are attached to each release.

This manual describes v0.4, or the firmware as built on its branch if you're reading it there. Features that are planned but not yet built are marked with the version they arrive in, such as *(from v0.5)*.

## How to read it

The manual writes the three kinds of thing you deal with in three ways:

| Written as | Means | Example |
|---|---|---|
| `THRESH` | A word on the screen: a page tag, an item, a value | `CMP`, `RATIO`, `4:1` |
| **K7 SAT** | A label on the panel (the sticker; the stock label is in [Install](02-install.md#stickers)) | **K3 LOW**, **OUT L**, **FREEZE** |
| **PAGE turn**, **VALUE hold** | An encoder gesture. **PAGE** is the left encoder (where you are; held, SHIFT), **VALUE** the right one (what you change) | **VALUE hold** resets an item |

Anything you can't undo asks for three turns of **VALUE**: `-` `>` `>>` `GO`.

> [!TIP]
> Tips marked like this are for playing live.

> [!WARNING]
> Boxes like this warn about something that can't be undone.

## Writing this manual

For anyone editing these files:

- One file per chapter, in plain GitHub Markdown, so it reads here as it is. `make manual` renders the same files in the printed style (`tools/manual/`).
- Screens come from `make screens` (the real `ui/` code), never from mock-ups, except for pages not built yet (taken from `docs/ux/plan`). Put a screen on its own line as `![alt](img/name.png)`, with its caption on the next line in *italics*. `make manual-update` copies the screens into `img/` and regenerates the appendix.
- Panel labels in **BOLD CAPITALS** only; use bold lower case for emphasis. Gestures as **PAGE turn** / **click** / **hold**, **VALUE** likewise.
- The tables in [The pages](05-pages.md) list each item's range and default as the screen shows them. `make manual-check` (in CI) fails if one disagrees with `core/params.h`, if a parameter is missing, or if a screen or the appendix is stale.
- Second person, present tense, short sentences. British spelling, as in the code. Describe each setting once, in its page entry, and link to it from elsewhere.
