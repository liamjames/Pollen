# Pollen: UX plan for a 128 x 32 screen

How Pollen is played and edited: the screen layouts, the controls, navigation, feedback and the rules that keep a tiny monochrome display readable mid-set. Every screen below is a **pixel-accurate mock-up**: `tools/ux_mock.py` draws it with libDaisy's own font data and the same drawing rules as the firmware, so if it fits here it fits on the module. The data on the screens is illustrative.

![All screens](ux/all.png)

## The display, as it really is

| Fact | Consequence |
|---|---|
| 128 x 32 pixels, 1-bit, no grey | Hierarchy has to come from size, inversion, position and dither, not colour or brightness |
| About 22 x 5.5 mm of glass | At arm's length only the **large font** is comfortably readable. The small font is for reading up close while editing |
| Fonts (libDaisy): 4x6, 6x8, 7x10, 11x18, 16x26 | 6x8 gives 4 lines of 21 characters; 4x6 gives 32 characters; 11x18 gives 11 characters in one big line |
| libDaisy paints every character's **whole cell, background included**, and drops any character that would cross the screen edge | Overlapping text erases what's underneath, and a line that's too long silently loses characters. Hence the layout rules below |
| A full frame takes over 10 ms with libDaisy's driver (one I2C transaction per byte), about 5 ms with the burst transport | Draw at most 30 frames a second, and only send changed frames |
| OLED | Static pixels burn in over many hours; dark backgrounds save power and burn-in |

## Principles

1. **Play from the knobs; the screen confirms.** The 8 knobs, 2 minis and 2 buttons do everything needed mid-set without looking. The screen says what just happened and what state you're in.
2. **One thing big.** On every screen, one value is in the large font: the parameter being edited, the knob just turned, or the tempo and glitch on HOME. Everything else is context.
3. **Two levels deep, never more.** Left encoder = where (page), right encoder = what (parameter and value). There are no submenus. Pages with many settings list them in order, and you scroll to them with the right encoder's click.
4. **Musical units, not percentages.** Show `1/16T`, `128.0 BPM`, `-0.3 dB`, `120 HZ`, `4:1`. A percentage only where nothing else fits (DRIVE, MIX).
5. **Destructive actions take three turns.** Load, save, capture, init and update all step `-` `>` `>>` `GO`, as in KALI SMASH. A stray nudge can't wipe a preset mid-set.
6. **Nothing important only blinks.** Every state that matters has a steady indicator; blinking is only the beat.
7. **The screen is never in the way of audio.** Drawing runs at low priority outside the audio interrupt (see ARCHITECTURE.md). A busy screen can't cause a dropout.

## Typography and layout rules

These came out of the mock-ups: each rule is there because breaking it produced an unreadable screen.

| Rule | Why |
|---|---|
| **Inverse text gets a 1 px lit margin all round**, and only in 6x8 or larger | Without the margin, glyph edges merge with the background. Inverted 4x6 is unreadable |
| **4x6 is capitals, digits and `. - + / : % >` only** | The lowercase letters are 3 px wide blobs (`ms` becomes a smudge): write `MS`, `HZ`, `DB` |
| **Every text region has a right edge, and text is clipped to it** (`TextIn(x, y, s, font, right)`) | libDaisy only clips at the screen edge, so footers ran into the right panel. The firmware gets a clipping helper |
| **Text that sits above other text must end before the lower text's cells start** | Cells paint background: a footer at row 26 erased the bottom of a `dB` unit drawn to row 27 (it read `dR`) |
| **Nothing may cross row 31** | A glyph that would is not drawn at all: the HOME limiter row lost its label in the first mock-up |
| **Selection of a single small character: outline it, don't invert it** | An inverted 4x6 `M` is a blob; an outlined one reads |
| **A trace over a filled area: dither one, draw the other solid with a 1 px dark halo** | Dotted lines vanish into a fill; dither vs. solid line reads at a glance |
| **Names ≤ 10 characters (header), tags ≤ 3 (page tags), focus values ≤ 7 characters** | Fixed by the space: see the anatomy below |

## Screen anatomy

### Edit pages (EQ, COMP, SAT, LIMIT, GLITCH, CLOCK, CV, KNOBS, PRESETS, SYSTEM)

![EQ page](ux/eq.png)

