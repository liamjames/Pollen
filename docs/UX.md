# Pollen: UX plan for a 128 x 32 screen

How Pollen is played and edited: the screen layouts, the controls, navigation, feedback and the rules that keep a tiny monochrome display readable mid-set. Every screen below is a **pixel-accurate mock-up**: `tools/ux_mock.py` draws it with libDaisy's own font data and the same drawing rules as the firmware, so if it fits here it fits on the module. The data on the screens is illustrative. Screens from `manual/img/` are real renders of the `ui/` code (`make screens`), used for the M7 pages that have no mock-up.

**Since M7 the UX is target-first** (the user, 2026-12-12; [plans/TARGETS.md](plans/TARGETS.md), decisions P1-P11): a preset is a sound and a target; Pollen works out where each mastering knob would have to sit to meet the target as it listens (the rolling targets) and shows it as the knob turns; MATCH sets every BASE to its target when asked; pages hold the creative choices, and the trims only with DETAIL on. This document describes the result; the plan has the reasoning.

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
2. **The knobs match, the hands decide.** Each mastering knob (and its SHIFT layer) moves one thing a target can measure, and its touch view shows the target. Nothing follows the target by itself: MATCH applies it only when asked, with an undo.
3. **Menus are for creative choices.** Pages list what you'd choose (character, attack, release, ratio, type, frequencies); what you'd have to trim live (thresholds, gains, makeup, ceilings) is the knobs' BASEs, listed only with SYSTEM → DETAIL on.
4. **One thing big.** On every screen, one value is in the large font: the parameter being edited, the knob just turned, or the tempo and glitch on HOME. Everything else is context. The exceptions are the two plot pages, MATCH and TONE, where the picture is the thing: what EQ does only makes sense against the spectrum it is shaping.
5. **Two levels deep, never more.** Left encoder = where (page), right encoder = what (parameter and value). There are no submenus. Pages with many settings list them in order, and you scroll to them with the right encoder's click.
6. **Musical units, not percentages.** Show `1/16T`, `128.0 BPM`, `-0.3 dB`, `120 HZ`, `4:1`. A percentage only where nothing else fits (DRIVE, MIX).
7. **Destructive actions take three turns.** Load, save, MATCH and init all step `-` `>` `>>` `GO`, as in KALI SMASH. A stray nudge can't wipe a preset mid-set.
8. **Nothing important only blinks.** Every state that matters has a steady indicator; blinking is only the beat.
9. **The screen is never in the way of audio.** Drawing runs at low priority outside the audio interrupt (see ARCHITECTURE.md). A busy screen can't cause a dropout.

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

### Edit pages (CLOCK, COMP, SAT, LIMIT, PRESETS, CV, KNOBS, SYSTEM)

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
| **Parameter name** | 6x8 at y 1, from tag end + 3 px to x 104. While the left encoder is held, `SHIFT` outlined over it |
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
| Middle (x 79-90) | Levels, -36..0 dBFS over 22 px, with a 0 dBFS tick: **IN** L and R (x 79-83, after IN, so mini L's effect shows), then **OUT** L and R (x 86-90), 2 px each. An input clip (at the converter, before TRIM) fills the IN pair for 1 s, an output clip the OUT pair |
| Right box (x 92-127) | **Glitch in progress**: filled, type and repeat count (`ROLL` / `x3`). **Waiting** for QUANTISE: outlined, the type, `WAIT` and a bar filling to the start. **Idle**: outlined, `--`. **Bypass**: filled, `BYP` (below) |

![HOME, bypass](ux/home-bypass.png)

The right encoder on HOME switches between **HOME views**:

- **METERS** (above).
- **BIG**: tempo and glitch only, in the large font, readable from across a stage.
- **MATCH** (since M7, replacing SCOPE MINI): the eight targets in two columns, below.

![HOME, big view](ux/home-tempo.png)

### MATCH (was SCOPE)

The target's page: pick it, and MATCH. A plain list page since 2026-12-13 (Liam: the plot page and on-module takes were too fiddly; the spectrum against the target stays on TONE). Tag `MAT`.

Items: **TARGET** (a list), **MATCH**; with DETAIL, TILT, RANGE and FALL, the display settings of TONE's spectrum. VIEW, SLOT, FROM, AVG TIME and NORMALISE retired (the ids stay); SOURCE and CHANNEL too (2026-12-13): the analyser always hears OUT in mono, which the tone targets need (a SOURCE left on IN from M4's checks had silently switched them off).

