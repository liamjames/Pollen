// Pollen core: the spectrum scope between the analyser and the UI (SCOPE.md, Spectrum
// scope). Platform-free.
//
// The callback mixes the chosen CHANNEL of the chosen SOURCE (OUT: what leaves the jacks;
// IN: the converters) into ScopeRing; the main loop runs dsp::Spectrum on it and copies
// each frame into ScopeData, which the UI draws. Levels are untilted dB (pink noise of RMS
// R reads 20 log R with 3 dB/oct of tilt); the UI adds SCOPE's TILT about 1 kHz.
#pragma once
#include <cmath>
#include <cstdint>

namespace pollen::core
{
struct ScopeData
{
    static constexpr int   kColumns = 128, kSlots = 4;
    static constexpr float kFloorDb = -120.0f; // no signal yet

    float    live[kColumns] = {}; // with the meter ballistics
    float    avg[kColumns]  = {}; // the long-term average (AVG TIME)
    int8_t   ref[kSlots][kColumns] = {}; // reference traces' shapes, 0.5 dB steps about ref_level
    int16_t  ref_level[kSlots]     = {}; // each trace's level, 0.1 dB (its mean over 100 Hz-5 kHz)
    bool     ref_valid[kSlots]     = {};
    uint32_t frames                = 0; // frames analysed; 0 until the first
    float    cpu                   = 0.0f; // the analyser's share of the CPU (main loop, measured)

    ScopeData()
    {
        for(int c = 0; c < kColumns; ++c)
            live[c] = avg[c] = kFloorDb;
    }
};

// The column's frequency: 20 Hz x 1000^(c / 127), as dsp::spectrum and the EQ plot.
inline double ScopeColumnHz(int c) { return 20.0 * std::pow(1000.0, c / 127.0); }

// The reference slot's level at a column (untilted dB, as the analyser's).
inline float RefDb(const ScopeData& d, int slot, int col)
{
    return 0.1f * static_cast<float>(d.ref_level[slot]) + 0.5f * static_cast<float>(d.ref[slot][col]);
}

// NORMALISE's band (SCOPE.md, Level matching): the columns from 100 Hz to 5 kHz.
inline bool InNormBand(int col)
{
    const double hz = ScopeColumnHz(col);
    return hz >= 100.0 && hz <= 5000.0;
}

// What a reference slot holds: a shape in 0.5 dB steps about a level in 0.1 dB.
struct RefTrace
{
    int8_t  shape[ScopeData::kColumns] = {};
    int16_t level                      = 0;
};

// A trace (untilted dB per column) as a reference: its level is its mean over 100 Hz-5 kHz,
// the shape the rest (+-63.5 dB about it, clamped). Columns at the floor stay at the floor
// as far as the shape reaches.
inline RefTrace MakeReference(const float* db)
{
    RefTrace t;
    double   sum = 0.0;
    int      n   = 0;
    for(int c = 0; c < ScopeData::kColumns; ++c)
        if(InNormBand(c))
        {
            sum += static_cast<double>(db[c]);
            ++n;
        }
    const double level = n ? sum / n : 0.0;
    const long   lv    = std::lround(level * 10.0);
    t.level            = static_cast<int16_t>(lv < -32000 ? -32000 : lv > 32000 ? 32000 : lv);
    const double base  = 0.1 * static_cast<double>(t.level);
    for(int c = 0; c < ScopeData::kColumns; ++c)
    {
        const long v = std::lround((static_cast<double>(db[c]) - base) * 2.0);
        t.shape[c]   = static_cast<int8_t>(v < -127 ? -127 : v > 127 ? 127 : v);
    }
    return t;
}

// SCOPE's FROM for a capture: the long-term average, or a preset curve (SCOPE.md, Reference
// traces): plain slopes, not genres. FLAT is pink noise (flat with 3 dB/oct of TILT), WARM
// falls 1 dB/oct faster, BRIGHT 1 dB/oct slower; all at -20 dB, since NORMALISE matches the
// level anyway.
enum class RefFrom : int32_t
{
    kAverage,
    kFlat,
    kWarm,
    kBright,
    kClear,
};
inline RefTrace CurveReference(RefFrom from)
{
    const double slope = from == RefFrom::kWarm ? 4.0 : from == RefFrom::kBright ? 2.0 : 3.0;
    float        db[ScopeData::kColumns];
    for(int c = 0; c < ScopeData::kColumns; ++c)
        db[c] = static_cast<float>(-20.0 - slope * std::log2(ScopeColumnHz(c) / 1000.0));
    return MakeReference(db);
}

// NORMALISE: what to add to the reference so it sits at the live trace's level, the mean
// difference over 100 Hz-5 kHz. Columns where the live trace is at the floor don't count.
inline float NormOffset(const ScopeData& d, int slot, const float* live)
{
    double sum = 0.0;
    int    n   = 0;
    for(int c = 0; c < ScopeData::kColumns; ++c)
        if(InNormBand(c) && live[c] > ScopeData::kFloorDb + 1.0f)
        {
            sum += static_cast<double>(live[c] - RefDb(d, slot, c));
            ++n;
        }
    return n ? static_cast<float>(sum / n) : 0.0f;
}

// The live trace minus a reference (plus `offset`, NORMALISE's), averaged over each
// compressor band's columns: LOW below xo_lo, MID to xo_hi, HIGH above. SCOPE's header
// and the CV band-difference sources share it.
inline void BandDiffs(const ScopeData& d, int slot, const float* live, float offset, float xo_lo, float xo_hi,
                      float (&out)[3])
{
    double sum[3] = {};
    int    n[3]   = {};
    for(int c = 0; c < ScopeData::kColumns; ++c)
    {
        const double hz = ScopeColumnHz(c);
        const int    b  = hz < static_cast<double>(xo_lo) ? 0 : hz < static_cast<double>(xo_hi) ? 1 : 2;
        sum[b] += static_cast<double>(live[c] - (RefDb(d, slot, c) + offset));
        ++n[b];
    }
    for(int b = 0; b < 3; ++b)
        out[b] = n[b] ? static_cast<float>(sum[b] / n[b]) : 0.0f;
}

// A band difference as a CV source (SCOPE.md, CV out option): +-5 V for +-10 dB, clamped.
inline float BandDiffVolts(float db)
{
    const float v = db * 0.5f;
    return v < -5.0f ? -5.0f : v > 5.0f ? 5.0f : v;
}

// One mono sample of a stereo pair for CHANNEL: MONO, L, R, SIDE.
inline float ScopeMix(int32_t channel, float l, float r)
{
    switch(channel)
    {
        case 1: return l;
        case 2: return r;
        case 3: return 0.5f * (l - r);
        default: return 0.5f * (l + r);
    }
}

} // namespace pollen::core