```
x:0                                    77 78 80                             127
y:0  [TAG] PARAMETER NAME                      (glitch marker 105-108) ▪▫▫▫  ← header, rows 0-9
y:10 BIG VALUE (11x18, ≤7 chars)  unit (6x8, rows 18-25) ┊  PANEL: page visual   ← focus, rows 10-25
y:26 n/N or ▪··· NEXT PARAMETER (4x6, to x 77)           ┊  (x 80-127, y 11-31)   ← footer, rows 26-31
```

| Element | Spec |
|---|---|
| **Page tag** | 2-3 letters, 6x8, inverse with margin (box x 0..n, y 0-8). Outlined, not filled, when the page's block is switched **off** |
| **Parameter name** | 6x8 at y 1, from tag end + 3 px to x 104 |
| **Beat pips** | Four 3 x 3 squares at x 111-126, y 1-3. The current beat in the bar is filled. While LOCKING all four are outlined; with NO CLOCK there are no pips, a dash instead |
| **Glitch marker** | A 4 x 4 square at x 105-108 while a glitch is playing, on every page |
| **Focus value** | 11x18 at y 10, up to x 77. The unit is 6x8 at y 18, right after |
| **Footer** | Position: dots (filled = current) for up to 5 parameters, else `2/9`; then the **next** parameter and its value in 4x6, up to x 77 |
| **Panel** | x 80-127, y 11-31, behind a dotted divider at x 78. A live picture of the page: EQ curve, gain reduction bars, transfer curve, limiter history, repeat shape, clock pulses, CV out bars |

### HOME

![HOME](ux/home.png)

| Region | Content |
|---|---|
| Top row (6x8, y 0) | Tempo `128.0` + `BPM` (4x6), the grid `1/16`; beat pips at the right |
| Left, rows y 8 / 14 / 20 / 26 (4x6) | Gain reduction for **LO, MD, HI** bands and the **LM** limiter: label, bar (x 10-58, 0-12 dB at 4 px/dB), dB value |
| Middle (x 79-87) | Output level, L and R, -36..0 dBFS, with a 0 dBFS tick |
| Right box (x 92-127) | **Glitch in progress**: filled, type and repeat count (`ROLL` / `x3`). **Idle**: outlined, `--`. **Bypass**: filled, `BYP` (below) |

![HOME, bypass](ux/home-bypass.png)

The right encoder on HOME switches between **HOME views**:

- **METERS** (above).
- **BIG**: tempo and glitch only, in the large font, readable from across a stage.
- **SCOPE MINI**: the spectrum at half height under the top row.

![HOME, big view](ux/home-tempo.png)

### SCOPE

![SCOPE overlay](ux/scope-overlay.png)
![SCOPE diff](ux/scope-diff.png)

| Region | Content |
|---|---|
| Header (4x6, y 0-5) | Reference slot `R2`, view `OVR` / `DIFF` / `AVG`, and the band differences `L+1.5 M-0.5 H-2.0` |
| Plot (y 7-31, 25 px x 128 columns) | 20 Hz-20 kHz, log scale. Ticks at the top mark the two crossover frequencies |
| OVERLAY | Reference = 50% dither area. Live = solid line with a 1 px cleared halo |
| DIFF | Live minus reference about a dotted centre line, ±6 dB (the range follows RANGE) |
| AVG | Like OVERLAY, with the long-term average in place of the live trace |

SCOPE's settings are edited without leaving the plot:

- Turning or clicking the right encoder turns the header into an **edit line** for 2 seconds: `>TILT 4.5 DB/OCT  4/10`.
- A solid rule under it means "editing".
- The plot keeps running.

![SCOPE edit](ux/scope-edit.png)

## Controls

| Control | Turn | Click | Hold (0.8 s) |
|---|---|---|---|
| **Left encoder** | Change page | Switch the page's **block on/off** (GLITCH, EQ, COMP, SAT, LIMIT). On other pages: back to the first parameter | Back to **HOME** |
| **Right encoder** | Change the value. On HOME: change view. On SCOPE: edit line | Next parameter (wraps) | Reset the parameter to its default. On SCOPE: **freeze** the plot |
| **Both encoders** | | | 3 s: **UPDATE?** confirm screen (turn right to `GO`), never straight into the bootloader mid-set |
| **Knobs K1-K8, minis** | Set their parameter directly. **Touch view** (below) | | |
| **FREEZE button / gate** | Glitch trigger: MOMENT (repeats while held) or ONE SHOT | | |
| **SYNC jack** | Clock in. The button only taps tempo when no clock is patched | | |