- **TARGET:** `NONE`, then the built-in reference targets, one per reference track by name (`core/ref_targets.h`, made on the host by `make ref-targets` from the tracks listed in `tools/ref_targets.tsv`). A turn picks one at once (no confirm) and marks the preset changed (`*`); the list wraps. Picking one (or PRESETS → TAKE TARGET) starts the band fit (the user, 2026-12-13): once the tone targets are in (3 s of programme), `core::match::BandFit` searches LOW FREQ, MID FREQ and HIGH FREQ over their ranges, 1/6 octave apart, for the smallest residual against the target (gains refitted jointly, 40 Hz-12 kHz), a candidate per main-loop pass; then each frequency glides there along a smoothstep over 3 s (`app/match.cpp`). The bands stay in order at least 2 octaves apart (`BandFit::kMinGapOct`, the user 2026-12-14): closer candidates aren't tried, and bands that start closer are spread first, so they move even when the fit doesn't improve. Otherwise nothing moves unless the fit is 10% better; a frequency turned by hand meanwhile is left alone. A track's target has no gain reduction, so COMP and BALANCE keep the loaded preset's (`core::RefTarget`), or have no target. A preset's own target shows as the preset (`F3 PUNCH`), outside the list: right goes to the first track, left to `NONE`. The panel lists the targets either side, the one in use inverse.
- **MATCH:** three turns set the BASEs of LOW, MID, HIGH, COMP, WIDTH and LIMIT so each knob where it sits lands on its target, and TILT and BALANCE to theirs (not IN, whose ends are fixed). Targets still measuring are left. One turn back within 10 s undoes it (`UNDONE`). Notice `MATCHED`, or `STILL MEASURING` / `NO TARGET`.

![MATCH, TARGET](manual/img/match-target.png)
![MATCH, a preset's target](manual/img/match-target-preset.png)
![MATCH, confirming](manual/img/match-match.png)

### HOME: MATCH view

The eight knob targets at a glance, two columns: tone left (`LOW` `MID` `HI` `TLT`), dynamics and width right (`CMP` `BAL` `LIM` `WID`). Each row is a centre-zero bar in knob travel (the centre is where the knob sits, the tick where the target is) and the distance, right-aligned; `OK` boxed within tolerance, `--` with no target, the tick hollow while measuring. IN's target is only in its touch view. It idles at 10 frames a second (the targets move 4 times a second).

![HOME, MATCH view](manual/img/home-match.png)

### TONE (was EQ)

TONE is a plot page, like MATCH: the curve is drawn over the music it shapes, against the target, with the compressor's band splits marked, so a move can be judged by eye as well as by ear. Tag `TON` in the tab strip, `TONE` in the header (`EQ` in DEBUG's stage list).

![EQ](ux/eq.png)
![EQ, low shelf](ux/eq-low.png)

| Region | Content |
|---|---|
| Header (6x8, y 0-8) | `TONE` tag, the parameter name, its value inverse at the right (≤ 4 characters: `1.0K`, `+5.0`, `0.7`), beat pips |
| Plot (y 10-31, 22 px x 128 columns) | 20 Hz-20 kHz, log scale, the same columns as MATCH |
| Output spectrum | 25% dither area: MATCH's live trace of the output (after its TILT), so the EQ's effect shows up in it. OUT in mono, 0 dB at the plot's top and MATCH's RANGE down to its bottom |
| Target | Dashed line (2 on, 2 off) that inverts what it crosses: the target's spectrum. None with no target |
| Targets' curve | (M7) Dotted, with a cleared 3 x 3 round each dot, under the solid curve: the response LOW, MID, HIGH and TILT ask for. The gap to the solid curve is how far the knobs are from their targets |
| EQ response | Solid line with a 1 px cleared halo, 0 dB at the middle row, ±12 dB over the plot: the sum of HPF, LOW, MID, HIGH and TILT as played (BASEs plus K3-K5 and the SHIFT layers), drawn from the analog shapes the filters are held to (within 0.21 dB of the digital EQ: never more than a pixel) |
| Band handles | A 3 x 3 box on the curve at each band's frequency, in a cleared 5 x 5: hollow, or **filled** for the band being edited, with a dotted line down from it |
| Band splits | The compressor's XOVER LO and XOVER HI as dashed vertical lines, so a shelf or bell can be placed in or across a compressor band |

