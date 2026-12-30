# Updating and troubleshooting

## Updating

1. Download the new `Pollen.bin` from the [releases page](https://github.com/liamjames/pollen/releases).
2. With rack power **off**, plug USB into the Patch SM at the back of the module.
3. Press **RESET**, then **BOOT** within 2 seconds. The bootloader's LED pulses and it waits.
4. Upload `Pollen.bin` to `0x90040000` with `dfu-util` or the Daisy Web Programmer ([FLASHING.md](../FLASHING.md), step 2).
5. Unplug USB, power the rack. The splash shows the new version.

Your settings and presets (with their targets) are kept. Pollen has no menu route into the updater, so it can't be entered by accident in a set.

## Troubleshooting

### No sound

- **IN** (left small knob) fully left is silent. Turn it to about two o'clock (unity).
- SYSTEM → `BYPASS` passes the input straight through: if there's still no sound, the problem is before or after Pollen.
- Do the IN meters on HOME move? If not, check the cable into **IN L**.
- The input gate silences anything below SYSTEM → `GATE` (-70 dBFS by default). A very quiet source may need more **IN**, or set `GATE` to `OFF`.
- Is a block's `MUTE` or `SOLO` on (COMP, per band)?

### Hiss or buzz with the knobs up and nothing playing

With high **IN**, **K6**, **K7** and **LIMIT** together, Pollen adds a lot of gain, and lifts the floor of the input with it, including a faint buzz from the screen. The input gate (`GATE` on SYSTEM) silences the input when nothing is playing. With a source patched in, or in BYPASS, it isn't audible.

### The knobs all read fully clockwise

The knobs and CV inputs need rack power. On USB power alone, every knob reads fully clockwise.

### A knob seems to do too little, or nothing

Is there a cable in its CV jack? With a cable in, the knob scales the CV instead of setting the value, and negative CV counts as zero.

### Glitches don't line up with the music

- Is the clock patched into **SYNC**, and does HOME read `BPM`? `INT` means Pollen is on its own tempo.
- Is `PPQN` on CLOCK the clock's rate? At the wrong PPQN the tempo is out by a factor.
- Beat 1 on the wrong beat: use CLOCK → `DOWNBEAT`.
- Set CLOCK → `GLT QUANT` to `GRID`, `BEAT` or `BAR`.

### MIDI does nothing

- The MIDI page lists every message that arrives, on any channel. Nothing there: check the cable, and try the other type of TRS adapter (A or B).
- Messages arrive but nothing moves: is `CHANNEL` the controller's channel? The panel shows it after the CC's number.
- CCs move nothing while `LEARN` waits for one (`LRN` at the top of every page).

### The settings are wrong at power-up

- `SETTINGS RESET` at power-up means the saved state couldn't be read, so Pollen started from defaults. Your presets are separate and should still be there.
- Check SYSTEM → `BOOT`: a preset there replaces the sound at every power-up.
- To start from defaults once, hold **PAGE** while powering up (safe boot). To start over for good, SYSTEM → `INIT ALL`.

### A knob's target says `MEASURING`, or nothing

- `NO TARGET`: none is picked: choose one on MATCH → `TARGET`. `TGT --`: a target is picked but this knob has none yet (still listening), or it's COMP or BALANCE with a song's target and a preset without one.
- `MEASURING` lasts until Pollen has heard 3 seconds of music since the knob or the target last changed. Quiet passages (20 dB under the loudest of the last 8 seconds) and glitches don't count.
- No target at all: the preset has none (factory presets don't yet). Pick a reference track on MATCH → `TARGET`, or load a preset's with PRESETS → `TAKE` `TARGET`. With a track's target, COMP and BALANCE show none unless the loaded preset has a target of its own: a track can't show its compression.
- `BASE -6.5DB` instead of `UP` or `DOWN` means the knob can't reach the target from where its BASE is: give MATCH three turns, or set the BASE on KNOBS.

### `CPU: TRUE PEAK OFF`

The processor ran hot for a while, so Pollen turned the limiter's true-peak detection off for the session to keep the audio clean. Set LIMIT → `TRUE PEAK` again to turn it back on. SYSTEM → `DEBUG PAGE` shows which stage is working hardest.

### The module doesn't start after an update

Pollen starts about 2 seconds after power-up. If it doesn't, enter the bootloader (**RESET**, then **BOOT**) and upload again with `dfu-util`, which names the address explicitly. [FLASHING.md](../FLASHING.md) has more.

### Reporting a problem

Open an issue on [GitHub](https://github.com/liamjames/pollen/issues) with the version from SYSTEM → `VERSION`, what you did, and what you expected. A photo of the DEBUG page helps with anything to do with load.
