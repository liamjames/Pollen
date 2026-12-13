# Presets and the saved state

## What a preset holds

A preset holds **the sound and its target**.

- **The sound:** the glitch settings, the EQ, every compressor band (character, settings, solo and mute), the crossovers, `STEREO` and `SC HPF`, the saturation, the width, the limiter, whether each block is on, and the BASE of every knob but **IN**.
- **The target:** what a reference mix measured: its spectrum, loudness, crest (peak to loudness), width and each compressor band's average gain reduction. It is what the knobs' targets aim at ([Targets](04-playing.md#targets)). A preset saved before targets existed has none: it loads with `NONE` until you pick one on MATCH. Picking a reference track's target marks the preset changed (`*`); SAVE keeps it with the sound.

It doesn't hold **the rig**: SYSTEM (with **IN**'s offset, `IN TRIM`, and `OUTPUT`), CLOCK, the CV routing, the scope's display settings and `KNOB POP`. Those stay as they are when you load a preset, so loading one never breaks your patch or changes your level.

## Factory and user presets

| Slots | What they are |
|---|---|
| `F1`-`F8` | Factory presets, built in and read-only |
| `U1`-`U16` | Your own. A used slot is named after the preset it started from with a `+` (`U2 GLUE+`), or `USER` if it started from defaults; an empty one shows `-` |

The factory presets are starting points for a whole mix:

| Slot | Name | Idea |
|---|---|---|
| F1 | CLEAN | A light VCA on every band, the limiter only catching |
| F2 | GLUE | VCA at 2:1 with a slow attack: holds a mix together |
| F3 | PUNCH | FET with a slower attack, so transients come through, and a fast release |
| F4 | WARM | OPTO with tape saturation |
| F5 | BRIGHT | A high shelf and FET on the high band |
| F6 | LOUD | More compression and a driven limiter |
| F7 | SPLIT | OPTO on the lows, VCA on the mids, FET on the highs |
| F8 | LIVE | Like GLUE, set up for playing |

> [!NOTE]
> The factory presets are drafts, and don't carry targets yet. Before v1.0 they are tuned by ear on club and small-PA mixes of DnB, jungle, dubstep and IDM, and each gets the target of the reference it was tuned on.

## Loading and saving

On PRESETS:

- **VALUE turn** on `SLOT` browses. Nothing changes yet.
- `TAKE` chooses what LOAD brings: `ALL` (the sound and the target), `SOUND` (only the sound: your target stays) or `TARGET` (only the target: your sound stays). TARGET borrows another preset's target for the sound you have.
- **VALUE click** to `LOAD`, then three turns: `-` `>` `>>` `GO`. The whole preset arrives at once: continuous settings glide over 10 ms and switches crossfade, so it doesn't click. A notice confirms it (`F3 PUNCH LOADED`).
- **VALUE click** to `SAVE`, then three turns, saves the sound and the target into the selected user slot, overwriting it. The small text says where (`ONE MORE TURN: U3`). On a factory slot, SAVE says `USER SLOTS ONLY` and does nothing.

![Saving](img/preset-save.png)
*Saving into U3, two turns of three.*

![TAKE](img/preset-take.png)
*TAKE at TARGET: only PUNCH's target will load.*

HOME's top row shows the loaded preset, with `*` once you've changed anything a preset holds since loading or saving it, a new target included.

> [!TIP]
> Because knobs add to the BASE, a turned knob keeps pushing the new preset just as it pushed the old one. Nothing jumps when you load mid-set.

## The saved state

You never need to save the state by hand. Three seconds after your last change, Pollen stores everything: every setting, the target, which preset is loaded and whether it's been changed, the page you were on and HOME's view. A power cut in the middle of a save loses at most that last change.

## Power-up

1. Pollen loads the last saved state while the output is held silent, then fades the sound in over about 100 ms, so there's no thump.
2. The splash plays for 3.6 seconds; any encoder skips it. The sound doesn't wait for it.
3. You're back on the page you left.

**SYSTEM → `BOOT`** changes where power-up starts:

| BOOT | Starts with |
|---|---|
| `LAST` (default) | Everything as you left it |
| `INIT` | Default settings |
| `F1` … `U16` | That preset's sound and target, with the rig as you left it |

If `BOOT` names an empty user slot, Pollen starts as you left it and says `BOOT SLOT EMPTY`. If the saved state is damaged, it uses the one before it; if none is usable, defaults, with `SETTINGS RESET`.

### Safe boot

Hold **PAGE** while powering up to start from defaults, whatever `BOOT` says. The splash stays until you let go, then `SAFE BOOT` confirms it. Nothing is erased: your saved state is only replaced by your next change, so powering up again without holding **PAGE** brings it back, as long as you haven't touched anything.

## Starting again

**SYSTEM → `INIT ALL`** (three turns) resets every setting to its default. Your user presets are kept; the target goes back to `NONE`.
