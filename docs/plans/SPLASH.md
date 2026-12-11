# Power-up splash (proposed, 2026-12-11)

Replaces today's still boot screen (UX.md, The saved state, and power-up) with a 3.6 s animation: a flower grows, sways in the wind, and a gust blows its pollen across the screen, where the grains settle into `POLLEN`. The version and what was restored type on beside it, then the page you left. Not built in the firmware yet: this is the design to approve.

![Splash](../ux/splash.gif)

![Key frames](../ux/splash-sheet.png)

`python3 tools/ux_splash.py` draws it with the mock-ups' fonts and pixel rules; `docs/ux/splash-1x.gif` is the true 128x32 size.

## Timeline (30 frames a second, 109 frames)

| Time | What happens |
|---|---|
| 0.00-0.55 s | The stem rises from a tuft at the bottom left; two leaves unfurl as it passes them |
| 0.45-0.95 s | Bud, half open, open (three sprites) |
| 0.5-1.0 s | A gentle sway starts |
| 1.00 s | A gust from the left: the stem bends up to 4 px right, with a damped wobble |
| 1.05-2.55 s | 339 grains, one per lit pixel of `POLLEN` (11x18), leave the flower's right petals, left letters first. Each flies 0.45 s, eased out with a small lift and flutter, and stays lit where it lands |
| 2.55 s | The version types on (`V0.1`, 4x6), then how the state was restored (`LAST STATE`) |
| 2.80 s | The preset and page (`PUNCH*  HOME`, 6x8) |
| 2.9-3.6 s | Hold, the flower still swaying; then the page |

## Layout

| Element | Where |
|---|---|
| Flower | x 0-13 (foot at x 5, head 9x9, centre 23 px above the ground) |
| `POLLEN` | x 15, y 2, 11x18 (x 15-80) |
| Version, how | x 83, y 4 and 12, 4x6: 11 characters to the edge |
| Preset and page | x 15, y 24, 6x8: 17 characters (7-letter name, `*`, two spaces, 7-letter page) |

Two text changes come with it: `PRESET EMPTY` (12 characters) becomes `EMPTY SLOT` to fit the column, and the version should come from git for builds that aren't tagged (below).

## Rules for the firmware

- **The sound isn't delayed.** The audio already starts (silent, then the 100 ms fade-in) before the boot screen; the splash only holds the UI. Knobs work during it.
- **Any encoder turn or press ends it** at once, on the last frame's page; the turn or press is dropped, as today. After a safe boot (left encoder held at power-up) the last frame holds until it's let go, showing `SAFE BOOT`, and that hold doesn't count as a press.
- **Each frame is a pure function of its time:** the stem, sway and grain positions come from `t` and a fixed-seed LCG over the word's pixels, so there's no state, no table of grains, and a late frame just skips ahead. About 60 bytes of sprites.
- **Budget:** drawing a frame is a few hundred float operations and pixel sets (0.2 ms in Python on the host; far less on the M7), on the main loop while the audio interrupt runs as usual. The cost is the I2C frame, the same 30 a second as a live spectrum (`Ui::kFastFrameMs`), so fix list F3's screen noise is no worse than on SCOPE. If that's audible at power-up, the splash can run at 15 frames a second with the same timeline.
- **Version:** `POLLEN_VERSION` is set from the tag in CI release builds; any other build shows `V0.0-M1`. Proposed: the firmware Makefile defaults it to `git describe --tags --abbrev=0`, with `+` when the commit is past the tag (`V0.1+`), which fits the column.
- Where it lives: `ui/splash.h` (platform-free, host-tested: last frame equals the still screen, every frame inside 128x32, grains all landed by 2.55 s), drawn from `app/main.cpp` in place of the 1 s wait, and `make screens` gains `splash`.
