# The pages

Every page, in ring order. Each entry shows the page, says what it's for, and lists its items in the order **VALUE click** steps through them, with their range and default as the screen shows them. A knob tag such as **K7** means a knob adds to that item ([Knobs](04-playing.md#knobs)).

Pages whose settings are part of the sound (GLITCH, EQ, COMP, SAT, LIMIT) are saved in presets; the others belong to your rig and stay put when you load a preset ([Presets](08-presets.md)).

## HOME

The set at a glance. No tag; **VALUE turn** changes the view.

![HOME, METERS view](img/home.png)
*METERS: tempo, grid and preset on top; gain reduction for the LO, MD and HI bands and the limiter (LM); IN and OUT levels; the glitch box.*

- **Top row.** The tempo, and where it comes from: `BPM` from a clock on **SYNC**, `INT` from the internal tempo, `HLD` when the clock has stopped and Pollen holds its last tempo. Then the glitch `GRID`, then the loaded preset, with `*` once you've changed anything since loading or saving it. The beat pips are at the right.
- **Gain reduction.** A bar and a figure for each compressor band and the limiter, 0 to 12 dB.
- **Levels.** IN (after **K1 IN TRIM**, so you see its effect) and OUT, left and right, from -36 to 0 dBFS. A clip fills that pair of columns for a second.
- **The glitch box.** Outlined with `--` when idle; filled with the type and repeat count while a glitch plays; outlined with `WAIT` and a filling bar while a press waits for its grid line; filled with `BYP` when Pollen is bypassed.

![HOME while a glitch plays](img/home-glitch.png)
*A ROLL playing, third repeat.*

The other two views:

![HOME, BIG view](img/home-big.png)
*BIG: the tempo and the glitch in the large font, readable from across a stage.*

![HOME, SCOPE view](img/home-scope.png)
*SCOPE: the band differences from the reference and the live spectrum at half height.*

## SCOPE

Your mix's spectrum against a reference, from 20 Hz to 20 kHz. No tag; it uses the whole screen.

![SCOPE, overlay](img/scope-overlay.png)
*OVERLAY: the reference as a dotted area, the live spectrum as a line. The header gives the slot, the view and the difference in each compressor band.*

- **The header** shows the reference slot, the view, and how far each compressor band is from the reference in dB (`L+1.4 M-1.0 H-1.7`), which points straight at what to move.
- **Editing.** **VALUE turn** or **VALUE click** puts an edit line in the header for 2 seconds (`>TILT 4.5DB/OCT  5/11`), while the plot keeps running. The first click only shows the line; after that, clicks move to the next item.
- **VALUE hold** freezes the plot (`FROZEN`), and again lets it run. It doesn't reset the item here.

![SCOPE, edit line](img/scope-edit.png)
*The edit line, with its rule underneath while you edit.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `VIEW` | OVERLAY / DIFF / AVG | OVERLAY | OVERLAY: live over reference. DIFF: live minus reference around a centre line, so flat means matched. AVG: the long-term average in place of the live trace |
| `SLOT` | R1 / R2 / R3 / R4 | R1 | Which of the four reference slots to compare against (and to capture into) |
| `FROM` | AVG / FLAT / WARM / BRIGHT / CLEAR | AVG | What CAPTURE puts in the slot: the long-term average of SOURCE, a plain preset curve, or nothing (CLEAR empties it) |
| `CAPTURE` | three turns: FROM → SLOT | | Stores FROM in SLOT. Kept through power cycles |
| `SOURCE` | OUT / IN | OUT | What the scope listens to: Pollen's output, or its input before the chain (to capture a reference track) |
| `AVG TIME` | 3 … 10 s | 5 | How long the average runs over |
| `TILT` | 0 … 4.5 dB/oct | 4.5 | Slope added to the display so a balanced mix looks roughly flat. Applies to the reference too |
| `RANGE` | 24 … 48 dB | 36 | How many dB the plot's height covers |
| `CHANNEL` | MONO / L / R / SIDE | MONO | MONO is L+R. SIDE against a reference shows the width drifting |
| `NORMALISE` | OFF / ON | ON | Level-matches the reference to the live signal over 100 Hz-5 kHz, so you compare shape, not loudness |
| `FALL` | 5 … 60 dB/s | 20 | How fast the trace falls back, like a meter |

