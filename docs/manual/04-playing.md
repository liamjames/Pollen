# Playing it

## The two encoders

The left encoder is **PAGE**: it chooses *where* you are. The right encoder is **VALUE**: it changes *what* you see. Each can be turned, clicked (pressed and let go within 0.8 s) or held (still pressed at 0.8 s).

| | **PAGE** (left) | **VALUE** (right) |
|---|---|---|
| Turn | Next or previous page | Change the value. On HOME: the view. On SCOPE: the edit line |
| Click | Switch the page's block on or off (GLITCH, EQ, COMP, SAT, LIMIT). On other pages: back to the first item | Next item on the page; after the last, back to the first |
| Hold | Back to HOME, from anywhere | Reset the item to its default. On SCOPE: freeze the plot. On DEBUG: clear the peaks |

Pressing both encoders at once does nothing, on purpose. There is no menu route into the firmware updater either, so nothing you do mid-set can stop the module.

> [!TIP]
> Lost? **PAGE hold** always takes you back to HOME.

Choices wrap round (TYPE goes from CRUSH back to REPEAT); numbers stop at their ends (CEILING stops at 0 dB). One detent always moves the finest step. *(From v0.5, fast turns on wide ranges take bigger steps.)*

## Pages

The pages form a ring. **PAGE turn** moves round it, and HOME is one turn from SCOPE either way:

```
HOME ─ SCOPE ─ GLITCH ─ CLOCK ─ EQ ─ COMP ─ SAT ─ LIMIT ─ CV ─ KNOBS ─ MIDI ─ PRESETS ─ SYSTEM ─ (HOME)
```

The order follows a set: watch, glitch, shape the sound, then setup at the far end. CV and MIDI join the ring in v0.5; DEBUG joins it when you switch it on (SYSTEM → `DEBUG PAGE`).

While you turn **PAGE**, the top of the screen shows the ring: the page you're on in the middle, two pages either side, and a dot for every page underneath, so you can see how far round you are. It goes 1.5 seconds after you stop.

![The tab strip](img/tabs-comp.png)
*Turning to COMP: SAT and LIMIT are to its right, EQ and CLOCK to its left.*

Pages stay where you leave them: come back to COMP and you're on the item you left.

## Items and values

Most pages are lists of items. **VALUE click** steps through them; **VALUE turn** changes the one you're on.

![An edit page](img/comp.png)
*The page tag (`CMP`), the item and its value large, its position (`3/14`) and the next item along the bottom, and the page's own picture on the right.*

- **The tag** at the top left names the page. It is filled when the block is on and outlined when it's off.
- **The beat pips** at the top right show the beat in the bar (see [Clock](06-clock.md)). A small square just left of them means a glitch is playing.
- **The bottom line** shows where you are in the list and what comes next, so you know how many clicks away an item is.
- **The panel** on the right is a live picture: gain reduction on COMP, the transfer curve on SAT, the limiter's history on LIMIT.

## Blocks on and off

On GLITCH, EQ, COMP, SAT and LIMIT, **PAGE click** switches that block on or off, with a short crossfade so it doesn't click. Off, the tag is outlined and the panel says `OFF`, but every setting stays editable, so you can set a block up before you bring it in.

![SAT switched off](img/sat-off.png)
*SAT switched off: tag outlined, OFF in the panel.*

## Knobs

Every knob adds to a setting. The setting's own value, the **BASE**, is what you set on its page (or on KNOBS, which lists every knob's BASE together), and what a preset stores. The knob adds to it:

- **K1 IN TRIM** fully left adds nothing; fully right adds 24 dB.
- **K7 SAT** fully left adds nothing to `DRIVE`; fully right adds 48 dB.

So with every big knob fully left you hear exactly what was saved, and turning a knob pushes the sound from there. Loading a preset never makes a knob jump. The two small knobs are different: **TILT** is flat in the middle, and **OUTPUT** is at its BASE fully right and silent fully left.

### CV

Each big knob's CV jack runs through the knob: the knob sets how much of the CV gets through. With a cable in, 0 to +5 V sweeps the setting from its BASE across the knob's range, scaled by the knob, so a fully left knob lets no CV through. Negative voltages count as zero. The small knobs have no CV jacks.

> [!NOTE]
> The Kali can't tell whether a cable is in a CV jack, so the screen can't either. If a knob seems to do too little, check for a cable in its jack.

### The touch view

Turn a knob and its setting fills the screen for 1.2 seconds after you stop, then you're back where you were.

![The touch view](img/touch-knob.png)
*Turning K7: the knob's tag, the setting, its value, and the knob's position as a bar.*

Turning or pressing an encoder ends it at once, so the encoders always act on the page you can see. KNOBS → `KNOB POP` changes what a turned knob does: `TOUCH` (this), `PAGE` (jump to the knob's page and stay) or `OFF`.

A knob that keeps moving for more than 2 seconds without a 1-second rest (an LFO through its CV jack, or a long slow turn by hand) stops showing the touch view until it rests, so CV doesn't keep covering the screen.

## Three turns

Anything you can't undo asks for three turns of **VALUE**: `-` `>` `>>` `GO`. The small text says what the last turn will do. Turning back, clicking to another item or leaving the page cancels it.

This guards **LOAD** and **SAVE** on PRESETS, **CAPTURE** on SCOPE and **INIT ALL** on SYSTEM: a stray nudge mid-set can't wipe anything.

## Notices

Pollen confirms what it did with a notice in the middle of the screen for 1.5 seconds: `U3 SAVED`, `F2 GLUE LOADED`, `R2 CAPTURED`, `CLOCK STOPPED`. Notices only report; they never ask a question.

![A notice](img/notice.png)
*A notice over HOME.*

## Reading the screen

The screen is small, so it's built to be glanced at:

- One thing is always large: the value you're editing, the knob you just turned, or the tempo on HOME's big view.
- Units are musical: `1/16T`, `128.0 BPM`, `-0.3 dB`, `4:1`.
- Nothing important only blinks. Every state that matters has a steady sign; only the beat moves.
- **SYSTEM → BRIGHTNESS** sets the screen's brightness. Dark stages want it low.
