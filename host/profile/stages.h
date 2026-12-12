// Pollen host: the per-stage CPU workload, shared by the host timer (cpu_host.cpp) and
// the Cortex-M7 bench (bench.cpp). Each stage runs one 48-sample block of a loud,
// busy test signal through one block of the chain with the given settings. The glitch
// stages hold a MOMENT glitch playing with everything on (two voices splicing, varispeed,
// FILTER, CRUSH, MIX): the glitch engine's worst case.
#pragma once
#include <cstdint>
#include "dsp/engine.h"

namespace profile
{
constexpr int kBlock = 48;

enum Stage
{
    kEq,
    kComp,
    kSat,
    kLimiter,
    kGlitch,
    kEngine,
    kEngineGlitch,
    kNumStages
};
inline const char* StageName(int s)
{
    static const char* n[] = {"EQ", "3-band comp", "saturator (4x)", "limiter", "glitch (playing)", "whole engine",
                              "engine + glitch"};
    return n[s];
}

// The recorder: 2^14 frames (the module's is 2^21 in SDRAM); a 1/16 at 120 BPM fits.
constexpr uint32_t kRingFrames = 1u << 14;

// The glitch's worst case: GRAIN splices every few ms (both voices, linear fades), PITCH
// keeps the Hermite read on, FILTER and CRUSH run on every sample, MIX keeps the input.
inline pollen::dsp::glitch::GlitchSettings HeavyGlitch()
{
    namespace g = pollen::dsp::glitch;
    g::GlitchSettings s;
    s.schedule.grid_beats = 0.25;
    s.schedule.quantise   = g::Quantise::kOff;
    s.type                = g::Type::kGrain;
    s.variation           = 0.0f; // the shortest grains: the most splices
    s.pitch_st            = -5.0f;
    s.filter              = g::Filter::kLp;
    s.filter_amt          = 0.3f;
    s.crush               = 0.5f;
    s.mix                 = g::MixMode::kMix;
    return s;
}

// Test signal: three tones and noise near -6 dBFS, generated without libm per sample.
struct Signal
{
    uint32_t seed = 12345;
    float    c[3] = {1, 1, 1}, s[3] = {0, 0, 0}, k[3] = {0.0130896f, 0.0654347f, 0.3923475f}; // ~100 Hz, 500 Hz, 3 kHz

    void Next(float* l, float* r, int n)
    {
        for(int i = 0; i < n; ++i)
        {
            float t = 0.0f;
            for(int j = 0; j < 3; ++j)
            {
                // magic-circle oscillator: stable, no renormalising needed
                const float cn = c[j] - k[j] * s[j];
                s[j] += k[j] * cn;
                c[j] = cn;
                t += s[j];
            }
            seed = seed * 1664525u + 1013904223u;
            const float nz = static_cast<float>(static_cast<int32_t>(seed)) * (1.0f / 2147483648.0f);
            l[i]           = 0.15f * t + 0.1f * nz;
            r[i]           = 0.12f * t - 0.08f * nz;
        }
    }
};

struct Workload
{
    pollen::dsp::Eq        eq;
    pollen::dsp::Multiband comp;
    pollen::dsp::Saturator sat;
    pollen::dsp::Limiter   lim;
    pollen::Engine         engine, engine_glt;
    pollen::dsp::glitch::Glitch glitch;
    float                  ring[2 * kRingFrames];
    Signal                 sig;
    float                  l[kBlock], r[kBlock], ol[kBlock], orr[kBlock];
    bool                   moving = false; // sweep EQ, thresholds and drive every block
    int                    block  = 0;
    pollen::EngineParams   p;

    void Init(const pollen::EngineParams& params)
    {
        p = params;
        eq.Init();
        comp.Init();
        sat.Init();
        lim.Init();
        engine.Init();
        // the glitch stages share one ring: only one stage runs after each Init
        glitch.Init(48000.0f, ring, kRingFrames, 2026u);
        glitch.Set(HeavyGlitch());
        engine_glt.Init();
        engine_glt.InitGlitch(ring, kRingFrames, 2026u);
        block = 0;
        Apply();
        eq.Snap();
        comp.Snap();
        sat.Snap();
        lim.Snap();
        engine.Snap();
        engine_glt.Snap();
    }

    void Apply()
    {
        eq.SetTarget(p.eq);
        comp.SetTarget(p.comp);
        sat.Set(p.sat);
        lim.Set(p.limiter);
        engine.Set(p);
        pollen::EngineParams pg = p;
        pg.glitch               = HeavyGlitch();
        engine_glt.Set(pg);
    }

    void Run(int stage)
    {
        if(moving)
        {
            // a slow triangle over 200 blocks: every parameter that redesigns keeps moving
            const int   ph = block % 200;
            const float u  = static_cast<float>(ph < 100 ? ph : 200 - ph) / 100.0f;
            pollen::EngineParams q = p;
            q.eq.bell_hz      = 200.0f + 4000.0f * u;
            q.eq.low_db       = 6.0f * u;
            q.eq.high_db      = -6.0f * u;
            q.comp.xover_lo_hz = 80.0f + 300.0f * u;
            q.comp.sc_hpf_hz   = 40.0f + 100.0f * u;
            q.comp.drive_db    = 12.0f * u;
            for(auto& b : q.comp.band)
                b.comp.threshold_db -= 6.0f * u;
            q.sat.drive_db     = 24.0f * u;
            q.limiter.drive_db = 6.0f + 6.0f * u;
            eq.SetTarget(q.eq);
            comp.SetTarget(q.comp);
            sat.Set(q.sat);
            lim.Set(q.limiter);
            engine.Set(q);
            q.glitch = HeavyGlitch();
            engine_glt.Set(q);
        }
        // the glitch: pressed on the first block and held, on a 120 BPM grid
        namespace g = pollen::dsp::glitch;
        g::GridIn grid;
        grid.beat = static_cast<double>(block) * kBlock / 24000.0;
        g::GateIn press;
        press.press = block == 0 ? 0 : -1;
        ++block;
        sig.Next(l, r, kBlock);
        switch(stage)
        {
            case kEq:
            {
                float* ch[2] = {l, r};
                eq.Process(ch, 2, kBlock);
                break;
            }
            case kComp: comp.Process(l, r, kBlock); break;
            case kSat: sat.Process(l, r, kBlock); break;
            case kLimiter: lim.Process(l, r, kBlock); break;
            case kGlitch: glitch.Process(l, r, kBlock, grid, press); break;
            case kEngineGlitch:
            {
                const float*         in[2]  = {l, r};
                float*               out[2] = {ol, orr};
                pollen::EngineMeters m;
                engine_glt.SetTiming(grid, press);
                engine_glt.Process(in, out, kBlock, m);
                break;
            }
            default:
            {
                const float*         in[2]  = {l, r};
                float*               out[2] = {ol, orr};
                pollen::EngineMeters m;
                engine.Process(in, out, kBlock, m);
                break;
            }
        }
    }
};
} // namespace profile
