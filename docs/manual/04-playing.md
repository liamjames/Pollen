# Playing it

Pollen is built to be played from the knobs. Each mastering knob does one job that a reference can measure, and as you turn it the screen shows where it would have to go to match your target. The pages are for choices you make once (a compressor's character, a saturation type, a frequency), not for trimming values live.

## The two encoders

The left encoder is **PAGE**: it chooses *where* you are, and held down it is **SHIFT**. The right encoder is **VALUE**: it changes *what* you see. **VALUE** can be turned, clicked (pressed and let go within 0.8 s) or held (still pressed at 0.8 s).

| | **PAGE** (left) | **VALUE** (right) |
|---|---|---|
| Turn | Next or previous page | Change the value. On HOME: the view. On MATCH: the edit line |
| Press | **SHIFT** for as long as it's down ([below](#shift)). A press on its own changes nothing | Click: next item on the page; after the last, back to the first |
| Held, and turned | **SHIFT + PAGE turn**, either way: back to HOME | Hold: reset the item to its default. On MATCH: freeze the plot. On DEBUG: clear the peaks |

Pressing **VALUE** while **PAGE** is down does nothing, on purpose. There is no menu route into the firmware updater either, so nothing you do mid-set can stop the module.

> [!TIP]
> Lost? Hold **PAGE** and turn it one detent: you're back on HOME.

Choices wrap round (`BAND` goes from ALL back to LO); numbers stop at their ends (CEILING stops at 0 dB). One detent always moves the finest step. *(From v0.5, fast turns on wide ranges take bigger steps.)*

## Pages

The pages form a ring. **PAGE turn** moves round it, and HOME is one turn from MATCH either way:

```
HOME ─ MATCH ─ CLOCK ─ TONE ─ COMP ─ SAT ─ LIMIT ─ PRESETS ─ CV ─ MIDI ─ KNOBS ─ SYSTEM ─ (HOME)
```

The order follows a set: watch and match, then shape the sound, then load a preset, then the rig's setup at the far end. CV and MIDI join the ring in v0.5; DEBUG joins it when you switch it on (SYSTEM → `DEBUG PAGE`). The glitch has no page: it's all on **FREEZE** and the knobs.

While you turn **PAGE**, the top of the screen shows the ring: the page you're on in the middle, two pages either side, and a dot for every page underneath, so you can see how far round you are. It goes 1.5 seconds after you stop.

![The tab strip](img/tabs-comp.png)
*Turning to COMP: SAT and LIMIT are to its right, TONE and CLOCK to its left.*

Pages stay where you leave them: come back to COMP and you're on the item you left.

## Items and values

Most pages are lists of items. **VALUE click** steps through them; **VALUE turn** changes the one you're on.

![An edit page](img/comp.png)
*The page tag (`CMP`), the item and its value large, its position (`4/16`) and the next item along the bottom, and the page's own picture on the right.*

- **The tag** at the top left names the page. It is filled when the block is on and outlined when it's off.
- **The beat pips** at the top right show the beat in the bar (see [Clock](06-clock.md)). A small square just left of them means a glitch is playing.
- **The bottom line** shows where you are in the list and what comes next, so you know how many clicks away an item is.
- **The panel** on the right is a live picture: gain reduction on COMP, the transfer curve on SAT, the limiter's history on LIMIT.

### DETAIL

SYSTEM → `DETAIL` chooses how much each page lists. **Off** (the default), a page lists what you'd choose live: COMP has its character, ratio, attack, release and stereo mode, not its thresholds, knees or makeup. **On**, every setting is listed, for building presets at home. Nothing is lost either way: a hidden setting keeps its value, presets keep everything, and [The pages](05-pages.md) marks which items need DETAIL.

## Blocks on and off

TONE, COMP, SAT and LIMIT each start with `BLOCK`: turn it to switch that block off or on, with a short crossfade so it doesn't click. Off, the tag is outlined and the panel says `OFF`, but every setting stays editable, so you can set a block up before you bring it in. Since it's an item rather than a button, a stray press can't drop a block mid-set.

![SAT switched off](img/sat-off.png)
*SAT switched off: tag outlined, OFF in the panel.*

## Knobs

Every knob moves a setting. The setting's own value, the **BASE**, is what a preset stores (and what MATCH sets, and KNOBS lists); the knob works from it:

| Knob | Plays | **SHIFT** + the knob |
|---|---|---|
| **K1** | `TYPE`: the ten glitch types, then RANDOM | `GRID` |
| **K2** | `VARIATION`: the type's one amount | `DECAY`, then PITCH |
| **K3** | **LOW**: the low shelf, ±12 dB | `HPF` |
| **K4** | **MID**: the mid bell, ±12 dB | `MID FREQ` |
| **K5** | **HIGH**: the high shelf, ±12 dB | `TILT` |
| **K6** | **COMP**: drive into all three bands, 0 to 36 dB | `BALANCE` |
| **K7** | **SAT**: drive, 0 to 48 dB | `MIX` |
| **K8** | **WIDTH**: 0 to 200% | The glitch's filter (`GLT FILTER`) |
| **IN** (left small) | The input level: silent, then -48 to +12 dB, unity at about two o'clock | |
| **LIMIT** (right small) | Drive into the limiter, 0 to 30 dB | |

- **K3 LOW**, **K4 MID**, **K5 HIGH** and **K8 WIDTH** are **centred**: in the middle the knob gives its BASE, and it cuts or boosts either side.
- The others **add** from fully left: **K6**, **K7** and **LIMIT** fully left add nothing; **K1** and **K2** fully left give the BASE.
- **IN** is the exception: it is the level itself, with SYSTEM → `IN TRIM` as an offset under it (0 by default).

So with the knobs set like that (the centred ones in the middle, the rest fully left) you hear exactly what was saved, and turning a knob pushes the sound from there. Loading a preset never makes a knob jump. There's no output level knob: the limiter makes its ceiling up to 0 dBFS, so the output is as loud as it can be without clipping (SYSTEM → `OUTPUT`, with DETAIL on, if your rig wants less).

### CV

Each big knob's CV jack runs through the knob: with a cable in, the knob scales the voltage, and the result takes the knob's place. +5 V acts like the knob where it is, 0 V like the knob fully left, so a fully left knob lets no CV through. On a centred knob that means 0 V cuts as far as the knob would fully left: start with the CV around +2.5 V. Negative voltages count as zero. CV always drives the knob's first setting, never its SHIFT one. The small knobs have no CV jacks.

> [!NOTE]
> The Kali can't tell whether a cable is in a CV jack, so the screen can't either. If a knob seems to do too little, check for a cable in its jack.

### SHIFT

Hold **PAGE** and turn a big knob: it moves its second setting instead (the table above). `SHIFT` shows in the header the moment **PAGE** goes down.

![SHIFT + K3](img/shift-touch.png)
*SHIFT held, K3 turned: the high-pass filter.*

Nothing jumps either way. While you hold **PAGE**, the knob's first setting stays where it was, and the knob moves the second one by as much as you turn it. Let go and the first setting carries on from where it was, wherever the knob now sits. The small knobs have no SHIFT setting.

### The touch view

Turn a knob and its setting fills the screen for 1.2 seconds after you stop, then you're back where you were.

![The touch view](img/touch-knob.png)
*Turning K7: the knob's tag, the setting, its value, and the knob's position as a bar.*

Turning or pressing an encoder ends it at once, so the encoders always act on the page you can see. KNOBS → `KNOB POP` changes what a turned knob does: `TOUCH` (this), `PAGE` (jump to the knob's page and stay) or `OFF`.

A knob that keeps moving for more than 2 seconds without a 1-second rest (an LFO through its CV jack, or a long slow turn by hand) stops showing the touch view until it rests, so CV doesn't keep covering the screen.

## Targets

A **target** is what a reference mix measured: its spectrum, the balance of its low, mid and high bands, its crest (peak to loudness), its width and how hard each compressor band works. MATCH has a list of them, one for each reference track Pollen was tuned on, by name; a preset can also carry its own ([MATCH](05-pages.md#match)). Picking one also sends the EQ's three frequencies drifting, over a few seconds, to where the bands fit it best. A track can't show how hard its compressor worked, so with a track's target COMP and BALANCE aim at the loaded preset's gain reduction.

While you play, Pollen listens to the last 8 seconds of your mix through the chain and works out, four times a second, where each mastering knob would have to sit to meet the target. These are the knobs' **targets**:

| Knob | Its target |
|---|---|
| **K3 LOW**, **K4 MID**, **K5 HIGH**, **SHIFT + K5** TILT | Your spectrum's shape against the target's: the broad slope first (TILT), then the ends (the shelves), then the middle |
| **K6 COMP**, **SHIFT + K6** BALANCE | How hard the target's compressor bands worked, overall and between low and high |
| **K8 WIDTH** | The target's side signal against its middle |
| **LIMIT** | The target's crest: how far its peaks stand above its loudness |
| **IN** | The level the presets expect, -18 dBFS RMS |

Turn one of these knobs and its touch view shows its target:

![LOW with a target](img/touch-low.png)
*K3 at +5.9 dB, the target at -1.5 dB: turn down 7.4 dB. The tick on the bar is where the target is.*

- `TGT -1.5DB` is the target, and `DOWN 7.4DB` (or `UP`) how far to turn. Within half a dB (1 dB for COMP, BALANCE and IN, 5% for WIDTH) it says `MATCH`, inverted.
- **The tick** on the bar marks where the knob would hit the target. It is hollow while the target is still being measured, and an arrow at the bar's end means the target is beyond the knob's travel.
- `NO TARGET` means none is picked (MATCH → `TARGET`); `TGT --` that this knob has none yet.
- `MEASURING` shows for 3 seconds of music after a change. A target holds still while you turn its knob and for 3 seconds after, so it never runs away from your hand. Quiet passages and glitches don't count.
- `BASE -6.5DB` means the knob can't reach the target from its BASE. MATCH's three turns fix that for every knob at once.

![LIMIT out of reach](img/touch-under-base.png)
*LIMIT at 14 dB with a target of 4.5 dB, below the knob's travel: the BASE has to come down 6.5 dB.*

HOME's MATCH view shows all eight at once ([HOME](05-pages.md#home)). Targets only ever *show*: nothing moves a knob's setting by itself. MATCH on the MATCH page sets every BASE to its target when you ask, and one turn back undoes it.

> [!TIP]
> In a set, leave HOME on its MATCH view. A glance tells you which knob is furthest off and which way to turn it; your ears decide whether to go all the way.

## Three turns

Anything you can't undo asks for three turns of **VALUE**: `-` `>` `>>` `GO`. The small text says what the last turn will do. Turning back, clicking to another item or leaving the page cancels it.

This guards **LOAD** and **SAVE** on PRESETS, **MATCH** on MATCH, and **INIT ALL** on SYSTEM: a stray nudge mid-set can't wipe anything.

## Notices

Pollen confirms what it did with a notice in the middle of the screen for 1.5 seconds: `U3 SAVED`, `F2 GLUE LOADED`, `TARGET TAKEN`, `MATCHED`, `CLOCK STOPPED`. Notices only report; they never ask a question.

![A notice](img/notice.png)
*A notice over HOME.*

## Reading the screen

The screen is small, so it's built to be glanced at:

- One thing is always large: the value you're editing, the knob you just turned, or the tempo on HOME's big view.
- Units are musical: `1/16T`, `128.0 BPM`, `-0.3 dB`, `4:1`.
- Nothing important only blinks. Every state that matters has a steady sign; only the beat moves.
- **SYSTEM → BRIGHTNESS** sets the screen's brightness. Dark stages want it low.