![TONE with the targets' curve](manual/img/eq-targets.png)

- The value has no big font here; with the plot, the handle moving and the header value are the feedback. The touch view still shows it large if a knob is turned.
- Items: BLOCK, HPF, LOW FREQ, MID FREQ, MID Q, HIGH FREQ; with DETAIL, HPF SLOPE and the LOW, MID, HIGH GAIN and TILT BASEs. As built in M3:

![EQ, M3](ux/eq-plot.png)
![EQ off, M3](ux/eq-plot-off.png)

- TILT has no handle; its item leaves every handle hollow.
- The item's position (`4/11`) is in the plot's top-right corner, in a cleared box under the response.
- With the EQ switched off (BLOCK) the tag is outlined and the response is drawn dotted; the spectrum and target keep running.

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
- XOVER LO, XOVER HI, STEREO, SC HPF and BALANCE come after the band parameters and ignore BAND.
- **DETAIL off** (M7) lists BLOCK, BAND, CHAR, RATIO, ATTACK, RELEASE and STEREO: the choices. THRESHOLD, KNEE, MAKEUP, SOLO, MUTE, the crossovers, SC HPF and BALANCE's BASE come back with DETAIL on.
- **MAKEUP AUTO** (M7, the default, MAKEUP's bottom value): each band's makeup follows a 3 s average of its own gain reduction, so driving harder doesn't drop a band; the footer reads `= AVG GR`. The same on every character (the compressor rule holds).
- **BALANCE** (SHIFT + K6): COMP's drive tilted, ±12 dB, the low band less and the high band more for +, the mid band between.

## Controls

| Control | Turn | Click | Hold |
|---|---|---|---|
| **Left encoder** | Change page. **With SHIFT held: back to HOME** (one detent, either way) | Nothing | **SHIFT**, from the moment it goes down, for as long as it's held: each big knob moves its shift parameter. `SHIFT` shows in the header at once |
| **Right encoder** | Change the value. On HOME: change view | Next parameter (wraps) | Reset the parameter to its default (0.8 s). On DEBUG: clear the peaks |
| **Both encoders** | | | Nothing (no clicks or holds of either while both are down). There is no UPDATE: firmware uploads go through the Patch SM's RESET and BOOT buttons (FLASHING.md), so a performance can't fall into the bootloader |
| **Knobs K1-K8, minis** | Set their parameter directly, or the shift parameter with SHIFT held. **Touch view** (below), with the target | | |
| **FREEZE button / gate** | The glitch, **while held** (from the next GLITCH QUANT point; a tap plays one GRID) | | |
| **SYNC jack** | Clock in. The button only taps tempo when no clock is patched | | |

The left encoder's press is SHIFT and nothing else (the user, 2026-12-12: an encoder can be shift only if its press isn't needed for a menu function). Block on/off moved to each block page's first item (BLOCK), and HOME to SHIFT + a left turn. Safe boot still holds the left encoder at power-up, before the UI runs.

### The knob map

| Control | Turn | SHIFT + turn | Target |
|---|---|---|---|
| K1 | TYPE: the ten types, then RANDOM (wraps) | GRID | (glitch) |
| K2 | VARIATION: the type's one amount | DECAY to 100%, then PITCH down to -12 st | (glitch) |
| K3 | LOW shelf, centred on its BASE | HPF | Low band against the target |
| K4 | MID bell, centred | MID FREQ | Mid band |
| K5 | HIGH shelf, centred | TILT | High band; SHIFT: the broad slope |
| K6 | COMP drive, 0-36 dB | BALANCE | The target's mid-band gain reduction; SHIFT: high against low |
| K7 | SAT DRIVE, 0-48 dB | SAT MIX | none (colour) |
| K8 | WIDTH, 0-200%, centred | GLITCH FILTER (left LP, right HP, centred off) | The target's side/mid |
| Mini L | IN: silent under 2%, -48 to +12 dB, unity at 80% (IN TRIM's BASE adds) | | -18 dBFS RMS |
| Mini R | LIMIT drive, 0-30 dB | | The target's crest (PLR) |

**SHIFT never jumps.** While it's held, the knob's primary stays where it was and the knob moves the shift parameter by its travel (relative, from its BASE, a 1/256 deadband). On release the primary's BASE takes up the knob's move, so the primary carries on from the value it had (`core/shift.h`, run in the audio callback). CV always drives the primary. The minis have no shift and no CV.

**Encoder acceleration** (plan U11, 2026-12-30): on numbers with more than 100 steps, a detent within 30 ms of the last one the same way moves 4 steps, within 15 ms 10. The first detent, a slow one and a change of direction always move the smallest step, so fine edits are never jumpy. Lists and short ranges never accelerate. The figures are to be tuned on the module.

**Enum values wrap; numbers stop at their ends.** For example, BAND wraps from ALL back to LO, but CEILING stops at 0 dB.

### Touch view

![Touch view](ux/touch.png)

Turning a knob (by hand, not CV) shows its parameter over the whole screen for **1.2 seconds** after it stops:

| Element | Content |
|---|---|
| Header | Knob tag `K1` (inverse), the parameter name, and `+CV` if a cable is patched |
| Focus value | The resulting value, large |
| Small text | `KNOB 55%` / `NOW 42%`: the knob position, and the value after CV |
| Bottom bar | Filled to the knob position; a notch marks where the CV has taken it right now |

**As built in M3** (the M3 knob map: K1 IN TRIM, K6 COMP, K7 SAT DRIVE, K8 LIMIT, the left mini as `ML` TILT, the right mini as `MR` OUTPUT):

![Touch view, M3](ux/touch-knob.png)

The hardware can't tell the knob from the CV behind it (HARDWARE.md: the knob attenuates its jack, and there's no jack detect), so M3 shows the reading as `KNOB`, with no `+CV`, `NOW` or notch. Those wait for a way to tell a patched jack.

**As built in M6, on M7's knobs** (K1 TYPE as `n OF 10` from its BASE, K2 VARIATION with what it does for the playing type):

![](ux/touch-type.png) ![](ux/touch-variation.png)

**With a target (M7).** A knob with a target shows it on the right of the focus value and on the bar ([plans/MATCH.md](plans/MATCH.md), Touch view):

| Line | Shows |
|---|---|
| `TGT -1.5DB` | The target, in the parameter's units |
| `UP 3.0DB` / `DOWN 7.4DB` | Which way, and how far. Within tolerance (0.5 dB tone and LIMIT, 1 dB COMP / BALANCE / IN, 5% WIDTH) `MATCH`, inverse 6x8 |
| `MEASURING` | For 3 s of programme after the knob or the target changed. A target holds while its knob moves and 3 s after, so it never chases the hand |
| `BASE -6.5DB` | The knob's travel can't reach it: how far the BASE would have to move (MATCH does it) |
| Bar tick | A cap on row 26 with a halo where the knob would hit the target, the distance dithered; hollow while measuring; an arrowhead at the bar's end when it's past the travel |

SHIFT + K5 and SHIFT + K6 (TILT, BALANCE) show their targets on one line under `SHIFT`. The minis' views say `ML` IN and `MR` LIMIT.

![](manual/img/touch-low.png) ![](manual/img/touch-under-base.png) ![](manual/img/shift-touch.png)

KNOB POP (KNOBS page) chooses what a turned knob does:

- **TOUCH** (default): the touch view, then back to where you were. Turning or pressing an encoder ends it at once, so the encoders always work on the page you can see.
- **PAGE**: jump to the knob's page and item, and stay.
- **OFF**: nothing.

A move of 1% of the knob's travel counts as a touch, so ADC noise never fires it. A knob that keeps moving for more than 2 s without a 1 s pause (CV through the knob) stops triggering the touch view until it pauses. That's the KALI SMASH rule; the 1 s pause lets an LFO's slow turning points count as movement (`ui/touch.h`).

**Accepted limitation** (the user, 2026-12-07): the same rule applies to a hand, so a knob turned continuously for more than 2 s, with no 1 s pause, loses the touch view until it rests. Telling a long hand turn from CV by the movement's shape was judged too complicated for what it buys.

### MIDI learn

(M7 part 2, built; the jack not yet confirmed on the module.) Any parameter can be driven by a MIDI CC from the TRS MIDI jack:

1. MIDI page → LEARN → ON. Every header shows `LRN` while learn is waiting.
2. Touch the parameter: go to its page item and turn the right encoder one detent, or move its knob.
3. Send a CC from the controller. A notice confirms it (`CC23 CH1 > LOW`, the knob's own name where it has one) and LEARN goes back to OFF.

The footer says what is awaited: `TOUCH A SETTING`, then `SEND CC: LOW`. Page turns before step 2 are how you get to the setting, so they keep LEARN on; one after it cancels (`LEARN OFF`), as does LEARN → OFF. A knob touched with SHIFT held means its shift parameter; with BAND at ALL, the band shown is the one learnt. While a CC is awaited, CCs move nothing.

A parameter may have several CCs (64 in all), and one CC drives one parameter (learning it again moves it). A learnt CC keeps its channel and wins over the default map (`kDefaultCc` in `core/midi.h`: the knobs on CC 21-30, the rest from 31; frozen, add to the end only). CLEAR LEARN (three turns) empties the map. The map belongs to the rig, like CV routing: it is saved with the settings, never in a preset.

## Navigation

The page ring, turned with the left encoder (HOME is one turn from MATCH either way; M7, P5):

```
 ┌─> HOME ─ MATCH ─ CLOCK ─ TONE ─ COMP ─ SAT ─ LIMIT ─ PRESETS ─ CV ─ MIDI ─ KNOBS ─ SYSTEM ─┐
 └───────────────────────────────────────────────────────────────────────────────────────────────┘
```

The order follows a set, roughly: watch and match, shape the sound, load a preset (loading a target is part of playing), then the rig's pages at the far end. No GLITCH page: the glitch is on FREEZE and the knobs, GRID and GLITCH QUANT on CLOCK, DECAY's and GLITCH FILTER's BASEs on KNOBS. SHIFT + a left turn always returns to HOME.

### The tab strip

Turning the left encoder shows the ring in the header, so you can see where you are, what's either side and how many pages there are (the user, 2026-12-11: the tag alone gave no idea of any of that). It stays 1.5 s after the last detent.

![Tab strip](ux/tabs-comp.png)

- **Strip (rows 0-8):** the current page's tag inverse, centred, and two tags each side in 6x8, wrapping round the ring (`SYS` is to HOME's left). The side tags sit a row higher than the current one's text, so two dark rows part them from the rule. A page whose block is off has its tag outlined, as in its header. HOME and MATCH, which have no header tag, are `HOM` and `MAT` here; TONE is `TON`.
- **Rule (row 9):** a dot per page in the ring (pages not built yet are skipped; DEBUG is in it when it's on), a dash for the current page. The strip shows five tags; the rule shows them all.
- **HOME:** its meters start at row 8, so the strip takes only its top row, without the rule. **MATCH:** the strip covers its 4x6 header and the plot's top three rows.
- The right encoder, SHIFT or a touched knob ends it at once, so editing is never held up.
- At rest nothing changes: no static pixels are added (burn-in) and the edit screen stays as it was.
- The right encoder's position is already shown: in the footer on edit pages, and on TONE as `n/N` in the plot's top-right corner (under the response, which wins).
- Options compared before this one (a permanent `6/13` counter, a permanent rule, a full-screen page picker, an item scrollbar): `docs/plans/NAV.md`.

### Pages and their parameters (in right-click order)

Items in *italics* are listed only with SYSTEM → DETAIL on (M7, P3); the footer's `n/N` counts what's listed. DETAIL off leaves at most 9 items on any page.

| Page | Tag | Panel | Parameters |
|---|---|---|---|
| HOME | — | (meters) | — (right encoder: view METERS / BIG / MATCH) |
| MATCH | MAT | Target list | TARGET (NONE, the reference tracks), MATCH (3 turns, one back undoes), *TILT, RANGE, FALL* |
| CLOCK | CLK | Tempo; `JIT 0.3MS` when locked, else LOCKING / HOLD, or `INT TEMPO` + `TAP ON SYNC` with nothing patched; the last 12 edges scrolling 4 px a pulse (a stray a short tick). On DOWNBEAT: the bar's beats as the lock counts them, the one playing filled, `1` under the downbeat. On SOURCE: SYNC, MIDI and the internal tempo, an arrow by the one in use | *SOURCE (AUTO / SYNC / MIDI), PPQN (1, 2, 4, 8, 24), BAR LEN (1-16)*, CLK OUT (OFF, BAR, 1/2 ... 1/32, PULSE), *OUT DELAY (AUTO = the audio's latency, the default, the footer showing `= 4.2MS`; or 0-50 ms)*, INT BPM (40-300; taps set it), DOWNBEAT (each detent moves beat 1 by a beat; not saved, 0 at each new lock), GLT QUANT (OFF / GRID / BEAT / BAR), *GRID (SHIFT + K1's BASE)* |
| TONE | TON | (whole-screen plot: spectrum, target, targets' curve, response, handles, band splits) | BLOCK, HPF, *HPF SLOPE, LOW GAIN*, LOW FREQ, *MID GAIN*, MID FREQ, MID Q, *HIGH GAIN*, HIGH FREQ, *TILT* |
| COMP | CMP | GR and character per band, edited band underlined | BLOCK, BAND (LO/MD/HI/ALL), then for that band: CHARACTER (VCA/FET/OPTO), *THRESHOLD*, RATIO, *KNEE*, ATTACK, RELEASE, *MAKEUP (AUTO default), SOLO, MUTE*; then *XOVER LO, XOVER HI*, STEREO, *SC HPF, BALANCE* |
| SAT | SAT | Transfer curve: the TYPE's curve at the DRIVE playing now (BASE plus K7), input across, output up | BLOCK, TYPE, *DRIVE base*, MIX, *OUTPUT* |
| LIMIT | LIM | GR history (5 s, newest at the right, 0-12 dB as COMP's bars; short peaks held so none fall between frames) | BLOCK, *CEILING, LIMIT base*, LOOKAHEAD, RELEASE, REL MODE, *TRUE PEAK* |
| PRESETS | PRE | Slot list | SLOT (F1-F8, U1-U16), TAKE (ALL / SOUND / TARGET), LOAD (3 turns), SAVE (3 turns) |
| CV | CV | Six output bars about 0 V, the edited out underlined | OUT (1-6, a selector like COMP's BAND), that out's SOURCE, POLARITY, OFFSET, then CLOCK R (M7 part 2; Clock L stays CLOCK's CLK OUT) |
| MIDI | MID | The last three messages, newest first (`CC21 1 101`); the bottom line is MIDI clock's tempo while it arrives. On CLEAR LEARN how many CCs are learnt, on PRG CHANGE what the numbers load | CHANNEL (1-16, OMNI), LEARN, CLEAR LEARN (3 turns), PRG CHANGE (1-8 F1-F8, 9-24 U1-U16, at once) |
| KNOBS | KNB | Knob positions: a bar per knob (the centred ones from the centre), the edited knob's number inverted | Each knob's BASE in panel order, named by the knob (`K7 SAT DRIVE`): K1 TYPE and K2 VARIATION, *K3-K8 and the minis' (the mastering BASEs: MATCH's)*; *COMP and WIDTH*, which have no other page, KNOB POP, DECAY (SHIFT + K2's BASE), GLT FILTER (SHIFT + K8's) |
| SYSTEM | SYS | CPU now / peak | BYPASS, DETAIL, *IN TRIM (an offset under mini L), OUTPUT (0 dB; no knob since M7)*, GATE (input gate threshold, OFF / -89.9 to -40 dBFS, default -70), BRIGHTNESS, SAVER, BOOT (LAST / a preset / INIT), *DEBUG PAGE*, INIT ALL (3 turns), version |

The four block switches are items named `BLOCK` (OFF / ON), first on their page: the ParamDefs' names were EQ, COMP, SAT and LIMIT, and LIMIT then read the same as the limiter's drive below it.

![SAT](ux/sat.png)
![LIMIT](ux/limit.png)

As built in M3 (TAPE, TRANSFORMER and TUBE at 12 dB; LIMIT's history):

![SAT TAPE](ux/sat-tape.png)
![SAT TRANSFORMER](ux/sat-xfmr.png)
![SAT TUBE](ux/sat-tube.png)
![LIMIT history](ux/limit-hist.png)
![CLOCK](ux/clock.png)
![CV](ux/cvout.png)
![KNOBS, ten knobs](ux/knobs.png)

The GLITCH page and its panels (M6) are retired in M7: the glitch is held on FREEZE and shaped on K1, K2 and their shifts ([plans/TARGETS.md](plans/TARGETS.md), The glitch, held).

### Blocks on and off

TONE, COMP, SAT and LIMIT each start with **BLOCK** (OFF / ON), which switches the block with a 10 ms crossfade (M7: an item, reached with a right click and a turn, so a stray press can't drop a block mid-set; it was the left click). When a block is off:

- Its tag is outlined instead of filled, here and in the tab strip.
- Its panel shows `OFF` (on TONE, the response is drawn dotted instead).
- Its values stay editable, so you can set it up before bringing it in.

![SAT off](ux/sat-off.png)
![EQ off](ux/eq-off.png)

The glitch has no switch: it is silent until FREEZE. **BYPASS** (all of Pollen) is a SYSTEM setting, as decided. It's also shown on HOME so it can't be missed.

## Presets and the saved state

### Presets

| Kind | Slots | What they are |
|---|---|---|
| **Factory** | `F1`-`F8` | Whole-mix starting points, built into the firmware and read-only. Candidates (drafts now; names and settings are tuned by ear at the very end, in M9, after the hardware optimisations): **CLEAN** (a light VCA, the limiter only catching), **GLUE** (VCA 2:1, slow attack, all bands), **PUNCH** (FET, slower attack so transients come through, fast release), **WARM** (OPTO, tube colour, tape saturation), **BRIGHT** (a high shelf, FET on the high band), **LOUD** (more compression, limiter driven), **SPLIT** (OPTO low, VCA mid, FET high), **LIVE** (GLUE set up for playing; it had auto-glitch CHANCE, retired in M7, so M9 gives it a new character). Each gets the target of the reference it is tuned on (M9); until then they carry none |
| **User** | `U1`-`U16` | Your own, in QSPI (D6). A used slot is labelled by the preset it started from with a `+` (`U2 GLUE+`), or `USER` if it started from INIT; an empty one shows `-`. Typed names are not in v1.0 |

**What a preset holds:** the sound and its **target** (M7, P2). The sound: glitch settings, EQ, every COMP band (character and all six settings, SOLO and MUTE), crossovers, STEREO, SC HPF, BALANCE, SAT, WIDTH, LIMIT, each block's on/off, and the knobs' BASE values. The target: a reference's spectrum, loudness, PLR, side/mid and each band's average gain reduction (`core/target.h`, 37 pairs after the parameters). **Not** in a preset: SYSTEM settings (IN TRIM and OUTPUT among them), CLOCK setup, CV output routing, KNOB POP and MATCH's display settings. Those belong to the rig, not the sound, so loading a preset never breaks a patch. The reference slots R1-R4 are retired: picking a target on MATCH replaces the current one, and SAVE keeps it with the sound.

**Knobs:** a knob works from its parameter's BASE, which is what a preset stores. With the centred knobs (K3-K5, K8) in the middle and the rest fully left you hear exactly what was saved; a turned knob pushes the loaded preset just as it pushed the last one. So nothing jumps or needs picking up when a preset loads.

**PRESETS page:**

![Load](ux/preset-load.png)
![Save](ux/preset-save.png)

- **SLOT** browses: the big value is the slot's name, the panel lists the slots around it, and nothing changes yet.
- **TAKE** (M7): what LOAD brings, `ALL` (sound and target), `SOUND` (your target stays) or `TARGET` (another preset's target with your sound as it is). TARGET on a slot with none: `NO TARGET IN F3`.

![TAKE](manual/img/preset-take.png)
- **LOAD** takes three turns, `-` `>` `>>` `GO`. On `GO` the whole preset goes over as one command between blocks: continuous settings glide over 10 ms, switched ones (character, saturation type) crossfade. Notice `F3 PUNCH LOADED`.
- **SAVE** takes three turns into the selected **user** slot, sound and target, overwriting it; the small text says where (`ONE MORE TURN: U3`). With a factory slot selected, SAVE shows `USER SLOTS ONLY` and does nothing. Notice `U3 SAVED`.
- The loaded preset's name is on HOME's top row, with `*` once anything a preset holds has been changed since it was loaded or saved.

### The saved state, and power-up

Everything is saved as you go: **3 s after the last edit**, the whole state goes to the current-settings ring in QSPI (see ARCHITECTURE.md). That covers every parameter, the target, which preset is loaded and whether it's been edited, the page you were on and the HOME view.

![Splash](ux/splash.gif)

At power-up:

1. The newest valid record in the ring is loaded while the output is held silent (BOOT = LAST, the default). The audio fades in over about 100 ms once the engine has its settings, so there's no thump or burst of default sound.
2. The splash plays for 3.6 s (`ui/splash.h`, design in [plans/SPLASH.md](plans/SPLASH.md)): a flower grows out of moving grass, a gust blows its pollen into `POLLEN`, and the version types on beside it. Then the page you left. The sound isn't held up by it, and any encoder turn or press ends it at once (the turn or press itself is dropped).
3. **SYSTEM → BOOT** can instead start from a chosen preset (sound and target from the preset, rig settings from the last state) or from INIT (no target).
4. If the newest record is damaged (a cut mid-write), the one before it is used; if none is valid, defaults, with the notice `SETTINGS RESET`.
5. **Safe boot:** hold the left encoder while powering up to start from defaults whatever BOOT says. The splash runs on until it's let go, then the notice `SAFE BOOT`. Nothing is erased: the saved state is only overwritten by the next edit.
6. If BOOT names an empty user slot, the last state is used, with the notice `BOOT SLOT EMPTY`.

## Feedback and states

| State | Shown as | Where |
|---|---|---|
| Glitch playing | HOME right box filled with type and count; 4 x 4 marker in every header | All pages |
| Beat | Beat pips | All pages but MATCH |
| Clock: none / locking / locked / hold | Pips moving on the internal tempo, `INT` / outlined pips / filled pip moving, `BPM` / pips stop with the last tempo, `HLD`, and a `CLOCK STOPPED` notice once | HOME, CLOCK page |
| Bypass | HOME right box `BYP` | HOME |
| SHIFT held | `SHIFT` outlined in the header (over the preset's name on HOME) | All pages |
| Knob targets | Touch view: `TGT`, `UP` / `DOWN`, `MATCH`, `MEASURING`, the bar's tick; HOME's MATCH view; TONE's targets' curve | Touch view, HOME, TONE |
| Block off | Outlined tag, `OFF` in panel | Its page |
| CV patched on a knob | `+CV` in the touch view | Touch view |
| Clip (input or output) | That pair of HOME's meter columns (IN or OUT) fills to the 0 dBFS tick and holds 1 s | HOME |
| CPU overload step | Notice: `CPU: TRUE PEAK OFF` | Any (notice) |
| Saved / loaded / taken / matched | Notice for 1.5 s | Any |
| Loaded preset, edited since | Name on HOME's top row, `*` when edited | HOME |
| Power-up | The splash, 3.6 s (any encoder skips it); a notice after it for safe boot, an empty BOOT slot or damaged settings | Power-up |

### Notices and confirmations

![Notice](ux/message.png)

- **Notices** are a centred inverse box over the current screen for 1.5 s: `TARGET TAKEN`, `MATCHED`, `U3 SAVED`, `NO CLOCK`. Notices only report; they never ask a question.
- **Confirmations** are the three-turn pattern, in the focus value. The small text says what the last turn will do.

## Live-use details

- **Glanceability:** in a set, HOME (BIG or MATCH) and the touch view are the screens read from a distance. Both use the 11x18 font for the one thing that matters.
- **Screen saver and burn-in:**
  - After SAVER minutes with no encoder or knob activity (default 10), the page gives way to the screen saver at a third of the brightness: a slow pan along a field of grass like the splash's, a daisy now and then, a far bank of grass at half the speed, and petals tumbling across the sky on the wind; every 26 s the breeze swells and leans the grass over (Liam, 2026-12-18; `ui/saver.h`, [plans/SAVER.md](plans/SAVER.md)). Nothing on it stands still. 10 frames a second, as an idle page.
  - Any encoder turn or press wakes it at once, and that touch does nothing else (no page turn, no edit). A knob turned by hand wakes it too and shows its touch view, since the knob has already moved the sound. Notices still show over it. FREEZE, CV and the clock don't wake it.
  - HOME shifts its whole layout by 1 px every 5 minutes (a 2 x 2 px cycle: right, down, back). What shifts off the right or bottom edge is a pixel of the pips' margin and the meters' feet; the glitch box keeps its edges on the screen.
  - Labels are the main burn-in risk, since meters move.
- **Frame rate:** pages with a live spectrum (MATCH, TONE), the touch view, the tab strip and the second after an encoder moves get 30 frames a second; everything else (HOME's MATCH view among them) idles at 10, since each frame's I2C traffic reaches the audio input (fix list F3).
- **Brightness:** SYSTEM → BRIGHTNESS sets the SSD1306 contrast. Dark stages want it low.
- **Latency of the screen:** meters and the touch view update at 30 frames a second. The scope trails the audio by about 50 ms, which is fine for a balance display.
- **Nothing hides behind a timeout except overlays.** Pages stay where you leave them. Only the touch view (1.2 s), notices (1.5 s) and the tab strip (1.5 s) time out.

## Text and abbreviations

| Kind | Style | Examples |
|---|---|---|
| Page tags (≤ 3) | 6x8, inverse | `CLK` `TON` `CMP` `SAT` `LIM` `PRE` `CV` `MID` `KNB` `SYS` (tab strip: `HOM` `MAT`) |
| Parameter names (≤ 10) | 6x8 | `LOW GAIN` `THRESH` `LOOKAHEAD` `GLT FILTER` `BLOCK` |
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
