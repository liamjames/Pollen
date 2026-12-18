# Screen saver (built, 2026-12-18)

Liam asked for a screen saver against burn-in: petals drifting across the screen and a slow panning camera across a grassy field like the splash's, with daisies now and then. It replaces UX.md's plain dim to a third. Built in `ui/saver.h`, run by `ui::Ui`; not yet run on the module.

![Screen saver](../ux/saver.gif)

![Key frames: 0.6 s (growing in), 6 s, 13 s (a gust), 21 s, 33 s](../ux/saver-sheet.png)

`make saver-gif` draws these from the real code (`host/saver_frames.cpp`, `tools/saver_gif.py`); `docs/ux/saver-1x.gif` is the true 128x32 size at the firmware's 10 frames a second.

## What it shows

| Part | What it does |
|---|---|
| Near grass | Along the bottom (rows 25-31), a blade every 2-4 px, 2-7 px tall, each swaying on its own; pans left at 4 px/s (the camera moving right) |
| Far bank | Tufts 1-3 px on low rolling ground behind it (rows 21-24), at half the speed, for depth |
| Daisies | About one a screen width (a new one every half minute or so): a stalk 9-16 px with a leaf, a 7x7 head (three in four) or a 5x5 one, nodding in the wind |
| Petals | Seven, 1-2 px, tumbling (flat, tilted, edge on, tilted back) across the sky left to right at 6-13 px/s, bobbing and slowly falling; each time one leaves the right edge it comes back from the left at a new height |
| Wind | A breeze from the left that swells to 3.5x every 26 s and fades: the petals speed up and spin faster, and the grass and daisies lean over as the gust crosses the screen (60 px/s) |
| Start | The field grows in from the left over about a second, as in the splash; the petals drift in after it |

## Rules

- **When:** SYSTEM → `SAVER` minutes (OFF, 1-60, default 10) after the last encoder turn or press or knob turned by hand. FREEZE, CV and the clock don't count (a patched clock or LFO would keep it awake forever).
- **Brightness:** a third of `BRIGHTNESS` (8 → 3) while it runs, back at once on a touch.
- **Waking:** any encoder turn or press wakes it, and that touch does nothing else: its events are dropped until both encoders are let go and 400 ms have passed, so you can't turn a page or change a value by accident. A knob turned by hand wakes it and shows its touch view, since the knob has already moved the sound.
- **Notices** (`CLOCK STOPPED`, the overload steps, `SAVE FAILED`) still show over it.
- **Burn-in:** nothing on it stands still. `make host-test` (`saver_nothing_stands_still`) runs 20 minutes of frames: the busiest pixel is lit 34% of the time and never more than 2.5 s at a stretch; 7% of the screen is lit on average.
- **Frames:** 10 a second, the idle pages' rate, so the I2C traffic that reaches the input (fix list F3) is no worse than an idle page. Each frame is a function of its time alone (hashes of world positions and of each petal's lap; time in double so hours of panning don't lose the millisecond), so a late frame just skips ahead. About 10 µs a frame on the host with sanitisers on.
- **Left:** HOME's 1 px pixel shift every 5 minutes (UX.md) is still to build; it covers the labels while you're playing, which the saver can't.
