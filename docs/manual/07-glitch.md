# Glitch

Pollen always records the last 43 seconds of its input. A glitch cuts a slice from it, starting on the grid, and plays it back as repeats: looped, shortened, reversed, slowed, retuned. When the glitch ends, the live sound crossfades back in.

The glitch comes before the mastering chain, so however wild the repeats get, the compressor and limiter keep the level in check.

## Triggering

**FREEZE** (the button or its gate jack, which are the same input) triggers a glitch. `TRIGGER` on GLITCH chooses how:

- **MOMENT** (default): the glitch repeats for as long as **FREEZE** is held or the gate is high, and stops the moment you let go (through the `SMOOTH` crossfade). A quick tap still plays one repeat.
- **1 SHOT**: each press plays one glitch of `LENGTH` (1 beat by default), however long you hold.

`QUANTISE` makes a press wait for the next grid line (`GRID`, the default), beat (`BEAT`) or bar (`BAR`), so glitches land in time however loosely you press. `OFF` starts at once. While a press waits, HOME's box shows the type, `WAIT`, and a bar filling up to the start.

![HOME, waiting](img/home-waiting.png)
*A ROLL waiting for the next grid line.*

While a glitch plays, HOME's box fills with the type and the repeat count, a small square appears beside the beat pips on every page, and **GLITCH GATE** (Clock R) goes high.

## The grid

`GRID` sets the repeat length, from 1/64 to 1 bar, with triplets (T) and dotted values (D). It follows the clock ([Clock](06-clock.md)), or the internal tempo with nothing patched. 1/16 is the default: a classic stutter.

## The ten types

`TYPE` chooses the type; **K3** scans on through the types from there (and wraps round), so a CV on **K3** steps through them. **K4 VARIATION** sets each type's own amount, and its touch view names what it does to the current type.

| Type | What it does | **K4 VARIATION** does | On screen |
|---|---|---|---|
| `REPEAT` | One grid length, looped | Faster repeats: the grid divided by 1, 2 or 4 | ![REPEAT](img/glt-repeat.png) |
| `ROLL` | The repeat halves every bar, down to 1/64: the classic build-up roll | Halves every 1, 1/2 or 1/4 bar | ![ROLL](img/glt-roll.png) |
| `REVERSE` | The last grid length backwards | Past halfway, every other repeat plays forwards | ![REVERSE](img/glt-reverse.png) |
| `STOP` | A tape stop over each repeat | The curve, linear to steep | ![STOP](img/glt-stop.png) |
| `START` | A tape start, running up from a stop | The curve, linear to steep | ![START](img/glt-start.png) |
| `PITCH` | Repeats retuned down, further each repeat | 1 to 12 semitones a repeat | ![PITCH](img/glt-pitch.png) |
| `SKIP` | A skipping CD: forward a grid length at a time, every third step jumping back | 1 to 3 grid lengths back | ![SKIP](img/glt-skip.png) |
| `GRAIN` | A grain of the last audio, held and smeared | Grain size, 10 to 100 ms | ![GRAIN](img/glt-grain.png) |
| `CHOP` | Repeats through an 8-step gate pattern | Fewer steps open, 6 down to 2 of 8 | ![CHOP](img/glt-chop.png) |
| `CRUSH` | Repeats with bits and sample rate reduced | Amount (or `CRUSH` on GLITCH, if higher) | ![CRUSH](img/glt-crush.png) |

## Shaping the repeats

These work on every type:

- **K5 DECAY / PITCH.** The first half of the knob makes each repeat quieter than the last, from `DECAY`'s BASE up to 100%. The second half holds DECAY at 100% and drops the pitch, down to -12 semitones. The touch view says which half you're in.
- **`FILTER` and `FILTER AMT`.** A low-pass or high-pass filter that moves further with each repeat.
- **`CRUSH`.** Bit and rate reduction on every repeat.
- **`MIX MODE`.** `INSERT` replaces the music while the glitch plays; `MIX` plays the repeats on top of it; `GATE` leaves silence between the hits.
- **`SMOOTH`.** The crossfade at every splice, 0.5 to 10 ms. Shorter is tighter and clickier; at the very short end the click is part of the sound.

*(from v0.5: the glitch is played by holding FREEZE, with TYPE on K1 and VARIATION on K2; this chapter is being rewritten.)*

## Automatic glitches: CHANCE and RANDOM

**K2 CHANCE** makes Pollen glitch by itself. Once per `LENGTH` (once a beat by default), on the grid, it rolls the dice: at 50%, about half the beats glitch, each for one LENGTH. The touch view says what it rolls against (`EACH 1 BEAT`).

*(from v0.5: the glitch is played by holding FREEZE, with TYPE on K1 and VARIATION on K2; this chapter is being rewritten.)*

`RANDOM` on GLITCH is the chance each glitch picks a random type instead of `TYPE`. With CHANCE and RANDOM both up, Pollen plays a stream of varied glitches on its own; **FREEZE** still works on top.

## Outputs

| Jack | Sends |
|---|---|
| **GLITCH GATE** (Clock R) | High while a glitch plays |
| **ENV** (CV 5) | The repeat envelope, 0 to +5 V: patch it to a filter or VCA elsewhere to follow the repeats |
| **RANDOM** (CV 6) | A new random voltage, 0 to +5 V, at each glitch, held until the next |

From v0.5 the CV page can send these to other outs ([CV and MIDI](09-cv-midi.md)).

> [!TIP]
> For a build-up: `TYPE` ROLL, `GRID` 1/8, `TRIGGER` 1 SHOT, `LENGTH` 2 BAR, `QUANTISE` BAR. One press on the bar before the drop rolls you into it.

> [!NOTE]
> Holding **FREEZE** longer than the recording (43 seconds) ends the glitch.
