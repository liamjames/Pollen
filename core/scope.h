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
    int8_t   ref[kSlots][kColumns] = {}; // reference traces, 0.5 dB steps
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