**Encoder acceleration:** wide ranges (Hz, ms, dB) step faster when turned quickly. One detent always moves the smallest step, so fine edits are never jumpy.

**Enum values wrap; numbers stop at their ends.** For example, glitch TYPE wraps from CRUSH back to REPEAT, but CEILING stops at 0 dB.

### Touch view

![Touch view](ux/touch.png)

Turning a knob (by hand, not CV) shows its parameter over the whole screen for **1.2 seconds** after it stops:

| Element | Content |
|---|---|
| Header | Knob tag `K1` (inverse), the parameter name, and `+CV` if a cable is patched |
| Focus value | The resulting value, large |
| Small text | `KNOB 55%` / `NOW 42%`: the knob position, and the value after CV |
| Bottom bar | Filled to the knob position; a notch marks where the CV has taken it right now |

KNOB POP (SYSTEM) chooses what a turned knob does:

- **TOUCH** (default): the touch view, then back to where you were.
- **PAGE**: jump to the knob's page and stay.
- **OFF**: nothing.

A knob that keeps moving for more than 2 s with no hand on it (CV through an attenuator) doesn't trigger the touch view. That's the KALI SMASH rule.

## Navigation

The page ring, turned with the left encoder (HOME is one turn from SCOPE either way):

```
 ┌─> HOME ─ SCOPE ─ GLITCH ─ CLOCK ─ EQ ─ COMP ─ SAT ─ LIMIT ─ CV ─ KNOBS ─ PRESETS ─ SYSTEM ─┐
 └──────────────────────────────────────────────────────────────────────────────────────────────┘
```

The order follows a set, roughly: watch, glitch, then shape the sound, then setup pages at the far end. Holding left always returns to HOME.

### Pages and their parameters (in right-click order)

| Page | Tag | Panel | Parameters |
|---|---|---|---|
| HOME | — | (meters) | — (right encoder: view) |
| SCOPE | — | (plot) | VIEW, SLOT, CAPTURE (3 turns), SOURCE (OUT/IN), AVG TIME, TILT, RANGE, CHANNEL, NORMALISE, FALL |
| GLITCH | GLT | Repeat shape | TYPE base, RANDOM, TRIGGER (MOMENT/ONE SHOT), MIX MODE, QUANTISE, SMOOTH, DECAY base, FILTER, FILTER AMT, CRUSH |
| CLOCK | CLK | Tempo, jitter, pulses | PPQN, BAR LEN, CLK OUT (DIV), CLK OUT DELAY, TAP/INT BPM |
| EQ | EQ | Response curve, current band marked | HPF, HPF SLOPE, LOW GAIN, LOW FREQ, BELL GAIN, BELL FREQ, BELL Q, HIGH GAIN, HIGH FREQ |
| COMP | CMP | GR per band, current band outlined | BAND (LO/MD/HI), CHARACTER, THRESHOLD, RATIO, ATTACK, RELEASE, MAKEUP, SOLO; then XOVER LO, XOVER HI, STEREO, SC HPF |
| SAT | SAT | Transfer curve | TYPE, DRIVE base, MIX, OUTPUT |
| LIMIT | LIM | GR history (~5 s) | CEILING, LIMIT base, LOOKAHEAD, RELEASE, TRUE PEAK |
| CV | CV | Six output bars | OUT 1-6: SOURCE, POLARITY, OFFSET (18), then CLOCK L, CLOCK R |
| KNOBS | KNB | Knob positions | CV BASE for K1-K8, KNOB POP |
| PRESETS | PRE | Slot list | SLOT, LOAD (3 turns), SAVE (3 turns) |
| SYSTEM | SYS | CPU now / peak | BYPASS, IN TRIM, BRIGHTNESS, SAVER, DEBUG PAGE, UPDATE (3 turns), INIT ALL (3 turns), version |

**COMP's band selection** is its first parameter, BAND. Changing it keeps you on the same parameter (say, THRESHOLD) for the new band, so comparing three thresholds is click, turn, turn.

