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
2. **One thing big.** On every screen, one value is in the large font: the parameter being edited, the knob just turned, or the tempo and glitch on HOME. Everything else is context. The exceptions are the two plot pages, SCOPE and EQ, where the picture is the thing: what EQ does only makes sense against the spectrum it is shaping.
3. **Two levels deep, never more.** Left encoder = where (page), right encoder = what (parameter and value). There are no submenus. Pages with many settings list them in order, and you scroll to them with the right encoder's click.
4. **Musical units, not percentages.** Show `1/16T`, `128.0 BPM`, `-0.3 dB`, `120 HZ`, `4:1`. A percentage only where nothing else fits (DRIVE, MIX).
5. **Destructive actions take three turns.** Load, save, capture and init all step `-` `>` `>>` `GO`, as in KALI SMASH. A stray nudge can't wipe a preset mid-set.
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

### Edit pages (COMP, SAT, LIMIT, GLITCH, CLOCK, CV, KNOBS, PRESETS, SYSTEM)

![COMP page](ux/comp.png)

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
| **Beat pips** | 3 x 3 squares at x 111-126, one a beat: up to four on y 1-3, bars of 5-8 beats on two rows (y 1-3 and 5-7), longer bars counting modulo 8. The current beat in the bar is filled. While LOCKING all are outlined; with NO CLOCK they move on the internal tempo (it runs the grid); in HOLD they stop |
| **Glitch marker** | A 4 x 4 square at x 105-108 while a glitch is playing, on every page |
| **Focus value** | 11x18 at y 10, up to x 77. The unit is 6x8 at y 18, right after |
| **Footer** | Position: dots (filled = current) for up to 5 parameters, else `2/9`; then the **next** parameter and its value in 4x6, up to x 77 |
| **Panel** | x 80-127, y 11-31, behind a dotted divider at x 78. A live picture of the page: gain reduction bars, transfer curve, limiter history, repeat shape, clock pulses, CV out bars |

### HOME

![HOME](ux/home.png)

