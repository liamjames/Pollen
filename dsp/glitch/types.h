// Pollen DSP: the ten glitch types (ROADMAP M6, docs/plans/M6.md; reworked for a held
// button and one continuous VARIATION in M7, docs/plans/TARGETS.md, The glitch, held).
// Platform-free, header-only.
//
// No type is its own engine: each is a recipe the Glitch follows on the same recorder
// and voices: where each repeat reads from, at what rate, how long it lasts, and what
// gates it. VARIATION (0..1) is each type's one amount; what used to be page settings
// (MIX MODE, the CRUSH amount) is fixed per type. A glitch plays for as long as FREEZE is
// held.
//
//   REPEAT   the slice looped; VARIATION: its length, 2 x GRID, GRID, 1/2, 1/4, 1/8 (five zones)
//   ROLL     starts at GRID and halves, down to 1/64; VARIATION: how soon, every 2 bars
//            down to every 1/4 bar (continuous)
//   REVERSE  backwards from the press; VARIATION: the reversed slice, the whole hold (one
//            tape reverse) down to GRID; past 3/4, alternately forwards and back
//   STOP     the tape slows to a stop and stays stopped; VARIATION: the stop time, 1/16 to 2 bars
//   START    drops out, then runs up to speed and plays on; VARIATION: the run-up, 1/16 to 2 bars
//   PITCH    repeats retuned a step further each repeat, back to the root past an octave;
//            VARIATION centred: no step; left down to -12 st a repeat, right up to +12
//   SKIP     a CD skipping: forward a GRID at a time, jumping back; VARIATION: one GRID
//            back every 4 steps to three GRIDs back every 2
//   GRAIN    the last moment held and smeared, under the live audio (MIX 70%);
//            VARIATION: the grain, 10 to 200 ms
//   CHOP     REPEAT through an 8-step gate; VARIATION: 7 of 8 steps open down to 1 (Euclidean)
//   CRUSH    REPEAT with the repeats crushed; VARIATION: 12 bits at 24 kHz down to 2 bits at 1.5 kHz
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
    // REPEAT, CHOP, CRUSH: the repeat as a share of GRID (REPEAT's five zones; CHOP and
    // CRUSH keep GRID, their VARIATION being the gate and the crush)
    inline double RepeatDivisor(float var)
    {
        return var < 0.2f ? 0.5 : var < 0.4f ? 1.0 : var < 0.6f ? 2.0 : var < 0.8f ? 4.0 : 8.0;
    }
    // ROLL: bars between halvings, 2 down to 1/4
    inline double RollPeriodBars(float var) { return 2.0 * std::exp2(-3.0 * static_cast<double>(var)); }
    // REVERSE: GRIDs in the reversed slice; 0 is the whole hold (one tape reverse). Past 3/4
    // (Alternates) the slice is GRID, every other repeat forwards.
    inline double ReverseGrids(float var)
    {
        if(var < 0.1f)
            return 0.0;
        if(var >= 0.75f)
            return 1.0;
        return std::exp2(std::round(5.0 * static_cast<double>(0.75f - var) / 0.65));
    }
    inline bool ReverseAlternates(float var) { return var >= 0.75f; }
    // STOP / START: the time, in beats: a 1/16 note to 2 bars
    inline double TapeBeats(float var, int bar)
    {
        const double longest = 2.0 * static_cast<double>(bar < 1 ? 1 : bar);
        return 0.25 * std::pow(longest / 0.25, static_cast<double>(var));
    }
    constexpr float kTapePower = 2.0f; // the rate's curve: a tape's slowing is steeper at the end
    // PITCH: semitones a repeat, -12..+12 with 0 at the centre
    inline float PitchStep(float var) { return 24.0f * (var - 0.5f); }
    // The repeat's offset from the root: k steps, folded back by octaves once past one, so
    // it stays within an octave (-1 st a repeat: -1 ... -12, then -1 again; -12: an octave
    // down held).
    inline float PitchAt(float step, uint32_t k)
    {
        const float st = step * static_cast<float>(k);
        const float a  = std::fabs(st);
        if(a <= 12.0f)
            return st;
        const float fold = 12.0f * (std::ceil(a / 12.0f - 1e-4f) - 1.0f);
        return st > 0.0f ? st - fold : st + fold;
    }
    // SKIP: GRIDs back, and every how many steps
    inline int SkipBack(float var) { return 1 + static_cast<int>(std::lround(2.0f * var)); }
    inline int SkipEvery(float var) { return 4 - static_cast<int>(std::lround(2.0f * var)); }
    // GRAIN: the grain, ms; heard under the live audio at kGrainMix
    inline float GrainMs(float var) { return 10.0f + 190.0f * var; }
    constexpr float kGrainMix = 0.7f;
    // CHOP: steps open of 8
    inline int ChopPulses(float var) { return 7 - static_cast<int>(std::lround(6.0f * var)); }
    // Step s of 8 open, for p pulses spread evenly (a Euclidean rhythm).
    inline bool ChopOpen(int s, int p) { return ((s * p) % 8) < p; }
    // CRUSH: bits (12 down to 2) and the held samples (2 at 48 kHz, 24 kHz, up to 32, 1.5 kHz)
    inline float CrushBits(float var) { return 12.0f - 10.0f * var; }
    inline int   CrushHold(float var) { return static_cast<int>(std::lround(2.0f * std::exp2(4.0f * var))); }
} // namespace type

} // namespace pollen::dsp::glitch
