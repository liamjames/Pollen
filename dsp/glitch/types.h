// Pollen DSP: the ten glitch types (ROADMAP M6, docs/plans/M6.md). Platform-free,
// header-only.
//
// No type is its own engine: each is a recipe the Glitch follows on the same recorder
// and voices: where each repeat reads from, at what rate, how long it lasts, and what
// gates it. VARIATION (0..1) is each type's own amount.
//
//   REPEAT   one GRID looped; VARIATION: faster repeats, GRID / 1, 2, 4
//   ROLL     the repeat halves every bar (VARIATION: every 1, 1/2, 1/4 bar), down to 1/64
//   REVERSE  the last GRID backwards; VARIATION: past 1/2, every other repeat forwards
//   STOP     a tape stop over each repeat; VARIATION: the curve, linear to steep
//   START    a run-up from a stop over each repeat; VARIATION: the curve
//   PITCH    repeats retuned down, further each repeat: 1 to 12 semitones a repeat
//   SKIP     a CD skipping: forward a GRID at a time, every third step back; VARIATION:
//            how far back, 1 to 3 GRIDs
//   GRAIN    a grain of the last audio held and smeared, grains overlapping by half;
//            VARIATION: the grain, 10 to 100 ms
//   CHOP     REPEAT through an 8-step gate pattern across each repeat; VARIATION: fewer
//            steps open (6 down to 2 of 8, spread evenly)
//   CRUSH    REPEAT with the repeats' bits and rate reduced by VARIATION (or CRUSH, if more)
#pragma once

#include <cmath>
#include <cstdint>

namespace pollen::dsp::glitch
{
enum class Type : uint8_t
{
    kRepeat,
    kRoll,
    kReverse,
    kStop,
    kStart,
    kPitch,
    kSkip,
    kGrain,
    kChop,
    kCrush,
};
constexpr int kNumTypes = 10;

// The big font holds 7 characters (decisions G1, G2).
inline constexpr const char* kTypeNames[kNumTypes] = {"REPEAT", "ROLL",  "REVERSE", "STOP", "START",
                                                     "PITCH",  "SKIP",  "GRAIN",   "CHOP", "CRUSH"};

enum class MixMode : uint8_t
{
    kInsert, // the glitch replaces the input
    kMix,    // the repeats on top of the input
    kGate,   // INSERT, each hit gated to its first half: silence between hits
};

enum class Filter : uint8_t
{
    kOff,
    kLp,
    kHp,
};

namespace type
{
    // REPEAT, CHOP, CRUSH: the repeat as a share of GRID
    inline double RepeatDivisor(float var) { return var < 0.34f ? 1.0 : var < 0.67f ? 2.0 : 4.0; }
    // ROLL: bars between halvings
    inline double RollPeriodBars(float var) { return var < 0.34f ? 1.0 : var < 0.67f ? 0.5 : 0.25; }
    // STOP / START: the rate curve's power
    inline float CurvePower(float var) { return 1.0f + 3.0f * var; }
    // PITCH: semitones down per repeat
    inline float PitchStep(float var) { return 1.0f + 11.0f * var; }
    // SKIP: GRIDs back on every third step (counted from where it would have gone)
    inline int SkipBack(float var) { return 1 + static_cast<int>(var * 2.999f); }
    // GRAIN: the grain, ms
    inline float GrainMs(float var) { return 10.0f + 90.0f * var; }
    // CHOP: steps open of 8
    inline int ChopPulses(float var) { return 6 - static_cast<int>(var * 4.999f); }
    // Step s of 8 open, for p pulses spread evenly (a Euclidean rhythm).
    inline bool ChopOpen(int s, int p) { return ((s * p) % 8) < p; }
} // namespace type

} // namespace pollen::dsp::glitch
