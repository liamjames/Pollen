# Meet Pollen

Pollen goes at the end of your case, between your mix and the mixer or recorder. It does two jobs:

- **Glitch.** It keeps the last 43 seconds of audio and, for as long as you hold **FREEZE** (or a gate is high), cuts it into beat-synced repeats: rolls, stutters, reverses, tape stops, pitch drops and more. A clock on **SYNC** keeps every repeat on the grid.
- **Master.** The result goes through saturation, an EQ, a three-band compressor, a width control and a lookahead limiter, so what leaves the case is loud, glued and safe.

Pollen also listens. You pick a **target**: the spectrum, balance, crest and width of a reference mix. While you play, Pollen works out where each mastering knob would have to sit for your mix to meet it, and shows you as you turn the knob. You decide whether to go there. [Targets](04-playing.md#targets) explains how.

## The signal path

```
IN L/R ─> IN ─> GATE ─> GLITCH ─> SAT ─> TONE ─> COMP ─> WIDTH ─> LIMIT ─> OUT L/R
          ML            FREEZE    K3-K5   K6      K7     K8       MR
                        K1 K2
```

Every block of the mastering chain can be switched off on its own page (`BLOCK`, the first item). **BYPASS** on SYSTEM switches all of Pollen off at once: the output is then the input, unchanged, a few milliseconds later.

The glitch comes first on purpose. Whatever the repeats do to the level, the compressor and limiter after them keep it in check.

## What you play it with

- **Eight big knobs**, each with a CV jack. **K1** and **K2** choose and shape the glitch, **K3-K5** are the EQ (low, mid, high), **K6-K8** push the compressor, saturation and width. Hold **PAGE** and each one moves a second setting ([SHIFT](04-playing.md#shift)).
- **Two small knobs.** The left one is the input level, the right one drives the limiter.
- **Two buttons**, each sharing a jack. **SYNC** is the clock input (and tap tempo); hold **FREEZE** to glitch.
- **Two encoders** and a small screen. **PAGE** (left) chooses where you are, and held it is SHIFT; **VALUE** (right) changes what you see.
- **Eight outputs** besides audio: six CV outs and two gate outs, for the glitch envelope, a random value, the clock and a glitch gate.

The knobs do everything you need mid-set without looking. The screen confirms what just happened. [Playing it](04-playing.md) explains the controls, and the quick reference card lists every one.

## What's built so far

Pollen is still being built, milestone by milestone ([ROADMAP.md](../ROADMAP.md)).

| Version | What it adds |
|---|---|
| v0.1 | The mastering chain on the module, presets, the saved state |
| v0.4 | The clock tracker, the glitch engine played by holding **FREEZE**, the target-first controls (targets, MATCH, SHIFT, DETAIL), the CV page, the splash and the screen saver |
| v0.5 | MIDI: CCs, learn, program change and clock (built, not yet tried on a real Kali); encoder acceleration |
| v0.9 | Hardening: long soaks, power cycles, calibrated levels |
| v1.0 | Tuned factory presets that carry targets, the finished manual |

There were no v0.2 and v0.3 releases: their work is in v0.4. This manual describes v0.4 and what has been built since. Where something arrives later, it says so.
