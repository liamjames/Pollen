// Pollen DSP: 3-band Linkwitz-Riley crossover. Platform-free, header-only.
//
// Each split is LR4: two 2nd-order Butterworth sections (Q 1/sqrt 2) for the low-pass
// and two for the high-pass, all bilinear at the same corner. LP + HP is then exactly
// the 2nd-order allpass AP(f) (also in the bilinear domain), so:
//
//   low  = AP(f_hi) . LP(f_lo) x       allpass compensation for the upper split
//   mid  = LP(f_hi) . HP(f_lo) x
//   high = HP(f_hi) . HP(f_lo) x
//   low + mid + high = AP(f_hi) . AP(f_lo) x       flat magnitude, phase only
//
// 9 sections per channel, each a trapezoidal SVF (dsp/util/svf.h). Corners move
// smoothly: smoothed once per block in octaves, coefficients ramped across the block,
// as in the EQ.
#pragma once
#include "dsp/util/biquad.h"
#include "dsp/util/math.h"
#include "dsp/util/smooth.h"
#include "dsp/util/svf.h"

namespace pollen::dsp
{
namespace crossover
{
    constexpr float  kLoMinHz = 60.0f, kLoMaxHz = 500.0f;
    constexpr float  kHiMinHz = 1000.0f, kHiMaxHz = 10000.0f;
    constexpr double kQ       = 0.70710678118654752;
} // namespace crossover

class Crossover
{
  public:
    static constexpr int kMaxChannels = 2;
    enum Section
    {
        kLoLp, // LP(f_lo), twice
        kLoHp, // HP(f_lo), twice
        kHiLp, // LP(f_hi), twice
        kHiHp, // HP(f_hi), twice
        kHiAp, // AP(f_hi), once
        kNumDesigns
    };

    void Init(float sample_rate = kSampleRate, float smoothing_ms = 20.0f)
    {
        sample_rate_  = sample_rate;
        smoothing_ms_ = smoothing_ms;
        SetTarget(120.0f, 2500.0f);
        Snap();
        ResetState();
    }

    // Clamped to 60-500 Hz and 1-10 kHz.
    void SetTarget(float lo_hz, float hi_hz)
    {
        lo_oct_.target = std::log2(Clamp(lo_hz, crossover::kLoMinHz, crossover::kLoMaxHz));
        hi_oct_.target = std::log2(Clamp(hi_hz, crossover::kHiMinHz, crossover::kHiMaxHz));
    }
    void Snap()
    {
        lo_oct_.Snap();
        hi_oct_.Snap();
        DesignAll(coefs_);
    }
    void ResetState()
    {
        for(auto& ch : state_)
            for(auto& s : ch)
                s.Reset();
    }
    float LoHz() const { return std::exp2(lo_oct_.value); }
    float HiHz() const { return std::exp2(hi_oct_.value); }

    // Splits num_ch channels of n samples. in[] may alias low[].
    void Process(const float* const* in, float* const* low, float* const* mid, float* const* high, int num_ch, int n)
    {
        const float k     = BlockSmoothingCoef(smoothing_ms_, sample_rate_, n);
        const bool  lo_mv = lo_oct_.Step(k, 1e-4f);
        const bool  hi_mv = hi_oct_.Step(k, 1e-4f);
        Svf2Coefs   next[kNumDesigns];
        if(lo_mv || hi_mv)
            DesignAll(next);
        const bool moving = lo_mv || hi_mv;

        for(int c = 0; c < num_ch && c < kMaxChannels; ++c)
        {
            Svf2State* st = state_[c];
            float *      l = low[c], *m = mid[c], *h = high[c];
            for(int i = 0; i < n; ++i)
                h[i] = in[c][i];
            for(int i = 0; i < n; ++i)
                l[i] = h[i];
            Run(kLoLp, next, moving, st[0], l, n);
            Run(kLoLp, next, moving, st[1], l, n);
            Run(kHiAp, next, moving, st[2], l, n);
            Run(kLoHp, next, moving, st[3], h, n);
            Run(kLoHp, next, moving, st[4], h, n);
            for(int i = 0; i < n; ++i)
                m[i] = h[i];
            Run(kHiLp, next, moving, st[5], m, n);
            Run(kHiLp, next, moving, st[6], m, n);
            Run(kHiHp, next, moving, st[7], h, n);
            Run(kHiHp, next, moving, st[8], h, n);
        }
        if(moving)
            for(int i = 0; i < kNumDesigns; ++i)
                coefs_[i] = next[i];
    }

    const Svf2Coefs& Coefs(Section s) const { return coefs_[s]; }

  private:
    void Run(Section s, const Svf2Coefs* next, bool moving, Svf2State& st, float* buf, int n) const
    {
        if(moving)
            ProcessRamp(coefs_[s], next[s], st, buf, n);
        else
            ProcessBlock(coefs_[s], st, buf, n);
    }
    void DesignAll(Svf2Coefs* out) const
    {
        const double wl = HzToW(std::exp2(lo_oct_.value), sample_rate_);
        const double wh = HzToW(std::exp2(hi_oct_.value), sample_rate_);
        out[kLoLp]      = ToSvf2(rbj::Lowpass(wl, crossover::kQ));
        out[kLoHp]      = ToSvf2(rbj::Highpass(wl, crossover::kQ));
        out[kHiLp]      = ToSvf2(rbj::Lowpass(wh, crossover::kQ));
        out[kHiHp]      = ToSvf2(rbj::Highpass(wh, crossover::kQ));
        out[kHiAp]      = ToSvf2(rbj::Allpass(wh, crossover::kQ));
    }

    float         sample_rate_  = kSampleRate;
    float         smoothing_ms_ = 20.0f;
    BlockSmoother lo_oct_, hi_oct_;
    Svf2Coefs     coefs_[kNumDesigns];
    Svf2State     state_[kMaxChannels][9];
};

} // namespace pollen::dsp
