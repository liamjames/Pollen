# Glitch

Pollen always records the last 43 seconds of its input. A glitch cuts a slice from it, starting on the grid, and plays it back as repeats: looped, shortened, reversed, slowed, retuned. When the glitch ends, the live sound crossfades back in.

The glitch comes before the mastering chain, so however wild the repeats get, the compressor and limiter keep the level in check. It has no page: you play it on **FREEZE** and shape it with **K1**, **K2** and their SHIFT settings.

## Playing it

Hold **FREEZE** (the button or its gate jack, which are the same input). The glitch starts at the next `GLT QUANT` point and plays for as long as you hold, then stops the moment you let go, through a short crossfade. A quick tap plays one grid length. Nothing needs setting first.

`GLT QUANT` on CLOCK is where a press waits: the next grid line (`GRID`, the default), beat (`BEAT`) or bar (`BAR`), so glitches land in time however loosely you press. `OFF` starts at once. While a press waits, HOME's box shows the type, `WAIT`, and a bar filling up to the start.

![HOME, waiting](img/home-waiting.png)
*A ROLL waiting for the next grid line.*

While a glitch plays, HOME's box fills with the type and the repeat count, a small square appears beside the beat pips on every page, and **GLITCH GATE** (Clock R) goes high.

## The controls

| Control | Does |
|---|---|
| **K1 TYPE** | Which glitch: the ten types, then `RANDOM` (a type picked for each press). It wraps round, so a CV on **K1** steps through them |
| **SHIFT + K1** | `GRID`: the slice length, from 1/64 to 1 bar, with triplets (T) and dotted values (D). 1/16 is the default: a classic stutter |
| **K2 VARIATION** | The type's one amount (below). Its touch view names what it does for the type playing (`ROLL SPEED`, `STOP TIME`) |
| **SHIFT + K2** | `DECAY`, then PITCH: the first half makes each repeat quieter than the last, up to 100%; the second half holds DECAY full and drops the repeats' pitch, down to -12 semitones. The touch view says which half you're in |
| **SHIFT + K8** | `GLT FILTER`: centred, off; left, a low-pass that closes with each repeat; right, a high-pass that opens |

The grid follows the clock ([Clock](06-clock.md)), or the internal tempo with nothing patched. The BASEs of GRID (CLOCK, with DETAIL on), DECAY and GLT FILTER (KNOBS) are what these start from and what a preset stores.

![K1, TYPE](img/touch-type.png)
*Turning K1: the type, and where it sits among the ten.*

## The ten types

Each type is a recipe and one amount. **K2 VARIATION**, from fully left to fully right:

| Type | While held | **K2 VARIATION**, left to right |
|---|---|---|
| `REPEAT` | The slice from the press, looped | The repeat's length in five steps: 2 grid lengths, 1, 1/2, 1/4, 1/8 |
| `ROLL` | Starts at the grid and halves, the longer you hold the faster: the build-up roll | How soon it halves: every 2 bars, up to every 1/4 bar |
| `REVERSE` | Backwards from the press | The whole hold as one tape reverse, then shorter reversed slices; past 3/4, every other repeat forwards |
| `STOP` | The tape slows to a stop, then stays stopped | The stop's length, a 1/16 note to 2 bars |
| `START` | Drops out, then runs up to speed and plays on | The run-up's length, a 1/16 note to 2 bars |
| `PITCH` | Each repeat retuned a step further, folded back within an octave | -12 to +12 semitones a repeat, none in the middle |
| `SKIP` | A skipping CD: a grid length on each repeat, jumping back | Back 1 every 4th step, up to back 3 every 2nd |
| `GRAIN` | Grains of the audio just before the press, under the live music | Grain size, 10 to 200 ms |
| `CHOP` | Repeats through an 8-step gate pattern, silence between | 7 steps open of 8, down to 1 |
| `CRUSH` | Repeats with bits and sample rate reduced | 12 bits at 24 kHz, down to 2 bits at 1.5 kHz |

![K2, VARIATION](img/touch-variation.png)
*Turning K2: what VARIATION does for the type selected.*

## Outputs

| Jack | Sends |
|---|---|
| **GLITCH GATE** (Clock R) | High while a glitch plays |
| **ENV** (CV 5) | The repeat envelope, 0 to +5 V: patch it to a filter or VCA elsewhere to follow the repeats |
| **RANDOM** (CV 6) | A new random voltage, −5 to +5 V, at each glitch, held until the next |

The CV page can send these from other outs too, or put something else on these jacks ([CV and MIDI](09-cv-midi.md#outputs)).

> [!TIP]
> For a build-up: **K1** to `ROLL`, **SHIFT + K1** to `1/8`, CLOCK → `GLT QUANT` to `BAR`. Hold **FREEZE** from the bar before the build and let go on the drop.

> [!NOTE]
> Holding **FREEZE** longer than the recording (43 seconds) ends the glitch.
