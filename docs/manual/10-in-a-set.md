# In a set

Short recipes. Each starts from a loaded preset, with every big knob fully left.

## Glue a mix

1. Load **F2 GLUE**.
2. Bring up **K6 COMP** until HOME's `LO`, `MD` and `HI` bars move by 2-3 dB on the loud parts.
3. Bring up **K8 LIMIT** until `LM` touches 1-2 dB on the peaks.
4. Compare with SYSTEM → `BYPASS`. Match the levels by ear before you judge: louder always sounds better.

## Tame a hot input

1. Watch HOME's IN meters. If they hit the top and fill, the input is clipping before Pollen can help.
2. Lower SYSTEM → `IN TRIM` (its BASE) until they peak just under the top with **K1** fully left. **K1** then gives you up to 24 dB back for quieter tracks.

## Stop the kick pumping everything

On COMP, raise `SC HPF` to 80-120 Hz. The low band's detector stops hearing the sub, so a big kick no longer pulls the whole mix down. If the low end still pumps, try `CHAR` `OPTO` on the low band (`BAND` LO), or a longer `RELEASE`.

## Warm it up

1. On SAT, pick `TAPE` for softness or `TUBE` for a little grit.
2. Bring up **K7 SAT** slowly. Up to about 12 dB the peaks round off; past 24 dB everything saturates.
3. If it gets too thick, lower `MIX` to blend the dry sound back in.

## Match a reference

1. Play a reference track into Pollen.
2. On SCOPE, set `SOURCE` to `IN`, `FROM` to `AVG`, `SLOT` to `R1`.
3. Let it play for longer than `AVG TIME` (5 s by default) through a part that represents the track, then `CAPTURE` with three turns. `R1 CAPTURED` confirms it.
4. Set `SOURCE` back to `OUT` and play your own mix.
5. Switch `VIEW` to `DIFF`: flat means matched. The header says which band is off (`L+1.5 M-0.5 H-2.0`: too much low end, highs short by 2 dB).
6. On EQ, the reference is drawn as the dashed target behind the curve. Shape the low and high shelves until the spectrum follows it.

> [!TIP]
> No reference to hand? `FROM` `FLAT`, `WARM` or `BRIGHT` captures a plain slope instead: a neutral mix, a darker one, a brighter one.

## Roll into the drop

On GLITCH: `TYPE` `ROLL`, `GRID` `1/8`, `TRIGGER` `1 SHOT`, `LENGTH` `2 BAR`, `QUANTISE` `BAR`. Press **FREEZE** during the bar before the build. The roll starts on the next bar and halves its repeats every bar into the drop. Add **K5** for a falling pitch at the end.

## Let it glitch by itself

On GLITCH: `RANDOM` to 50%, `LENGTH` to `1 BEAT`. Bring up **K2 CHANCE**: at 20-30%, a glitch on every third or fourth beat, each a different type. Pull **K2** down to stop. **FREEZE** still works on top.

## Clean exit

Before you power down, nothing needs saving: Pollen saved three seconds after your last change.