![COMP](ux/comp.png)
![SAT](ux/sat.png)
![LIMIT](ux/limit.png)
![GLITCH](ux/glitch.png)
![CLOCK](ux/clock.png)
![CV](ux/cvout.png)

### Blocks on and off

Left click on GLITCH, EQ, COMP, SAT and LIMIT switches that block on or off, with a 10 ms crossfade. When a block is off:

- Its tag is outlined instead of filled.
- Its panel shows `OFF`.
- Its values stay editable, so you can set it up before bringing it in.

![EQ off](ux/eq-off.png)

**BYPASS** (all of Pollen) is a SYSTEM setting, as decided. It's also shown on HOME so it can't be missed.

## Feedback and states

| State | Shown as | Where |
|---|---|---|
| Glitch playing | HOME right box filled with type and count; 4 x 4 marker in every header | All pages |
| Beat | Beat pips | All pages but SCOPE |
| Clock: none / locking / locked / hold | Dash / outlined pips / filled pip moving / pips stop moving with the last tempo shown | HOME, CLOCK page |
| Bypass | HOME right box `BYP` | HOME |
| Block off | Outlined tag, `OFF` in panel | Its page |
| CV patched on a knob | `+CV` in the touch view | Touch view |
| Clip (input or output) | The output meter column fills to the 0 dBFS tick and holds 1 s | HOME |
| CPU overload step | Notice: `CPU: TRUE PEAK OFF` | Any (notice) |
| Saved / loaded / captured | Notice for 1.5 s | Any |

### Notices and confirmations

![Notice](ux/message.png)

- **Notices** are a centred inverse box over the current screen for 1.5 s: `REF 2 CAPTURED`, `PRESET 3 SAVED`, `NO CLOCK`. Notices only report; they never ask a question.
- **Confirmations** are the three-turn pattern, in the focus value. The small text says what the last turn will do.

![Preset save](ux/preset-save.png)

## Live-use details

- **Glanceability:** in a set, the BIG HOME view and the touch view are the two screens read from a distance. Both use the 11x18 font for the one thing that matters.
- **Screen saver and burn-in:**
  - After SAVER minutes with no encoder or knob activity (default 10), the contrast drops to a third.
  - Any touch restores it at once.
  - HOME shifts its whole layout by 1 px every 5 minutes (a 2 x 2 px cycle).
  - Labels are the main burn-in risk, since meters move.
- **Brightness:** SYSTEM → BRIGHTNESS sets the SSD1306 contrast. Dark stages want it low.
- **Latency of the screen:** meters and the touch view update at 30 frames a second. The scope trails the audio by about 50 ms, which is fine for a balance display.
- **Nothing hides behind a timeout except overlays.** Pages stay where you leave them. Only the touch view (1.2 s), notices (1.5 s) and the SCOPE edit line (2 s) time out.

## Text and abbreviations

| Kind | Style | Examples |
|---|---|---|
| Page tags (≤ 3) | 6x8, inverse | `GLT` `CLK` `EQ` `CMP` `SAT` `LIM` `CV` `KNB` `PRE` `SYS` |
| Parameter names (≤ 10) | 6x8 | `LOW GAIN` `THRESHOLD` `LOOKAHEAD` `CV BASE K3` |
| Values (≤ 7) | 11x18 | `+3.5` `1/16T` `-0.3` `ROLL` `GR LO` `4:1` |
| Units | 6x8 after big values; 4x6 capitals elsewhere | `dB` `HZ` `MS` `%` `BPM` |
| Small context | 4x6 capitals | `FREQ 120HZ` `JIT 0.3MS` `L+1.5 M-0.5 H-2.0` |

## How the UX gets checked

1. **Mock-ups now:** `python3 tools/ux_mock.py` regenerates every image here. Change a layout there first.
2. **Real renders later:** once `ui/` exists, `make screens` draws every page with the real code to PNG, in CI on every push, replacing the mock-ups.
3. **On the module, per milestone:**
   - Every page read at arm's length in dim light.
   - Every control's turn, click and hold checked against the controls table.
   - A 30-minute set played without looking at the screen except HOME.
   - A note made of anything that was hard to find.
4. **Screen timing:** the frame time and any buzz from screen activity are measured on the hello-world SCREEN test (ROADMAP M0) before the UI is built on top of them.