| Region | Content |
|---|---|
| Top row (6x8, y 0) | Tempo `128.0` + where it comes from (4x6): `BPM` a clock (locked or locking), `INT` the internal tempo (INT BPM or taps), `HLD` the clock stopped and the grid holding its tempo (HOME BIG: the same label under `.0`); the grid `1/16` (M6), the loaded preset (4x6, `PUNCH*`: `*` once edited since it was loaded or saved); beat pips at the right |
| Left, rows y 8 / 14 / 20 / 26 (4x6) | Gain reduction for **LO, MD, HI** bands and the **LM** limiter: label, bar (x 10-58, 0-12 dB at 4 px/dB), dB value |
| Middle (x 79-90) | Levels, -36..0 dBFS over 22 px, with a 0 dBFS tick: **IN** L and R (x 79-83, after IN TRIM, so K1's effect shows), then **OUT** L and R (x 86-90), 2 px each. An input clip (at the converter, before TRIM) fills the IN pair for 1 s, an output clip the OUT pair |
| Right box (x 92-127) | **Glitch in progress**: filled, type and repeat count (`ROLL` / `x3`). **Waiting** for QUANTISE: outlined, the type, `WAIT` and a bar filling to the start. **Idle**: outlined, `--`. **Bypass**: filled, `BYP` (below) |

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

- Turning or clicking the right encoder turns the header into an **edit line** for 2 seconds: `>TILT 4.5DB/OCT  5/9`. A turn edits at once; the first click only shows the line, the next ones move on.
- A solid rule under it means "editing".
- The plot keeps running.
- **Hold right** freezes the plot (`FROZEN` at the header's right) and again lets it run. It doesn't reset the setting, as it would on other pages.

![SCOPE edit](ux/scope-edit.png)

As built (M4): the plot's top row is 0 dB and its bottom -RANGE; the levels read as the analyser gives them (pink noise of RMS R reads 20 log R at TILT 3 dB/oct). The header's right shows the SOURCE and CHANNEL unless they are OUT and MONO. With an empty slot the header has no band differences and DIFF says `R1 EMPTY`. AVG:

![SCOPE avg](ux/scope-avg.png)

HOME's SCOPE MINI as built: the band differences (when the slot holds a reference) under HOME's top row, and the live trace at half height, filled 50% under it.

![HOME, SCOPE MINI](ux/home-scope.png)

### EQ

EQ is a plot page, like SCOPE: the curve is drawn over the music it shapes, against the target, with the compressor's band splits marked, so a move can be judged by eye as well as by ear.

![EQ](ux/eq.png)
![EQ, low shelf](ux/eq-low.png)

| Region | Content |
|---|---|
| Header (6x8, y 0-8) | `EQ` tag, the parameter name, its value inverse at the right (≤ 4 characters: `1.0K`, `+5.0`, `0.7`), beat pips |
| Plot (y 10-31, 22 px x 128 columns) | 20 Hz-20 kHz, log scale, the same columns as SCOPE |
| Output spectrum | 25% dither area: SCOPE's live trace of the output (after its TILT), so the EQ's effect shows up in it. As built (M4): SCOPE's SOURCE and CHANNEL, 0 dB at the plot's top and SCOPE's RANGE down to its bottom |
| Target | Dashed line (2 on, 2 off) that inverts what it crosses: the reference trace in SCOPE's current SLOT. None if the slot is empty |
| EQ response | Solid line with a 1 px cleared halo, 0 dB at the middle row, ±12 dB over the plot: the sum of HPF, LOW, BELL, HIGH and TILT as set (TILT with the mini knob), drawn from the analog shapes the filters are held to (within 0.21 dB of the digital EQ: never more than a pixel) |
| Band handles | A 3 x 3 box on the curve at each band's frequency, in a cleared 5 x 5: hollow, or **filled** for the band being edited, with a dotted line down from it |
| Band splits | The compressor's XOVER LO and XOVER HI as dashed vertical lines, so a shelf or bell can be placed in or across a compressor band |

- The value has no big font here; with the plot, the handle moving and the header value are the feedback. The touch view still shows it large if a knob is turned.
- Before the scope exists (M4) the plot shows only the response, handles and splits. As built in M3:

![EQ, M3](ux/eq-plot.png)
![EQ off, M3](ux/eq-plot-off.png)

- TILT has no handle; its item leaves every handle hollow.
- The item's position (`3/10`) is in the plot's top-right corner, in a cleared box under the response.
- With the EQ switched off the tag is outlined and the response is drawn dotted; the spectrum and target keep running.

### COMP

![COMP](ux/comp.png)
![COMP character](ux/comp-char.png)
![COMP, all bands](ux/comp-all.png)

Each of the three bands has its own **CHARACTER, THRESHOLD, RATIO, KNEE, ATTACK, RELEASE and MAKEUP**. The settings mean the same on every character; the character is how the compressor senses level, moves its gain and colours the sound:

| Character | Shown | In a sentence |
|---|---|---|
| **VCA** | `VCA` | Clean and smooth: an RMS detector, so transients pass and the gain barely ripples. Glue |
| **FET** | `FET` | Fast and grabby: follows peaks, releases faster after a short burst than after a long one, adds odd harmonics when pushed. Punch and bite |
| **OPTO** | `OPT` (panel), `OPTO` (value) | Slow and soft: a light cell that grabs deep peaks quickly, lets go in two stages and remembers long compression; a little tube warmth. Levelling |

- **BAND** is the first parameter: `LO`, `MD`, `HI` or `ALL`. The other parameters show and edit the chosen band; the header names it (`MD THRESH`). Changing BAND keeps you on the same parameter, so comparing three thresholds is click, turn, turn.
- **ALL** moves every band at once: a turn steps each band's value by the same number of steps, so their differences stay. The big value is the mid band's; the footer shows the other two (`LO 20MS HI 5.0MS`). For CHARACTER, SOLO and MUTE, ALL sets all three to the value chosen.
- **Panel:** a gain reduction bar per band (0-12 dB, hanging from the top), the band's character under it, and a line under the band(s) being edited.
- XOVER LO, XOVER HI, STEREO and SC HPF come after the band parameters and ignore BAND.

## Controls

| Control | Turn | Click | Hold (0.8 s) |
|---|---|---|---|
| **Left encoder** | Change page | Switch the page's **block on/off** (GLITCH, EQ, COMP, SAT, LIMIT). On other pages: back to the first parameter | Back to **HOME** |
| **Right encoder** | Change the value. On HOME: change view. On SCOPE: edit line | Next parameter (wraps) | Reset the parameter to its default. On SCOPE: **freeze** the plot |
| **Both encoders** | | | Nothing (no clicks or holds of either while both are down). There is no UPDATE: firmware uploads go through the Patch SM's RESET and BOOT buttons (FLASHING.md), so a performance can't fall into the bootloader |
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

**As built in M3** (the knobs with a parameter: K1 IN TRIM, K6 COMP, K7 SAT DRIVE, K8 LIMIT, the left mini as `ML` TILT, whose bar fills from the centre, and the right mini as `MR` OUTPUT, fully clockwise at its BASE):

![Touch view, M3](ux/touch-knob.png)

The hardware can't tell the knob from the CV behind it (HARDWARE.md: the knob attenuates its jack, and there's no jack detect), so M3 shows the reading as `KNOB`, with no `+CV`, `NOW` or notch. Those wait for a way to tell a patched jack.

**As built in M6** (K2 CHANCE with the LENGTH it rolls on, K3 TYPE as `n OF 10` from its BASE, K4 VARIATION with what it does for the playing type, K5 DECAY up to half way and PITCH past it):

![](ux/touch-chance.png) ![](ux/touch-type.png) ![](ux/touch-variation.png) ![](ux/touch-decay-pitch.png)

KNOB POP (KNOBS page) chooses what a turned knob does:

- **TOUCH** (default): the touch view, then back to where you were. Turning or pressing an encoder ends it at once, so the encoders always work on the page you can see.
- **PAGE**: jump to the knob's page and item, and stay.
- **OFF**: nothing.

A move of 1% of the knob's travel counts as a touch, so ADC noise never fires it. A knob that keeps moving for more than 2 s without a 1 s pause (CV through the knob) stops triggering the touch view until it pauses. That's the KALI SMASH rule; the 1 s pause lets an LFO's slow turning points count as movement (`ui/touch.h`).

**Accepted limitation** (the user, 2026-12-07): the same rule applies to a hand, so a knob turned continuously for more than 2 s, with no 1 s pause, loses the touch view until it rests. Telling a long hand turn from CV by the movement's shape was judged too complicated for what it buys.

### MIDI learn

(M7.) Any parameter can be driven by a MIDI CC from the TRS MIDI jack:

1. MIDI page → LEARN → ON. Every header shows `LRN` while learn is waiting.
2. Touch the parameter: go to its page item and turn the right encoder one detent, or move its knob.
3. Send a CC from the controller. A notice confirms it (`CC21 CH1 > DRIVE`) and LEARN goes back to OFF. A left hold cancels.

A parameter may have several CCs, and one CC drives one parameter (learning it again moves it). CLEAR LEARN (three turns) empties the map. The map belongs to the rig, like CV routing: it is saved with the settings, never in a preset.

## Navigation

The page ring, turned with the left encoder (HOME is one turn from SCOPE either way):

```
 ┌─> HOME ─ SCOPE ─ GLITCH ─ CLOCK ─ EQ ─ COMP ─ SAT ─ LIMIT ─ CV ─ KNOBS ─ MIDI ─ PRESETS ─ SYSTEM ─┐
 └─────────────────────────────────────────────────────────────────────────────────────────────────────┘
```

The order follows a set, roughly: watch, glitch, then shape the sound, then setup pages at the far end. Holding left always returns to HOME.

### The tab strip

Turning the left encoder shows the ring in the header, so you can see where you are, what's either side and how many pages there are (the user, 2026-12-11: the tag alone gave no idea of any of that). It stays 1.5 s after the last detent.

![Tab strip](ux/tabs-comp.png)

- **Strip (rows 0-8):** the current page's tag inverse, centred, and two tags each side in 6x8, wrapping round the ring (`SYS` is to HOME's left). The side tags sit a row higher than the current one's text, so two dark rows part them from the rule. A page whose block is off has its tag outlined, as in its header. HOME and SCOPE, which have no header tag, are `HOM` and `SCP` here.
- **Rule (row 9):** a dot per page in the ring (pages not built yet are skipped; DEBUG is in it when it's on), a dash for the current page. The strip shows five tags; the rule shows them all.
- **HOME:** its meters start at row 8, so the strip takes only its top row, without the rule. **SCOPE:** the strip covers its 4x6 header and the plot's top three rows.
- A left click (the block switch) keeps the strip up; the right encoder, a hold left or a touched knob ends it at once, so editing is never held up.
- At rest nothing changes: no static pixels are added (burn-in) and the edit screen stays as it was.
- The right encoder's position is already shown: in the footer on edit pages, in SCOPE's edit line, and on EQ as `n/N` in the plot's top-right corner (under the response, which wins).
- Options compared before this one (a permanent `6/13` counter, a permanent rule, a full-screen page picker, an item scrollbar): `docs/plans/NAV.md`.

### Pages and their parameters (in right-click order)

| Page | Tag | Panel | Parameters |
|---|---|---|---|
| HOME | — | (meters) | — (right encoder: view) |
| SCOPE | — | (plot) | VIEW, SLOT, FROM (AVG / FLAT / WARM / BRIGHT / CLEAR), CAPTURE (3 turns), SOURCE (OUT/IN), AVG TIME, TILT, RANGE, CHANNEL, NORMALISE, FALL |
| GLITCH | GLT | The playing type's shape (REPEAT's heights falling with DECAY), `xN` while one plays; on GRID a bar cut at the grid, on LENGTH `4 X GRID`, on QUANTISE what a press waits for | TYPE base, GRID, LENGTH, TRIGGER (MOMENT/1 SHOT), QUANTISE, MIX MODE, SMOOTH, DECAY base, FILTER, FILTER AMT, CRUSH, RANDOM, CHANCE base, VARIATION base (M6) |
| CLOCK | CLK | Tempo; `JIT 0.3MS` when locked, else LOCKING / HOLD, or `INT TEMPO` + `TAP ON SYNC` with nothing patched; the last 12 edges scrolling 4 px a pulse (a stray a short tick). On DOWNBEAT: the bar's beats as the lock counts them, the one playing filled, `1` under the downbeat | PPQN (1, 2, 4, 8, 24), BAR LEN (1-16), CLK OUT (OFF, BAR, 1/2 ... 1/32, PULSE), OUT DELAY (AUTO = the audio's latency, the default, the footer showing `= 4.2MS`; or 0-50 ms), INT BPM (40-300; taps set it), DOWNBEAT (each detent moves beat 1 by a beat; not saved, 0 at each new lock) |
| EQ | EQ | (whole-screen plot: spectrum, target, response, handles, band splits) | HPF, HPF SLOPE, LOW GAIN, LOW FREQ, BELL GAIN, BELL FREQ, BELL Q, HIGH GAIN, HIGH FREQ |
| COMP | CMP | GR and character per band, edited band underlined | BAND (LO/MD/HI/ALL), then for that band: CHARACTER (VCA/FET/OPTO), THRESHOLD, RATIO, KNEE, ATTACK, RELEASE, MAKEUP, SOLO, MUTE; then XOVER LO, XOVER HI, STEREO, SC HPF |
| SAT | SAT | Transfer curve: the TYPE's curve at the DRIVE playing now (BASE plus K7), input across, output up | TYPE, DRIVE base, MIX, OUTPUT |
| LIMIT | LIM | GR history (5 s, newest at the right, 0-12 dB as COMP's bars; short peaks held so none fall between frames) | CEILING, LIMIT base, LOOKAHEAD, RELEASE, TRUE PEAK |
| CV | CV | Six output bars | OUT 1-6: SOURCE, POLARITY, OFFSET (18), then CLOCK L, CLOCK R |
| KNOBS | KNB | Knob positions: a bar per knob (TILT's from the centre), the edited knob's number inverted | CV BASE for each knob, in panel order and named by the knob (`K7 SAT DRIVE`): the same values as on the blocks' pages. Since M6 all ten: K1, K2 CHANCE, K3 TYPE, K4 VARIATION, K5 DECAY, K6, K7, K8, mini L and mini R (OUTPUT, -60..0 dB, saved with the rig, not in a preset); then KNOB POP |
| MIDI | MID | Last message received | CHANNEL, LEARN, CLEAR LEARN (3 turns), PROG CHANGE, CLOCK SOURCE (M7; see below) |
| PRESETS | PRE | Slot list | SLOT (F1-F8, U1-U16), LOAD (3 turns), SAVE (3 turns) |
| SYSTEM | SYS | CPU now / peak | BYPASS, IN TRIM base (K1 adds to it), GATE (input gate threshold, OFF / -89.9 to -40 dBFS, default -70), BRIGHTNESS, SAVER, BOOT (LAST / a preset / INIT), DEBUG PAGE, INIT ALL (3 turns), version |

![SAT](ux/sat.png)
![LIMIT](ux/limit.png)

As built in M3 (TAPE, TRANSFORMER and TUBE at 12 dB; LIMIT's history):

![SAT TAPE](ux/sat-tape.png)
![SAT TRANSFORMER](ux/sat-xfmr.png)
![SAT TUBE](ux/sat-tube.png)
![LIMIT history](ux/limit-hist.png)
![GLITCH](ux/glitch.png)
![CLOCK](ux/clock.png)
![CV](ux/cvout.png)
![KNOBS, ten knobs](ux/knobs.png)

As built in M6 (TYPE's panel for each type, then GRID, LENGTH, QUANTISE, off, and one playing):

![](ux/glt-repeat.png) ![](ux/glt-roll.png) ![](ux/glt-reverse.png) ![](ux/glt-stop.png) ![](ux/glt-start.png)
![](ux/glt-pitch.png) ![](ux/glt-skip.png) ![](ux/glt-grain.png) ![](ux/glt-chop.png) ![](ux/glt-crush.png)
![](ux/glt-repeat-decay.png) ![](ux/glt-grid.png) ![](ux/glt-length.png) ![](ux/glt-quantise.png) ![](ux/glt-off.png) ![](ux/glt-playing.png)

### Blocks on and off

Left click on GLITCH, EQ, COMP, SAT and LIMIT switches that block on or off, with a 10 ms crossfade. When a block is off:

- Its tag is outlined instead of filled.
- Its panel shows `OFF` (on EQ, the response is drawn dotted instead).
- Its values stay editable, so you can set it up before bringing it in.

![SAT off](ux/sat-off.png)
![EQ off](ux/eq-off.png)

**BYPASS** (all of Pollen) is a SYSTEM setting, as decided. It's also shown on HOME so it can't be missed.

## Presets and the saved state

### Presets

| Kind | Slots | What they are |
|---|---|---|
| **Factory** | `F1`-`F8` | Whole-mix starting points, built into the firmware and read-only. Candidates (drafts now; names and settings are tuned by ear at the very end, in M9, after the hardware optimisations): **CLEAN** (a light VCA, the limiter only catching), **GLUE** (VCA 2:1, slow attack, all bands), **PUNCH** (FET, slower attack so transients come through, fast release), **WARM** (OPTO, tube colour, tape saturation), **BRIGHT** (a high shelf, FET on the high band), **LOUD** (more compression, limiter driven), **SPLIT** (OPTO low, VCA mid, FET high), **LIVE** (GLUE with auto-glitch CHANCE up) |
| **User** | `U1`-`U16` | Your own, in QSPI (D6). A used slot is labelled by the preset it started from with a `+` (`U2 GLUE+`), or `USER` if it started from INIT; an empty one shows `-`. Typed names are not in v1.0 |

**What a preset holds:** the sound. Glitch settings, EQ, every COMP band (character and all six settings, SOLO and MUTE), crossovers, STEREO, SC HPF, SAT, LIMIT, each block's on/off, and the knobs' BASE values. **Not** in a preset: SYSTEM settings, CLOCK setup, CV output routing, KNOB POP, OUTPUT (mini R's BASE), SCOPE settings and the reference traces. Those belong to the rig, not the sound, so loading a preset never breaks a patch.

**Knobs:** a knob adds to its parameter's BASE, which is what a preset stores. With every knob fully left you hear exactly what was saved; a turned knob pushes the loaded preset just as it pushed the last one. So nothing jumps or needs picking up when a preset loads.

**PRESETS page:**

![Load](ux/preset-load.png)
![Save](ux/preset-save.png)

- **SLOT** browses: the big value is the slot's name, the panel lists the slots around it, and nothing changes yet.
- **LOAD** takes three turns, `-` `>` `>>` `GO`. On `GO` the whole preset goes over as one command between blocks: continuous settings glide over 10 ms, switched ones (character, saturation type) crossfade. Notice `F3 PUNCH LOADED`.
- **SAVE** takes three turns into the selected **user** slot, overwriting it; the small text says where (`ONE MORE TURN: U3`). With a factory slot selected, SAVE shows `USER SLOTS ONLY` and does nothing. Notice `U3 SAVED`.
- The loaded preset's name is on HOME's top row, with `*` once anything a preset holds has been changed since it was loaded or saved.

### The saved state, and power-up

Everything is saved as you go: **3 s after the last edit**, the whole state goes to the current-settings ring in QSPI (see ARCHITECTURE.md). That covers every parameter, which preset is loaded and whether it's been edited, the page you were on and the HOME view.

![Splash](ux/splash.gif)

At power-up:

1. The newest valid record in the ring is loaded while the output is held silent (BOOT = LAST, the default). The audio fades in over about 100 ms once the engine has its settings, so there's no thump or burst of default sound.
2. The splash plays for 3.6 s (`ui/splash.h`, design in [plans/SPLASH.md](plans/SPLASH.md)): a flower grows out of moving grass, a gust blows its pollen into `POLLEN`, and the version types on beside it. Then the page you left. The sound isn't held up by it, and any encoder turn or press ends it at once (the turn or press itself is dropped).
3. **SYSTEM → BOOT** can instead start from a chosen preset (sound from the preset, rig settings from the last state) or from INIT.
4. If the newest record is damaged (a cut mid-write), the one before it is used; if none is valid, defaults, with the notice `SETTINGS RESET`.
5. **Safe boot:** hold the left encoder while powering up to start from defaults whatever BOOT says. The splash runs on until it's let go, then the notice `SAFE BOOT`. Nothing is erased: the saved state is only overwritten by the next edit.
6. If BOOT names an empty user slot, the last state is used, with the notice `BOOT SLOT EMPTY`.

## Feedback and states

| State | Shown as | Where |
|---|---|---|
| Glitch playing | HOME right box filled with type and count; 4 x 4 marker in every header | All pages |
| Beat | Beat pips | All pages but SCOPE |
| Clock: none / locking / locked / hold | Pips moving on the internal tempo, `INT` / outlined pips / filled pip moving, `BPM` / pips stop with the last tempo, `HLD`, and a `CLOCK STOPPED` notice once | HOME, CLOCK page |
| Bypass | HOME right box `BYP` | HOME |
| Block off | Outlined tag, `OFF` in panel | Its page |
| CV patched on a knob | `+CV` in the touch view | Touch view |
| Clip (input or output) | That pair of HOME's meter columns (IN or OUT) fills to the 0 dBFS tick and holds 1 s | HOME |
| CPU overload step | Notice: `CPU: TRUE PEAK OFF` | Any (notice) |
| Saved / loaded / captured | Notice for 1.5 s | Any |
| Loaded preset, edited since | Name on HOME's top row, `*` when edited | HOME |
| Power-up | The splash, 3.6 s (any encoder skips it); a notice after it for safe boot, an empty BOOT slot or damaged settings | Power-up |

### Notices and confirmations

![Notice](ux/message.png)

- **Notices** are a centred inverse box over the current screen for 1.5 s: `REF 2 CAPTURED`, `U3 SAVED`, `NO CLOCK`. Notices only report; they never ask a question.
- **Confirmations** are the three-turn pattern, in the focus value. The small text says what the last turn will do.

## Live-use details

- **Glanceability:** in a set, the BIG HOME view and the touch view are the two screens read from a distance. Both use the 11x18 font for the one thing that matters.
- **Screen saver and burn-in:**
  - After SAVER minutes with no encoder or knob activity (default 10), the contrast drops to a third.
  - Any touch restores it at once.
  - HOME shifts its whole layout by 1 px every 5 minutes (a 2 x 2 px cycle).
  - Labels are the main burn-in risk, since meters move.
- **Frame rate:** pages with a live spectrum (SCOPE, EQ, HOME's SCOPE view), the touch view, the tab strip and the second after an encoder moves get 30 frames a second; everything else idles at 10, since each frame's I2C traffic reaches the audio input (fix list F3).
- **Brightness:** SYSTEM → BRIGHTNESS sets the SSD1306 contrast. Dark stages want it low.
- **Latency of the screen:** meters and the touch view update at 30 frames a second. The scope trails the audio by about 50 ms, which is fine for a balance display.
- **Nothing hides behind a timeout except overlays.** Pages stay where you leave them. Only the touch view (1.2 s), notices (1.5 s), the tab strip (1.5 s) and the SCOPE edit line (2 s) time out.

## Text and abbreviations

| Kind | Style | Examples |
|---|---|---|
| Page tags (≤ 3) | 6x8, inverse | `GLT` `CLK` `EQ` `CMP` `SAT` `LIM` `CV` `KNB` `PRE` `SYS` |
| Parameter names (≤ 10) | 6x8 | `LOW GAIN` `THRESHOLD` `LOOKAHEAD` `CV BASE K3` |
| Values (≤ 7) | 11x18 | `+3.5` `1/16T` `-0.3` `ROLL` `GR LO` `4:1` `OPTO` `PUNCH` |
| Preset slots | 6x8 / 4x6 | `F1`-`F8` factory, `U1`-`U16` user |
| Units | 6x8 after big values; 4x6 capitals elsewhere | `dB` `HZ` `MS` `%` `BPM` |
| Small context | 4x6 capitals | `FREQ 120HZ` `JIT 0.3MS` `L+1.5 M-0.5 H-2.0` |

## How the UX gets checked

1. **Mock-ups now:** `python3 tools/ux_mock.py` regenerates every image here. Change a layout there first.
2. **Real renders:** `make screens` draws the pages that exist with the real `ui/` code to PNG, in CI on every push, and `tools/compare_screens.py` checks them against the mock-ups that share their data (COMP and SAT match pixel for pixel). The mock-ups are retired page by page as the real pages land.
3. **On the module, per milestone:**
   - Every page read at arm's length in dim light.
   - Every control's turn, click and hold checked against the controls table.
   - A 30-minute set played without looking at the screen except HOME.
   - A note made of anything that was hard to find.
4. **Screen timing:** the frame time and any buzz from screen activity are measured on the hello-world SCREEN test (ROADMAP M0) before the UI is built on top of them.
