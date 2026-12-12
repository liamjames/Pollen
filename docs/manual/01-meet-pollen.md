# Meet Pollen

Pollen goes at the end of your case, between your mix and the mixer or recorder. It does two jobs:

- **Glitch.** It keeps the last 43 seconds of audio and, on a press of **FREEZE** or a gate, cuts it into beat-synced repeats: rolls, stutters, reverses, tape stops, pitch drops and more. A clock on **SYNC** keeps every repeat on the grid.
- **Master.** The result goes through an EQ, a three-band compressor, saturation and a lookahead limiter, so what leaves the case is loud, glued and safe.

A spectrum scope sits on top, showing your mix against a reference you captured earlier, so you can steer the EQ and compressor towards it during a set.

## The signal path

```
IN L/R ─> IN TRIM ─> GATE ─> GLITCH ─> EQ ─> COMP ─> SAT ─> LIMIT ─> OUTPUT ─> OUT L/R
          K1                 K2-K5     TILT  K6      K7     K8       mini R
                             FREEZE    mini L
```

Every block can be switched off on its own page with **PAGE click**. **BYPASS** on SYSTEM switches all of Pollen off at once: the output is then the input, unchanged, a few milliseconds later.

The glitch comes first on purpose. Whatever the repeats do to the level, the compressor and limiter after them keep it in check.

## What you play it with

- **Eight big knobs**, each with a CV jack. **K1** sets the input level, **K2-K5** shape the glitch, **K6-K8** push the compressor, saturation and limiter.
- **Two small knobs.** The left one tilts the tone, the right one is the output level.
- **Two buttons**, each sharing a jack. **SYNC** is the clock input (and tap tempo); **FREEZE** triggers glitches.
- **Two encoders** and a small screen. **PAGE** (left) chooses where you are; **VALUE** (right) changes what you see.
- **Eight outputs** besides audio: six CV outs and two gate outs, for the glitch envelope, a random value, the clock and a glitch gate.

The knobs do everything you need mid-set without looking. The screen confirms what just happened. [Playing it](04-playing.md) explains the controls, and the quick reference card lists every one.

## What's built so far

Pollen is still being built, milestone by milestone ([ROADMAP.md](../ROADMAP.md)).

| Version | What it adds |
|---|---|
| v0.1 | The mastering chain on the module, presets, the saved state |
| v0.2 | The spectrum scope and reference slots |
| v0.3 | The clock tracker and the glitch engine |
| v0.5 | CV routing, MIDI, the screen saver, encoder acceleration |
| v1.0 | Tuned factory presets, the finished manual |

This manual describes everything up to v0.3. Where something arrives later, it says so.