See [In a set](10-in-a-set.md#match-a-reference) for capturing and matching a reference.

## GLITCH

Beat-synced repeats, triggered by **FREEZE**. Tag `GLT`. [Glitch](07-glitch.md) explains how it works; this is the list.

![GLITCH, TYPE](img/glt-roll.png)
*TYPE at ROLL. The panel draws the type's shape: here, repeats halving.*

**PAGE click** switches the glitch block on or off.

| Item | Range | Default | What it does |
|---|---|---|---|
| `TYPE` **K1** | REPEAT … RANDOM | REPEAT | The glitch type (the ten are in [Glitch](07-glitch.md#the-ten-types)), then RANDOM: a type picked for each glitch. **K1** scans on from here, wrapping round |
| `GRID` | 1/64 … 1 BAR, with T and D | 1/16 | The repeat length. T is triplet, D dotted; 1 BAR follows `BAR LEN` on CLOCK |
| `LENGTH` | 1/16 … 4 BAR | 1 BEAT | How long a 1 SHOT or a CHANCE glitch lasts |
| `TRIGGER` | MOMENT / 1 SHOT | MOMENT | MOMENT: repeats while **FREEZE** is held or its gate is high. 1 SHOT: each press plays one LENGTH |
| `QUANTISE` | OFF / GRID / BEAT / BAR | GRID | Where a press waits until it starts. OFF starts at once |
| `MIX MODE` | INSERT / MIX / GATE | INSERT | INSERT replaces the music; MIX plays the repeats on top; GATE leaves silence between hits |
| `SMOOTH` | 0.5 … 10 ms | 2.0 | Crossfade at every splice. At the short end the click becomes part of the sound |
| `DECAY` **K5** | 0 … 100 % (K5 then PITCH to −12 st) | 0 | Each repeat quieter than the last. **K5**'s first half takes DECAY to 100%; its second half then drops the pitch to -12 semitones |
| `FILTER` | OFF / LP / HP | OFF | A filter that sweeps further with each repeat |
| `FILTER AMT` | 0 … 100 % | 50 | How far the filter moves each repeat |
| `CRUSH` | 0 … 100 % | 0 | Bit and sample-rate reduction on every type's repeats |
| `RANDOM` | 0 … 100 % | 0 | The chance a glitch picks a random type instead of TYPE |
| `CHANCE` **K2** | 0 … 100 % | 0 | Automatic glitches: the chance one starts, rolled once per LENGTH |
| `VARIATION` **K4** | 0 … 100 % | 0 | Each type's own amount: how fast a ROLL speeds up, how far a SKIP jumps |

## CLOCK

Where the tempo comes from, and what goes out of **CLOCK OUT**. Tag `CLK`. [Clock](06-clock.md) explains locking, taps and HOLD.

![CLOCK, PPQN](img/clock.png)
*The panel shows the tempo, the timing jitter of the incoming clock (`JIT 0.3MS`), and the last 12 pulses scrolling past.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `SOURCE` *(from v0.5)* | AUTO / SYNC / MIDI | AUTO | AUTO uses MIDI clock while it arrives, else **SYNC**, else the internal tempo |
| `PPQN` | 1 / 2 / 4 / 8 / 24 | 4 | Pulses per quarter note of the clock on **SYNC** |
| `BAR LEN` | 1 … 16 | 4 | Beats in a bar: the pips, ROLL's bar, GRID and LENGTH's 1 BAR, CLK OUT's BAR |
| `CLK OUT` | OFF … PULSE | 1/4 | What **CLOCK OUT** sends: OFF, one pulse a BAR, a note division from 1/2 to 1/32, or PULSE (the incoming pulses, re-timed) |
| `OUT DELAY` | AUTO … 50 ms | AUTO | Delays **CLOCK OUT** to line up with the audio. AUTO follows Pollen's own delay, shown in the footer |
| `INT BPM` | 40.0 … 300.0 BPM | 120.0 | The tempo with no clock patched. Taps on **SYNC** set it too |
| `DOWNBEAT` | -15 … +15 beats | 0 (not saved) | Each detent moves beat 1 by one beat, to line the bar up with your sequencer. Back to 0 at each new lock |

## EQ

Tone shaping, drawn over the music it shapes. Tag `EQ`.

![EQ](img/eq-scope.png)
*LOW GAIN selected: the response curve over the output spectrum, its handle filled. The dashed lines are the compressor's band splits, the dashed curve the reference target.*

- **The response** is the solid line, 0 dB across the middle, ±12 dB top to bottom. Each band has a handle; the one you're editing is filled.
- **The spectrum** behind it is the output, as on SCOPE, so you see the EQ's effect in it. The **target** (dashed) is the reference in SCOPE's current slot.
- **The band splits** are the compressor's crossovers, so you can place a shelf or a bell within or across a compressor band.
- The value sits in the header (`+3.5`), and the item's position (`3/10`) in the plot's top right.
- **PAGE click** switches the EQ on or off. Off, the curve is dotted; the spectrum keeps running.

| Item | Range | Default | What it does |
|---|---|---|---|
| `HPF` | OFF … 150 Hz | OFF | High-pass filter, to clear sub rumble before the compressor |
| `HPF SLOPE` | 12DB / 24DB | 12DB | How steep the high-pass is, per octave |
| `LOW GAIN` | -12 … +12 dB | 0 | Low shelf boost or cut |
| `LOW FREQ` | 30 … 299 Hz | 100 | Low shelf frequency |
| `BELL GAIN` | -12 … +12 dB | 0 | Bell boost or cut |
| `BELL FREQ` | 100 … 7.9K Hz | 1.0K | Bell centre frequency |
| `BELL Q` | 0.30 … 3.98 | 0.71 | Bell width: low is broad, high is narrow |
| `HIGH GAIN` | -12 … +12 dB | 0 | High shelf boost or cut ("air") |
| `HIGH FREQ` | 2.0K … 16K Hz | 7.9K | High shelf frequency |
| `TILT` **ML** | -12 … +12 dB | 0 | Tilts the whole spectrum around 800 Hz. The left small knob adds to it, flat in the middle |

The shelves and bell are shaped like their analog counterparts all the way to 20 kHz, without the cramping a plain digital EQ shows near the top.

## COMP

Three bands of compression, each with its own character. Tag `CMP`.

![COMP](img/comp.png)
*The mid band's threshold. The panel shows each band's gain reduction (hanging from the top), its character underneath, and a line under the band being edited.*

COMP splits the sound at `XOVER LO` and `XOVER HI` into low, mid and high bands and compresses each on its own. With every band at unity they add back up flat. Each band has the same settings; its character changes only how it behaves, never what the settings mean:

| Character | Behaves like | Use it for |
|---|---|---|
| `VCA` | A clean bus compressor: an RMS detector, so transients pass and the gain barely ripples | Glue |
| `FET` | A fast peak compressor: grabs transients, lets go faster after a short burst than a long one, adds odd harmonics when pushed | Punch and bite |
| `OPTO` | A light-cell levelling amp: grabs deep peaks quickly, lets go in two stages, remembers long compression, a little tube warmth | Smooth levelling |

**BAND** comes first: `LO`, `MD`, `HI` or `ALL`. The next nine items edit the chosen band, and the header names it (`MD THRESH`). Changing BAND keeps you on the same item, so comparing three thresholds is click, turn, turn. **ALL** moves every band by the same number of steps, so their differences stay; the big value is the mid band's, and the footer shows the other two.

![COMP, all bands](img/comp-all.png)
*BAND at ALL on ATTACK: the mid band is large, the low and high bands in the footer.*

**PAGE click** switches COMP on or off.

| Item | Range | Default | What it does |
|---|---|---|---|
| `BAND` | LO / MD / HI / ALL, for CHAR … MUTE | MD | Which band the next nine items edit |
| `CHAR` (per band) | VCA / FET / OPTO | VCA | The band's character (above). Switching crossfades |
| `THRESH` (per band) | -48 … 0 dB | -12 | Level where the band starts to compress |
| `RATIO` (per band) | 1:1 … INF | 4:1 | How hard it compresses above THRESH. INF is a limiter |
| `KNEE` (per band) | 0 … 24 dB | 6 | Width of the soft corner around THRESH |
| `ATTACK` (per band) | 0.1 … 100 ms | 10 | How fast gain reduction comes in |
| `RELEASE` (per band) | 10 … 2985 ms | 150 | How fast it lets go |
| `MAKEUP` (per band) | -12 … +24 dB | 0 | Gain after the band, to bring its level back |
| `SOLO` (per band) | OFF / ON | OFF | Hear only the soloed band(s), to set up a crossover |
| `MUTE` (per band) | OFF / ON | OFF | Silence the band |
| `XOVER LO` | 60 … 501 Hz | 119 | Split between the low and mid bands |
| `XOVER HI` | 1.0K … 10K Hz | 2.5K | Split between the mid and high bands |
| `STEREO` | LINK / M/S | LINK | LINK: one gain for both sides, so the image holds. M/S: the middle and the sides compressed apart |
| `SC HPF` | OFF … 200 Hz | OFF | High-pass on the low band's detector, so the kick doesn't pump everything |
| `BALANCE` | -12 … +12 dB | 0 | *(from v0.5)* **SHIFT + K6**: tilts COMP's drive, + into the high band harder and the low band less |

**K6 COMP** drives all three bands into their thresholds at once, up to 36 dB: the one-knob control. Its BASE is on KNOBS.

## SAT

Saturation, oversampled four times so it stays clean at the top. Tag `SAT`.

![SAT, TAPE](img/sat-tape.png)
*TAPE at 12 dB of drive. The panel draws the curve at the drive playing now (BASE plus K7): input across, output up.*

| Type | Sound |
|---|---|
| `TAPE` | Soft and symmetric, with tape's pre-emphasis so the top saturates first, and a little head bump at 70 Hz |
| `XFORMER` | A transformer: saturates more in the lows and adds even harmonics |
| `TUBE` | Asymmetric, with a bias that shifts with the music |

**PAGE click** switches SAT on or off.

| Item | Range | Default | What it does |
|---|---|---|---|
| `TYPE` | TAPE / XFORMER / TUBE | TAPE | The curve (above). Switching crossfades |
| `DRIVE` **K7** | 0 … 48 dB | 0 | Gain into the curve. Up to about 24 dB it rounds peaks; beyond, quiet material saturates too, up to a near-square wave |
| `MIX` | 0 … 100 % | 100 | Parallel blend with the dry signal (time-aligned, so it doesn't comb) |
| `OUTPUT` | -12 … +12 dB | 0 | Level after the stage |

## LIMIT

A lookahead limiter that holds peaks under the ceiling. Tag `LIM`.

![LIMIT](img/limit-hist.png)
*The panel shows the last 5 seconds of gain reduction, newest at the right.*

The limiter holds peaks at `CEILING`, then lifts the result so the ceiling lands on 0 dBFS. Lowering CEILING limits harder at the same output level; **OUTPUT** (the right small knob) sets the level that leaves Pollen. Switching LIMIT off drops the level by the ceiling.

**PAGE click** switches LIMIT on or off.

| Item | Range | Default | What it does |
|---|---|---|---|
| `CEILING` | -12 … 0 dB | -0.3 | Where peaks are held, before the lift to 0 dBFS |
| `LIMIT` **K8** | 0 … 30 dB | 0 | Drive into the limiter: louder, then crushed. **K8** adds to it |
| `LOOKAHEAD` | 1.0 … 5.0 ms | 2.0 | How far ahead it looks. Longer is cleaner and later. Changing it fades the output out and back |
| `RELEASE` | 10 … 1000 ms | 79 | How fast it lets go. With REL MODE AUTO, the fast part |
| `REL MODE` | FIXED / AUTO | AUTO | AUTO lets go slower after sustained limiting |
| `TRUE PEAK` | OFF / 2X / 4X | 4X | Oversampled peak detection: 4X keeps even the peaks between samples within 0.1 dB of the ceiling |


## CV

*(From v0.5.)* Routes the six CV outs and the two clock outs. Tag `CV`. Until then the outs are fixed: see [CV and MIDI](09-cv-midi.md).

![CV page, planned](img/cv-out.png)
*The planned page: OUT first, then that out's settings; the panel's bars show all six outs.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `OUT` | 1-6, CL, CR | 1 | Which out the next items edit |
| `SOURCE` | OFF, GR LO/MD/HI/LIM, DIFF L/M/H, ENV, RANDOM, IN/OUT LVL, BEAT, BAR | | What it sends. The clock outs choose from CLOCK, GLITCH, BEAT and BAR |
| `POLARITY` | + / − / ± | | Positive, negative or both ways |
| `OFFSET` | −5 … +5 V | 0 | Added voltage |

## KNOBS

Every knob's BASE in one place, and what a turned knob does. Tag `KNB`.

![KNOBS](img/knobs.png)
*K7's BASE. The panel has a bar per knob, numbered 1-8, L and R; the edited one is underlined.*

The first ten items are the knobs' BASE values, in panel order and named by the knob (`K7 SAT DRIVE`): the same values as on each block's page, gathered together. Two of them live only here:

| Item | Range | Default | What it does |
|---|---|---|---|
| `K1 … K8, ML, MR` | each knob's BASE | | Edit each knob's starting point. See [Knobs](04-playing.md#knobs) |
| `COMP` **K6** | 0 … 36 dB | 0 | Drive into all three compressor bands |
| `WIDTH` **K8** | 0 … 200 % | 100 | *(from v0.5)* The side signal's level before the limiter: 0% mono, 200% wide. The knob is centred on it |
| `OUTPUT` | -60 … 0 dB | 0 | The output level. *(from v0.5)* No longer on a knob: the limiter's ceiling is made up to 0 dBFS, so nothing after it needs cutting. Saved with the rig, not in presets |
| `KNOB POP` | TOUCH / PAGE / OFF | TOUCH | What a turned knob shows: the touch view, a jump to its page, or nothing |
| `GLT FILTER` | -100 … 100 % | 0 | *(from v0.5)* **SHIFT** + **K8**: the glitch's filter on its repeats. Left of centre a low-pass closing each repeat, right a high-pass opening, centred off |

## MIDI

*(From v0.5.)* MIDI over the Kali's TRS jack: CC control, learn and program change. Tag `MID`. See [CV and MIDI](09-cv-midi.md#midi).

![MIDI page, planned](img/midi.png)
*The planned page: the panel shows the last messages received.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `CHANNEL` | 1-16 / OMNI | 1 | The channel Pollen listens on |
| `LEARN` | OFF / ON | OFF | Learn a CC for a setting: turn it on, touch the setting, send the CC |
| `CLEAR LEARN` | three turns | | Forget every learned CC |
| `PROG CHANGE` | OFF / ON | ON | Program changes load presets: 1-8 the factory ones, 9-24 your own |

## PRESETS

Load and save the sound. Tag `PRE`. [Presets](08-presets.md) explains what a preset holds.

![PRESETS, LOAD](img/preset-load.png)
*SLOT at F3; the panel lists the slots around it.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `SLOT` | F1-F8 factory, U1-U16 user | | Browse the slots. Nothing changes yet |
| `LOAD` | three turns | | Loads SLOT: settings glide over 10 ms, switches crossfade |
| `SAVE` | three turns, user slots only | | Saves the sound into SLOT, overwriting it. On a factory slot it says `USER SLOTS ONLY` |

## SYSTEM

Settings for the whole module. Tag `SYS`.

![SYSTEM](img/system.png)
*BRIGHTNESS. The panel shows the audio CPU now and at its peak, and the scope's.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `BYPASS` | OFF / ON | OFF | All of Pollen off: the output is the input, a few milliseconds later. HOME shows `BYP` |
| `IN TRIM` **K1** | -24 … +24 dB | 0 | Input level. **K1** adds up to 24 dB to it |
| `GATE` | OFF … -40 dB | -70 | Input gate: below this level the input is silenced, so the knobs' gain doesn't lift the noise floor with nothing playing |
| `BRIGHTNESS` | 1 … 16 | 8 | Screen brightness |
| `SAVER` | OFF … 60 min | 10 | *(From v0.5.)* Minutes without a touch before the screen dims to a third |
| `BOOT` | LAST … U16 | LAST | What power-up starts from: LAST (as you left it), INIT (defaults) or a preset. See [Power-up](08-presets.md#power-up) |
| `DEBUG PAGE` | OFF / ON | OFF | Adds the DEBUG page to the ring |
| `INIT ALL` | three turns | | Resets every setting to its default. Presets and reference slots are kept |
| `VERSION` | read only | | The firmware version |

> [!WARNING]
> `INIT ALL` resets every setting, including the rig's: clock, scope and knob settings. Save the sound into a user slot first if you want it back.

## DEBUG

How hard the processor is working, per stage. Tag `DBG`. In the ring only with SYSTEM → `DEBUG PAGE` on.

![DEBUG](img/debug.png)
*The audio CPU now and at its peak, each stage's share, the screen's frame time and the overload level.*

**VALUE hold** clears the peaks. If the processor runs hot for long, Pollen turns `TRUE PEAK` off for the session rather than let the audio break up, and says so (`CPU: TRUE PEAK OFF`). Setting TRUE PEAK again turns it back on.
