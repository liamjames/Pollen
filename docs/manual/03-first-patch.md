# First patch

Five steps from a cold module to a mastered mix.

1. **Turn every big knob fully left, and OUTPUT fully right.** The knobs add to the saved sound, so fully left is exactly what was saved. **TILT** in the middle is flat.
2. **Patch your mix into IN L, and OUT L and OUT R onward.** For a mono source one cable is enough: **IN R** follows **IN L** when nothing is patched into it.
3. **Power up.** After the splash you're on HOME. The IN meters (the first two thin columns in the middle) should move with the music.

   ![HOME](img/home.png)
   *HOME: tempo, glitch grid and preset along the top; gain reduction per band on the left; IN and OUT levels in the middle; the glitch box on the right.*

4. **Set the level with K1 IN TRIM** until the IN meters sit just under the top, with no clip. A clip fills both IN columns for a second.
5. **Load a starting point.** **PAGE turn** to `PRE`. **VALUE turn** to `F2` (GLUE), **VALUE click** to `LOAD`, then **VALUE turn** three detents: `-` `>` `>>` `GO`.

   ![PRESETS](img/preset-load.png)
   *PRESETS with F3 selected. The panel lists the slots around it.*

That's it: the mix is going through the whole chain.

> [!TIP]
> Three knobs do most of the work from here: **K6 COMP** for glue, **K7 SAT** for weight and warmth, **K8 LIMIT** for loudness. Turn one and the screen shows its value for a moment, then goes back.

## Check it's working

- **Bypass.** **PAGE turn** to `SYS`, where the first item is `BYPASS`. **VALUE turn** switches it on and off, so you can compare. HOME shows `BYP` while it's on.
- **Gain reduction.** Turn up **K6 COMP**: HOME's `LO`, `MD` and `HI` bars should start to move. Turn up **K8 LIMIT**: `LM` moves.
- **Glitch.** Press **FREEZE** and hold it. From the next sixteenth note, Pollen loops one sixteenth until you let go, and HOME's box fills with `REPEAT`. With no clock patched it runs at 120 BPM; [Clock](06-clock.md) explains how to sync it.

## If there's no sound

- Is **OUTPUT** (the right small knob) turned up? Fully left is silent.
- Is `BYPASS` on SYSTEM off, and does the IN meter move? If not, check the input cable.
- The input gate shuts below -70 dBFS (`GATE` on SYSTEM). A very quiet source may need more **K1 IN TRIM**.
- More in [Troubleshooting](11-updating-troubleshooting.md#troubleshooting).
