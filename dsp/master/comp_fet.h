// Pollen DSP: FET compressor character (1176-style behaviour, not a circuit model).
// Platform-free.
//
// Same shape as CompVca (level dB in, gain reduction dB out), same static curve and
// the same exact attack and release at their settings, plus:
//
//   programme-dependent release: a slow average of the recent gain reduction, h
//     (2 s), stretches the release: tau = RELEASE x (1 + h / 6 dB), up to 4x. h builds
//     only while the detector is attacking or holding, so a release doesn't lengthen
//     itself. Short peaks recover at the set speed; long stretches of compression
//     recover slowly.
//   gain-element colour: the multiband wrapper runs the band's audio through
//     FetColour() below, an asymmetric soft clip, with an amount ColourAmount(gr) that
//     rises with the gain reduction (0 at none, as the square root, to kColourMax at kColourDb), and removes
//     the DC it adds. The detector reads instantaneous level, so a fast release also
//     leaves ripple on the gain, which is distortion too.
//
// The feedback topology of the original isn't copied literally. With the curve
// rewritten for the output level it has the same static curve, but its attack and
// release run faster than their settings by about the ratio; compensated for that, it
// is the feed-forward detector above the knee. So the detector is feed-forward, and
// the FET's sound comes from the release behaviour and the colour.
#pragma once
#include <cmath>
#include "dsp/master/comp_vca.h"
#include "dsp/util/math.h"

namespace pollen::dsp
{
namespace fet
{
    constexpr float kHistoryMs   = 2000.0f; // the slow average of gain reduction
    constexpr float kHistoryDb   = 6.0f;    // h at which the release is twice as long
    constexpr float kMaxStretch  = 4.0f;
    constexpr float kColourDb    = 20.0f;  // gain reduction for full colour
    constexpr float kColourMax   = 0.22f;  // blend of the clipped signal at full colour
    constexpr float kColourBias  = 0.35f;  // asymmetry of the gain element
    constexpr float kColourDrive = 1.5f;   // band level into the element's curve

    // Colour amount for a gain reduction in dB: rises as the square root, as the FET's
    // channel resistance turns non-linear as soon as it starts to conduct, and keeps
    // rising to kColourDb as it carries more of the divider.
    inline float ColourAmount(float gr_db)
    {
        const float x = std::fmin(std::fmax(gr_db * (1.0f / kColourDb), 0.0f), 1.0f);
        return kColourMax * std::sqrt(x);
    }

    inline float S(float v) { return v / std::sqrt(1.0f + v * v); }

    // The gain element: y + a (C(y) - y), C an asymmetric soft clip with unity slope at
    // 0. Returns the added part, a (C(y) - y); the caller removes its DC.
    inline float FetColour(float y, float a)
    {
        const float b = kColourBias, d = kColourDrive;
        const float q = 1.0f + b * b, inv_slope = q * std::sqrt(q);
        const float c = (S(d * y + b) - S(b)) * inv_slope / d;
        return a * (c - y);
    }
} // namespace fet

class CompFet
{
  public:
    // Not constexpr: static instances go to .bss, set up by Init().
    CompFet() {}

    void Init(float sample_rate = kSampleRate)
    {
        sample_rate_ = sample_rate;
        k_param_     = comp::TimeCoef(10.0f, sample_rate);
        k_h_         = comp::TimeCoef(fet::kHistoryMs, sample_rate);
        attack_ms_ = release_ms_ = -1.0f;
        Set(CompSettings{});
        SnapParams();
        Reset();
    }

    void Set(const CompSettings& s)
    {
        threshold_t_ = Clamp(s.threshold_db, -48.0f, 0.0f);
        slope_t_     = 1.0f - 1.0f / Clamp(s.ratio, 1.0f, 50.0f);
        knee_t_      = Clamp(s.knee_db, 0.0f, 24.0f);
        const float a = Clamp(s.attack_ms, 0.1f, 100.0f), r = Clamp(s.release_ms, 10.0f, 3000.0f);
        if(a != attack_ms_)
        {
            attack_ms_ = a;
            k_a_       = comp::TimeCoef(a, sample_rate_);
        }
        if(r != release_ms_)
        {
            release_ms_ = r;
            k_r_        = comp::TimeCoef(r, sample_rate_);
        }
    }
    void SetOffset(float offset_db) { offset_t_ = offset_db; }
    void SnapParams()
    {
        offset_    = offset_t_;
        threshold_ = threshold_t_;
        slope_     = slope_t_;
        knee_      = knee_t_;
    }
    void  Reset(float gr_db = 0.0f) { y_ = gr_db; h_ = 0.0f; }
    float State() const { return y_; }

    void Process(const float* level_db, float* gr_db, int n)
    {
        if(offset_ == offset_t_ && threshold_ == threshold_t_ && slope_ == slope_t_ && knee_ == knee_t_)
            Run<false>(level_db, gr_db, n);
        else
        {
            Run<true>(level_db, gr_db, n);
            comp::SnapTo(offset_, offset_t_, comp::kSnapDb);
            comp::SnapTo(threshold_, threshold_t_, comp::kSnapDb);
            comp::SnapTo(slope_, slope_t_, comp::kSnapSlope);
            comp::SnapTo(knee_, knee_t_, comp::kSnapDb);
        }
    }

  private:
    template <bool kMove>
    void Run(const float* level_db, float* gr_db, int n)
    {
        float       o = offset_, t = threshold_, s = slope_, w = knee_, y = y_, h = h_;
        const float k = k_param_, ka = k_a_, kr = k_r_, kh = k_h_;
        for(int i = 0; i < n; ++i)
        {
            if constexpr(kMove)
            {
                o += (offset_t_ - o) * k;
                t += (threshold_t_ - t) * k;
                s += (slope_t_ - s) * k;
                w += (knee_t_ - w) * k;
            }
            const float g = comp::CurveGr(level_db[i] + o - t, s, w);
            if(g > y)
            {
                h += (y - h) * kh;
                y += (g - y) * ka;
            }
            else
            {
                // history builds only while compressing, and never stands above y
                h += (y < h ? (y - h) * kh : 0.0f);
                // release stretched by the recent history (k ~ 1 / (tau fs) for tau >= 10 ms)
                float stretch = 1.0f + h * (1.0f / fet::kHistoryDb);
                stretch       = stretch > fet::kMaxStretch ? fet::kMaxStretch : stretch;
                y += (g - y) * (kr / stretch);
            }
            gr_db[i] = y;
        }
        offset_    = o;
        threshold_ = t;
        slope_     = s;
        knee_      = w;
        y_         = y;
        h_         = h;
    }

    float sample_rate_ = kSampleRate;
    float k_param_ = 0.0f, k_h_ = 0.0f;
    float offset_ = 0.0f, offset_t_ = 0.0f;
    float threshold_ = 0.0f, slope_ = 0.0f, knee_ = 0.0f;
    float threshold_t_ = 0.0f, slope_t_ = 0.0f, knee_t_ = 0.0f;
    float attack_ms_ = -1.0f, release_ms_ = -1.0f, k_a_ = 0.0f, k_r_ = 0.0f;
    float y_ = 0.0f, h_ = 0.0f;
};

} // namespace pollen::dsp
