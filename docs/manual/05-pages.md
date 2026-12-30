# The pages

Every page, in ring order. Each entry shows the page, says what it's for, and lists its items in the order **VALUE click** steps through them, with their range and default as the screen shows them.

- A knob tag such as **K7** means a knob adds to that item ([Knobs](04-playing.md#knobs)); **SHIFT + K5** means the knob moves it while you hold **PAGE** ([SHIFT](04-playing.md#shift)).
- An item marked *(DETAIL)* is listed only with SYSTEM → `DETAIL` on. With DETAIL off, the default, each page lists what you'd choose live: characters, attack and release, types, frequencies. The trims (thresholds, gains, ceilings, the knobs' BASEs) are the knobs' and MATCH's job. Nothing is lost: a hidden item keeps its value, and presets keep everything.

Pages whose settings are part of the sound (TONE, COMP, SAT, LIMIT) are saved in presets; the others belong to your rig and stay put when you load a preset ([Presets](08-presets.md)). The glitch has no page: it is played on **FREEZE** and shaped on the knobs ([Glitch](07-glitch.md)).

## HOME

The set at a glance. No tag; **VALUE turn** changes the view.

![HOME, METERS view](img/home.png)
*METERS: tempo, grid and preset on top; gain reduction for the LO, MD and HI bands and the limiter (LM); IN and OUT levels; the glitch box.*

- **Top row.** The tempo, and where it comes from: `BPM` from a clock on **SYNC**, `INT` from the internal tempo, `HLD` when the clock has stopped and Pollen holds its last tempo. Then the glitch `GRID`, then the loaded preset, with `*` once you've changed anything since loading or saving it. While you hold **PAGE**, `SHIFT` takes the preset's place. The beat pips are at the right.
- **Gain reduction.** A bar and a figure for each compressor band and the limiter, 0 to 12 dB.
- **Levels.** IN (after **IN**, so you see its effect) and OUT, left and right, from -36 to 0 dBFS. A clip fills that pair of columns for a second.
- **The glitch box.** Outlined with `--` when idle; filled with the type and repeat count while a glitch plays; outlined with `WAIT` and a filling bar while a press waits for its start; filled with `BYP` when Pollen is bypassed.

![HOME while a glitch plays](img/home-glitch.png)
*A ROLL playing, third repeat.*

The other two views:

![HOME, BIG view](img/home-big.png)
*BIG: the tempo and the glitch in the large font, readable from across a stage.*

![HOME, MATCH view](img/home-match.png)
*MATCH: how far each knob is from its target. The tone on the left (LOW, MID, HIGH, TILT), the dynamics and width on the right (COMP, BALANCE, LIMIT, WIDTH). Each bar is centred on where the knob sits, the tick is where the target is, the figure how far. `OK` when it's there, `--` with no target.*

The MATCH view is the one to leave up in a set: a glance shows which knob to reach for and which way. **IN**'s target is in its own touch view.

## MATCH

Pick the target, and the one-shot MATCH. Tag `MAT`. [Targets](04-playing.md#targets) explains what a target is.

![MATCH, TARGET](img/match-target.png)
*TARGET: GAVISCON's target is in use; the panel lists the ones either side.*

**Picking a target.** `TARGET` is a list: `NONE`, then a target for each of the reference tracks Pollen was tuned on, named mostly by artist or genre and listed alphabetically (`CHASE`, `DRUQZ`, `FOLKTRONIC1` ... `SNARES 2`). Turn **VALUE** and the knobs' targets change at once, with no confirm. The list wraps round.

**The EQ's frequencies follow.** Once Pollen has heard a few seconds of music, `LOW FREQ`, `MID FREQ` and `HIGH FREQ` drift over 3 seconds to where the bands best fit the new target, each within its range, so the gain knobs have the right frequencies to work with. The three always stay in order at least two octaves apart, so one band's gain hardly touches its neighbour's (a band at +6 dB shows under 1 dB at the next one's frequency); bands you've set closer than that are spread apart. Otherwise they stay where they are if moving wouldn't fit clearly better. Turn one by hand while it drifts and that one stops. The same happens when PRESETS → `TAKE` `TARGET` loads another preset's target. The panel shows the targets either side, the one in use inverse.

A song can't tell how hard its compressor worked, so a song's target leaves COMP and BALANCE aiming at the loaded preset's gain reduction (no target on them if the preset has none). A preset can also carry its own target: then `TARGET` shows the preset (`F3 PUNCH`) and nothing in the list is marked; turn right for the first song, left for `NONE`.

![MATCH, a preset's target](img/match-target-preset.png)
*PUNCH's own target, loaded with it.*

**MATCH.** Three turns on `MATCH` set the BASEs so that every targeted knob, where it sits now, lands on its target: LOW, MID, HIGH, COMP, WIDTH and LIMIT, and TILT and BALANCE. Targets still measuring are left alone, and so is **IN**. `MATCHED` confirms it. One turn back within 10 seconds puts every BASE back (`UNDONE`). MATCH only acts when you ask: nothing follows the target by itself.

![MATCH, confirming](img/match-match.png)
*Two turns of three on MATCH.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `TARGET` | NONE, then the reference tracks | NONE | The target the knobs aim at (above). A preset's own target shows as the preset |
| `MATCH` | three turns | | Sets the knobs' BASEs to the targets (above). One turn back within 10 s undoes it |
| `TILT` (DETAIL) | 0 … 4.5 dB/oct | 4.5 | Slope added to TONE's spectrum so a balanced mix looks roughly flat. Applies to the target too |
| `RANGE` (DETAIL) | 24 … 48 dB | 36 | How many dB TONE's spectrum covers |
| `FALL` (DETAIL) | 5 … 60 dB/s | 20 | How fast the spectrum falls back, like a meter |

The spectrum against the target is drawn on [TONE](#tone), under the EQ curve. The analyser always listens to Pollen's output in mono, as the tone targets need.

## CLOCK

Where the tempo comes from, what goes out of **CLOCK OUT**, and when a glitch starts. Tag `CLK`. [Clock](06-clock.md) explains locking, taps and HOLD.

![CLOCK, PPQN](img/clock.png)
*The panel shows the tempo, the timing jitter of the incoming clock (`JIT 0.3MS`), and the last 12 pulses scrolling past.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `SOURCE` (DETAIL) | AUTO / SYNC / MIDI | AUTO | Which clock Pollen follows. AUTO uses MIDI clock while it arrives, else **SYNC**, else the internal tempo |
| `PPQN` (DETAIL) | 1 / 2 / 4 / 8 / 24 | 4 | Pulses per quarter note of the clock on **SYNC** |
| `BAR LEN` (DETAIL) | 1 … 16 | 4 | Beats in a bar: the pips, ROLL's bar, GRID's 1 BAR, CLK OUT's BAR |
| `CLK OUT` | OFF … PULSE | 1/4 | What **CLOCK OUT** sends: OFF, one pulse a BAR, a note division from 1/2 to 1/32, or PULSE (the incoming pulses, re-timed) |
| `OUT DELAY` (DETAIL) | AUTO … 50 ms | AUTO | Delays **CLOCK OUT** to line up with the audio. AUTO follows Pollen's own delay, shown in the footer |
| `INT BPM` | 40.0 … 300.0 BPM | 120.0 | The tempo with no clock patched. Taps on **SYNC** set it too |
| `DOWNBEAT` | -15 … +15 beats | 0 (not saved) | Each detent moves beat 1 by one beat, to line the bar up with your sequencer. Back to 0 at each new lock |
| `GLT QUANT` | OFF / GRID / BEAT / BAR | GRID | Where a **FREEZE** press waits until the glitch starts. OFF starts at once |
| `GRID` **SHIFT + K1** (DETAIL) | 1/64 … 1 BAR, with T and D | 1/16 | The glitch's slice length: the BASE that SHIFT + **K1** moves from. T is triplet, D dotted; 1 BAR follows `BAR LEN` |

## TONE

Tone shaping, drawn over the music it shapes and the target it aims at. Tag `TON` in the ring, `TONE` in the header.

![TONE](img/eq-targets.png)
*LOW GAIN selected: the response curve over the output spectrum, its handle filled. The dashed curve is the target's spectrum, the dotted curve what LOW, MID, HIGH and TILT would have to be to match it. The dashed lines are the compressor's band splits.*

- **The response** is the solid line, 0 dB across the middle, ±12 dB top to bottom. Each band has a handle; the one you're editing is filled.
- **The spectrum** behind it is the output, so you see the EQ's effect in it. The **target** (dashed) is the target's spectrum.
- **The targets' curve** (dotted) is the response LOW, MID, HIGH and TILT are asking for. The gap between it and the solid curve is how far the knobs are from their targets.
- **The band splits** are the compressor's crossovers, so you can place a shelf or a bell within or across a compressor band.
- The value sits in the header (`+3.5`), and the item's position (`4/11`) in the plot's top right.
- **The frequencies** drift to fit a new target when you pick one ([MATCH](#match)).
- `BLOCK` switches the EQ on or off. Off, the curve is dotted; the spectrum keeps running.

| Item | Range | Default | What it does |
|---|---|---|---|
| `BLOCK` | OFF / ON | ON | The EQ on or off, with a short crossfade |
| `HPF` **SHIFT + K3** | OFF … 150 Hz | OFF | High-pass filter, to clear sub rumble before the compressor. SHIFT + **K3** sweeps it |
| `HPF SLOPE` (DETAIL) | 12DB / 24DB | 12DB | How steep the high-pass is, per octave |
| `LOW GAIN` **K3** (DETAIL) | -12 … +12 dB | 0 | Low shelf boost or cut: the BASE **K3 LOW** is centred on |
| `LOW FREQ` | 30 … 299 Hz | 100 | Low shelf frequency |
| `MID GAIN` **K4** (DETAIL) | -12 … +12 dB | 0 | The mid bell's boost or cut: the BASE **K4 MID** is centred on |
| `MID FREQ` **SHIFT + K4** | 100 … 7.9K Hz | 1.0K | The mid bell's centre frequency. SHIFT + **K4** sweeps it |
| `MID Q` | 0.30 … 3.98 | 0.71 | The mid bell's width: low is broad, high is narrow |
| `HIGH GAIN` **K5** (DETAIL) | -12 … +12 dB | 0 | High shelf boost or cut ("air"): the BASE **K5 HIGH** is centred on |
| `HIGH FREQ` | 2.0K … 16K Hz | 7.9K | High shelf frequency |
| `TILT` **SHIFT + K5** (DETAIL) | -12 … +12 dB | 0 | Tilts the whole spectrum around 800 Hz. SHIFT + **K5** moves it |

The shelves and bell are shaped like their analog counterparts all the way to 20 kHz, without the cramping a plain digital EQ shows near the top.

## COMP

Three bands of compression, each with its own character. Tag `CMP`.

![COMP](img/comp.png)
*The mid band's threshold (DETAIL on). The panel shows each band's gain reduction (hanging from the top), its character underneath, and a line under the band being edited.*

COMP splits the sound at `XOVER LO` and `XOVER HI` into low, mid and high bands and compresses each on its own. With every band at unity they add back up flat. Each band has the same settings; its character changes only how it behaves, never what the settings mean:

| Character | Behaves like | Use it for |
|---|---|---|
| `VCA` | A clean bus compressor: an RMS detector, so transients pass and the gain barely ripples | Glue |
| `FET` | A fast peak compressor: grabs transients, lets go faster after a short burst than a long one, adds odd harmonics when pushed | Punch and bite |
| `OPTO` | A light-cell levelling amp: grabs deep peaks quickly, lets go in two stages, remembers long compression, a little tube warmth | Smooth levelling |

**BAND** comes after BLOCK: `LO`, `MD`, `HI` or `ALL`. The per-band items edit the chosen band, and the header names it (`MD RATIO`). Changing BAND keeps you on the same item, so comparing three attacks is click, turn, turn. **ALL** moves every band by the same number of steps, so their differences stay; the big value is the mid band's, and the footer shows the other two.

![COMP, all bands](img/comp-all.png)
*BAND at ALL on ATTACK: the mid band is large, the low and high bands in the footer.*

With DETAIL off, COMP lists `BLOCK`, `BAND`, `CHAR`, `RATIO`, `ATTACK`, `RELEASE` and `STEREO`: the choices. **K6 COMP** drives all three bands into their thresholds at once, up to 36 dB, and **SHIFT + K6** (BALANCE) leans that drive towards the high or the low band. Both have targets.

| Item | Range | Default | What it does |
|---|---|---|---|
| `BLOCK` | OFF / ON | ON | COMP on or off, with a short crossfade |
| `BAND` | LO / MD / HI / ALL, for CHAR … MUTE | MD | Which band the per-band items edit |
| `CHAR` (per band) | VCA / FET / OPTO | VCA | The band's character (above). Switching crossfades |
| `THRESH` (per band, DETAIL) | -48 … 0 dB | -12 | Level where the band starts to compress |
| `RATIO` (per band) | 1:1 … INF | 4:1 | How hard it compresses above THRESH. INF is a limiter |
| `KNEE` (per band, DETAIL) | 0 … 24 dB | 6 | Width of the soft corner around THRESH |
| `ATTACK` (per band) | 0.1 … 100 ms | 10 | How fast gain reduction comes in |
| `RELEASE` (per band) | 10 … 2985 ms | 150 | How fast it lets go |
| `MAKEUP` (per band, DETAIL) | AUTO … +24 dB | AUTO | Gain after the band, to bring its level back. AUTO, the default, follows the band's own average gain reduction over about 3 s, so compressing harder doesn't drop the band (the footer says `= AVG GR`) |
| `SOLO` (per band, DETAIL) | OFF / ON | OFF | Hear only the soloed band(s), to set up a crossover |
| `MUTE` (per band, DETAIL) | OFF / ON | OFF | Silence the band |
| `XOVER LO` (DETAIL) | 60 … 501 Hz | 119 | Split between the low and mid bands |
| `XOVER HI` (DETAIL) | 1.0K … 10K Hz | 2.5K | Split between the mid and high bands |
| `STEREO` | LINK / M/S | LINK | LINK: one gain for both sides, so the image holds. M/S: the middle and the sides compressed apart |
| `SC HPF` (DETAIL) | OFF … 200 Hz | OFF | High-pass on the low band's detector, so the kick doesn't pump everything |
| `BALANCE` **SHIFT + K6** (DETAIL) | -12 … +12 dB | 0 | Tilts COMP's drive: + drives the high band harder and the low band less, − the other way, the mid band in between |

COMP's own drive, the BASE **K6** adds to, is on [KNOBS](#knobs).

## SAT

Saturation, oversampled four times so it stays clean at the top. Tag `SAT`.

![SAT, TAPE](img/sat-tape.png)
*TAPE at 12 dB of drive. The panel draws the curve at the drive playing now (BASE plus K7): input across, output up.*

| Type | Sound |
|---|---|
| `TAPE` | Soft and symmetric, with tape's pre-emphasis so the top saturates first, and a little head bump at 70 Hz |
| `XFORMER` | A transformer: saturates more in the lows and adds even harmonics |
| `TUBE` | Asymmetric, with a bias that shifts with the music |

| Item | Range | Default | What it does |
|---|---|---|---|
| `BLOCK` | OFF / ON | ON | SAT on or off, with a short crossfade |
| `TYPE` | TAPE / XFORMER / TUBE | TAPE | The curve (above). Switching crossfades |
| `DRIVE` **K7** (DETAIL) | 0 … 48 dB | 0 | Gain into the curve. Up to about 24 dB it rounds peaks; beyond, quiet material saturates too, up to a near-square wave |
| `MIX` **SHIFT + K7** | 0 … 100 % | 100 | Parallel blend with the dry signal (time-aligned, so it doesn't comb) |
| `OUTPUT` (DETAIL) | -12 … +12 dB | 0 | Level after the stage |

## LIMIT

A lookahead limiter that holds peaks under the ceiling. Tag `LIM`.

![LIMIT](img/limit-hist.png)
*The panel shows the last 5 seconds of gain reduction, newest at the right.*

The limiter holds peaks at `CEILING`, then lifts the result so the ceiling lands on 0 dBFS, so the output is as loud as it can be without clipping. **LIMIT** (the right small knob) drives into it, with a target for the crest of your mix. Lowering CEILING limits harder at the same output level. Switching LIMIT off drops the level by the ceiling.

| Item | Range | Default | What it does |
|---|---|---|---|
| `BLOCK` | OFF / ON | ON | LIMIT on or off, with a short crossfade |
| `CEILING` (DETAIL) | -12 … 0 dB | -0.3 | Where peaks are held, before the lift to 0 dBFS |
| `LIMIT` **MR** (DETAIL) | 0 … 30 dB | 0 | Drive into the limiter: louder, then crushed. **LIMIT** adds to it |
| `LOOKAHEAD` | 1.0 … 5.0 ms | 2.0 | How far ahead it looks. Longer is cleaner and later. Changing it fades the output out and back |
| `RELEASE` | 10 … 1000 ms | 79 | How fast it lets go. With REL MODE AUTO, the fast part |
| `REL MODE` | FIXED / AUTO | AUTO | AUTO lets go slower after sustained limiting |
| `TRUE PEAK` (DETAIL) | OFF / 2X / 4X | 4X | Oversampled peak detection: 4X keeps even the peaks between samples within 0.1 dB of the ceiling |

## PRESETS

Load and save the sound and its target. Tag `PRE`. [Presets](08-presets.md) explains what a preset holds.

![PRESETS, TAKE](img/preset-take.png)
*TAKE at TARGET: LOAD will bring PUNCH's target and leave your sound as it is.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `SLOT` | F1-F8 factory, U1-U16 user | | Browse the slots. Nothing changes yet |
| `TAKE` | ALL / SOUND / TARGET | ALL | What LOAD brings: the preset's sound and target, only its sound (your target stays), or only its target (your sound stays) |
| `LOAD` | three turns | | Loads SLOT: settings glide over 10 ms, switches crossfade. With TAKE at TARGET and no target in the slot: `NO TARGET IN F3` |
| `SAVE` | three turns, user slots only | | Saves the sound and the target into SLOT, overwriting it. On a factory slot it says `USER SLOTS ONLY` |

## CV

What the six CV outs and **CLOCK R** send. Tag `CV`. [CV and MIDI](09-cv-midi.md#outputs) lists the sources.

![CV](img/cv.png)
*Out 3's SOURCE. The panel shows the six outs' voltages about 0 V, the out being edited underlined.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `OUT` | 1 … 6 | 1 | Which out the next three items edit. The header names it: `3 SOURCE` |
| `SOURCE` | OFF, GR LO/MD/HI/LIM, DIFF L/M/H, ENV, RANDOM, IN/OUT LVL, BEAT, BAR | GR LO, MD, HI, LIM, ENV, RANDOM (outs 1-6) | What the out sends. OFF sends OFFSET alone, a fixed voltage |
| `POLARITY` | 0-5V / +-5V / 0--5V / INV | 0-5V (out 6 +-5V) | How the source becomes volts: 0 to +5 V, −5 to +5 V, 0 to −5 V, or +5 down to 0 V |
| `OFFSET` | -5.0 … +5.0 V | 0.0 | Added after POLARITY. The jack stops at ±5 V |
| `CLOCK R` | OFF / GLITCH / BEAT / BAR / CLOCK | GLITCH | **CLOCK R**'s gate: high while a glitch plays, a 10 ms pulse on every beat or on each bar's first beat, or the same clock as **CLOCK L** |

**CLOCK L** sends the clock `CLK OUT` sets on [CLOCK](#clock). These settings belong to your rig: saved with the state, never in a preset.

## MIDI

CCs, learn and program changes over the Kali's TRS MIDI jack. Tag `MID`. See [CV and MIDI](09-cv-midi.md#midi).

![MIDI](img/midi.png)
*The panel lists the last messages, newest at the top: type and number, channel, value. MIDI clock shows its tempo on the bottom line while it arrives.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `CHANNEL` | 1 … OMNI | 1 | The channel Pollen listens on: 1-16, or OMNI for all of them. A learned CC keeps the channel it was learned on |
| `LEARN` | OFF / ON | OFF | Learn a CC for a setting: turn it on, touch the setting, send the CC |
| `CLEAR LEARN` | three turns | | Forget every learned CC. The panel counts them |
| `PRG CHANGE` | OFF / ON | ON | Program changes load presets: 1-8 the factory ones, 9-24 your own |

## KNOBS

Every knob's BASE in one place, and what a turned knob does. Tag `KNB`.

![KNOBS](img/knobs.png)
*K7's BASE (DETAIL on). The panel has a bar per knob, numbered 1-8, L and R; the edited one is underlined.*

The knobs' BASE values come first, in panel order and named by the knob (`K7 SAT DRIVE`): the same values as on each block's page, gathered together. With DETAIL off only the glitch knobs' are listed (TYPE and VARIATION); the mastering knobs' BASEs are MATCH's to set. Then the settings that live only here:

| Item | Range | Default | What it does |
|---|---|---|---|
| `K1 … K8, ML, MR` | each knob's BASE | | Edit each knob's starting point. See [Knobs](04-playing.md#knobs) |
| `COMP` **K6** (DETAIL) | 0 … 36 dB | 0 | Drive into all three compressor bands |
| `KNOB POP` | TOUCH / PAGE / OFF | TOUCH | What a turned knob shows: the touch view, a jump to its page, or nothing |
| `WIDTH` **K8** (DETAIL) | 0 … 200 % | 100 | The side signal's level before the limiter: 0% mono, 200% wide. **K8 WIDTH** is centred on it |
| `DECAY` **SHIFT + K2** | 0 … 200 % | 0 | Each glitch repeat quieter than the last, up to 100%; past 100% DECAY stays full and the repeats drop in pitch, to -12 semitones at 200% |
| `GLT FILTER` **SHIFT + K8** | -100 … 100 % | 0 | The glitch's filter on its repeats. Left of centre a low-pass closing each repeat, right a high-pass opening, centred off |

## SYSTEM

Settings for the whole module. Tag `SYS`.

![SYSTEM](img/system.png)
*BRIGHTNESS. The panel shows the audio CPU now and at its peak, and the scope's.*

| Item | Range | Default | What it does |
|---|---|---|---|
| `BYPASS` | OFF / ON | OFF | All of Pollen off: the output is the input, a few milliseconds later. HOME shows `BYP` |
| `DETAIL` | OFF / ON | OFF | OFF: the pages list the settings you'd choose live. ON: every setting, for building presets at home |
| `IN TRIM` **ML** (DETAIL) | -24 … +24 dB | 0 | An offset under **IN**, for a very hot or very quiet source. 0 leaves **IN** as marked: unity at 80% of its travel |
| `OUTPUT` (DETAIL) | -60 … 0 dB | 0 | The output level, for a rig that wants less than 0 dBFS. Saved with the rig, not in presets |
| `GATE` | OFF … -40 dB | -70 | Input gate: below this level the input is silenced, so the knobs' gain doesn't lift the noise floor with nothing playing |
| `BRIGHTNESS` | 1 … 16 | 8 | Screen brightness |
| `SAVER` | OFF … 60 min | 10 | Minutes without a touch before the screen saver: petals drifting over a field of grass and daisies, at a third of the brightness, so nothing burns into the screen. Any encoder or knob wakes it; the turn or press that wakes it does nothing else |
| `BOOT` | LAST … U16 | LAST | What power-up starts from: LAST (as you left it), INIT (defaults) or a preset. See [Power-up](08-presets.md#power-up) |
| `DEBUG PAGE` (DETAIL) | OFF / ON | OFF | Adds the DEBUG page to the ring |
| `INIT ALL` | three turns | | Resets every setting to its default. Presets are kept |
| `VERSION` | read only | | The firmware version |

> [!WARNING]
> `INIT ALL` resets every setting, including the rig's and the target: clock, scope and knob settings. Save the sound into a user slot first if you want it back.

## DEBUG

How hard the processor is working, per stage. Tag `DBG`. In the ring only with SYSTEM → `DEBUG PAGE` on.

![DEBUG](img/debug.png)
*The audio CPU now and at its peak, each stage's share, the screen's frame time and the overload level.*

**VALUE hold** clears the peaks. If the processor runs hot for long, Pollen turns `TRUE PEAK` off for the session rather than let the audio break up, and says so (`CPU: TRUE PEAK OFF`). Setting TRUE PEAK again turns it back on.
