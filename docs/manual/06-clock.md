# Clock

Pollen's glitches run on a grid of beats. The grid comes from a clock patched into **SYNC**, or from Pollen's own tempo when nothing is patched.

## Patching a clock

1. Patch a clock into the **SYNC** jack.
2. On CLOCK, set `PPQN` to the clock's pulses per quarter note: 1, 2, 4 (the default), 8 or 24.
3. Set `BAR LEN` to the beats in your bar (4 by default).

Pollen locks within a few pulses. The first pulse after a stop is beat 1 of a bar. HOME's tempo then reads `BPM`, and the beat pips move.

![CLOCK](img/clock.png)
*Locked at 128 BPM: the jitter of the incoming clock (`JIT 0.3MS`), and its last 12 pulses scrolling past.*

Pollen follows tempo changes and ramps smoothly, times each pulse to a fraction of a millisecond, and ignores a stray pulse rather than letting it pull the tempo. If the tempo jumps (doubles, halves, or changes a lot), it locks again and keeps the bar.

## The beat pips

The pips at the top right of the screen show the bar:

| Pips | Means |
|---|---|
| One filled, moving | Locked: the filled one is the beat in the bar |
| All outlined | Locking onto a new clock |
| Moving, with `INT` on HOME | No clock: running on the internal tempo |
| Stopped, with `HLD` on HOME | The clock stopped: the grid holds its last tempo |

Bars of 5 to 8 beats use two rows of pips; longer bars count round in eights.

## When the clock stops

Two seconds after the last pulse, Pollen goes to HOLD: the pips stop, the tempo stays, HOME reads `HLD`, and a notice says `CLOCK STOPPED` once. The glitch grid keeps running at the held tempo. When pulses return, Pollen locks again, with the first pulse as beat 1.

## No clock: the internal tempo and taps

With nothing in **SYNC**, the grid runs at `INT BPM` (120 by default) and HOME reads `INT`.

**Tap tempo:** press the **SYNC** button in time. Presses spaced like beats (slower than a clock at your PPQN would be) are taken as taps, and set `INT BPM`.

## Lining up beat 1

Kali has no reset input, so if Pollen's beat 1 lands on the wrong beat of your sequencer's bar, use `DOWNBEAT` on CLOCK: each detent moves beat 1 by one beat. It isn't saved and goes back to 0 at each new lock.

## Clock out

**CLOCK OUT** (Clock L) sends a clock locked to Pollen's grid, set by `CLK OUT`: one pulse a bar, a note value from 1/2 to 1/32, or the incoming pulses re-timed (`PULSE`). Its LED shows the pulses.

The audio comes out of Pollen a few milliseconds late (the limiter looks ahead, the saturation is oversampled). `OUT DELAY` at `AUTO`, the default, delays the clock out by the same amount, so a glitch and the clock that triggered something else land together. Set a fixed delay of 0 to 50 ms instead if your setup needs it.

## MIDI clock

MIDI clock can drive the grid instead of **SYNC**. `SOURCE` on CLOCK (with DETAIL on) chooses:

![CLOCK, SOURCE](img/clock-source.png)
*The clocks arriving, and an arrow by the one in use.*

| `SOURCE` | Follows |
|---|---|
| `AUTO` | MIDI clock while it arrives, else **SYNC**, else the internal tempo |
| `SYNC` | **SYNC** and taps only |
| `MIDI` | MIDI clock only |

**Start** puts beat 1 on the next clock, so the bar lines up with the sequencer's without `DOWNBEAT`. Starting a song part-way through (**Continue**) picks up the bar where the song is. **Stop** leaves the grid running at its tempo. Two seconds after the clock itself stops, AUTO goes back to **SYNC** if a clock arrives there, and otherwise Pollen holds the tempo.
