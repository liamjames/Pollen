// Pollen DSP: VCA compressor (clean bus compressor: a VCA with an RMS detector, as the
// THAT 2180 + 2252 / dbx designs). Platform-free.
//
//   RMS detector: the level is the true RMS of the detector signal over a fixed
//     averaging time (kRmsMs, the detector's averaging capacitor; not a user setting),
//     read 3 dB up so a steady sine reads its peak level: THRESHOLD means the same on a
//     steady tone as on the FET and OPTO, which follow the instantaneous peak. Short
//     transients read low, so they pass before the gain moves, and the gain carries
//     less of the waveform's ripple: the VCA's smooth "glue" against the FET's grab.
//
// Then feed-forward, log domain, after Giannoulis, Massberg & Reiss, "Digital Dynamic
// Range Compressor Design: A Tutorial and Analysis" (JAES 2012):
//
//   gain computer (soft knee W, slope s = 1 - 1/R, d = level - threshold):
//     2d < -W        gr = 0
//     |2d| <= W      gr = s (d + W/2)^2 / (2W)
//     2d > W         gr = s d
//   level detector: smooth branching one-pole on gr, attack when gr rises, release
//   when it falls, so the attack and release times are exact time constants.
//
// Works on levels and gain reduction in dB, one sample at a time; the multiband
// wrapper feeds it detector levels and applies the gain. Threshold, slope and knee
// are smoothed per sample (10 ms) so moving them cannot click.
//
// The FET and OPTO characters (comp_fet.h, comp_opto.h) share this shape: level dB in,
// gr dB out.
#pragma once
#include <cmath>
#include "dsp/util/fastmath.h"
#include "dsp/util/math.h"

namespace pollen::dsp
{
struct CompSettings
{
    float threshold_db = -12.0f; // -48..0
    float ratio        = 4.0f;   // 1..50 (50 reads as "infinite")
    float knee_db      = 6.0f;   // 0..24
    float attack_ms    = 10.0f;  // 0.1..100
    float release_ms   = 150.0f; // 10..3000
    float makeup_db    = 0.0f;   // -12..24 (applied by the wrapper)
};

namespace comp
{
    // The static curve, in double, for tests and the UI's transfer-curve panel.
    inline double StaticGr(double level_db, double threshold_db, double ratio, double knee_db)
    {
        const double s = 1.0 - 1.0 / ratio, d = level_db - threshold_db;
        if(2.0 * d > knee_db)
            return s * d;
        if(2.0 * d < -knee_db || knee_db <= 0.0)
            return 0.0;
        const double u = d + 0.5 * knee_db;
        return s * u * u / (2.0 * knee_db);
    }

    // The same curve per sample in float (d = level - threshold, s = slope, w = knee).
    inline float CurveGr(float d, float s, float w)
    {
        if(2.0f * d > w)
            return s * d;
        if(2.0f * d < -w || w <= 0.0f)
            return 0.0f;
        const float u = d + 0.5f * w;
        return s * u * u / (2.0f * w);
    }

    // The detectors smooth their settings with 10 ms one-poles, per sample. A one-pole in
    // float stops short of its target (by up to 0.5 ulp / k, about 240 ulp), so at the end
    // of each block a setting this close jumps the rest of the way; once all have, the
    // detector runs without stepping them. The gain then moves by at most ~0.005 dB,
    // through the attack/release smoothing.
    constexpr float kSnapDb    = 2e-3f; // offset, threshold, knee (dB)
    constexpr float kSnapSlope = 1e-4f; // 1 - 1/ratio
    inline void     SnapTo(float& v, float target, float eps)
    {
        if(std::fabs(target - v) < eps)
            v = target;
    }

    // The VCA's RMS averaging time, and the reading's offset: 10 log10(2), so a sine's
    // RMS reads as its peak.
    constexpr float kRmsMs   = 10.0f;
    constexpr float kSineRms = 3.01029996f;

    // One-pole step k = 1 - exp(-1/(tau fs)), via expm1 so long times keep their
    // precision in float (1 - k is within an ulp or two of 1 at 3 s).
    inline float TimeCoef(float ms, float sample_rate)
    {
        return -std::expm1(-1000.0f / (ms * sample_rate));
    }
} // namespace comp

class CompVca
{
  public:
    // Not constexpr: static instances go to .bss, set up by Init().
    CompVca() {}

    void Init(float sample_rate = kSampleRate)
    {
        sample_rate_ = sample_rate;
        k_param_     = comp::TimeCoef(10.0f, sample_rate);
        attack_ms_ = release_ms_ = -1.0f;
        SetRms(comp::kRmsMs);
        Set(CompSettings{});
        SnapParams();
        Reset();
    }

    // Clamps to the documented ranges.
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
    // Added to every level (the multiband's DRIVE), smoothed like the threshold.
    void SetOffset(float offset_db) { offset_t_ = offset_db; }
    void SnapParams()
    {
        offset_    = offset_t_;
        threshold_ = threshold_t_;
        slope_     = slope_t_;
        knee_      = knee_t_;
    }
    // The RMS detector's averaging time (part of the character, fixed at kRmsMs; 0 reads
    // the instantaneous level, which the tests use to check the gain smoothing alone).
    void SetRms(float ms) { k_rms_ = ms > 0.0f ? comp::TimeCoef(ms, sample_rate_) : 0.0f; }
    // Detector state, in dB of gain reduction (to hand over from another detector). The
    // RMS average starts from the next level it reads.
    void Reset(float gr_db = 0.0f)
    {
        y_      = gr_db;
        p_      = 0.0f;
        p_live_ = false;
    }
    float State() const { return y_; }

    // level_db[i] -> gr_db[i] (>= 0).
    void Process(const float* level_db, float* gr_db, int n)
    {
        const bool still = offset_ == offset_t_ && threshold_ == threshold_t_ && slope_ == slope_t_ && knee_ == knee_t_;
        const bool rms   = k_rms_ > 0.0f;
        if(still)
            rms ? Run<false, true>(level_db, gr_db, n) : Run<false, false>(level_db, gr_db, n);
        else
        {
            rms ? Run<true, true>(level_db, gr_db, n) : Run<true, false>(level_db, gr_db, n);
            comp::SnapTo(offset_, offset_t_, comp::kSnapDb);
            comp::SnapTo(threshold_, threshold_t_, comp::kSnapDb);
            comp::SnapTo(slope_, slope_t_, comp::kSnapSlope);
            comp::SnapTo(knee_, knee_t_, comp::kSnapDb);
        }
    }

  private:
    template <bool kMove, bool kRms>
    void Run(const float* level_db, float* gr_db, int n)
    {
        float       o = offset_, t = threshold_, s = slope_, w = knee_, y = y_, p = p_;
        const float k = k_param_, ka = k_a_, kr = k_r_, kp = k_rms_;
        for(int i = 0; i < n; ++i)
        {
            if constexpr(kMove)
            {
                o += (offset_t_ - o) * k;
                t += (threshold_t_ - t) * k;
                s += (slope_t_ - s) * k;
                w += (knee_t_ - w) * k;
            }
            float level = level_db[i];
            if constexpr(kRms)
            {
                // mean square, sine-calibrated: 2 x^2 = 10^((2 L + 6.02) / 20)
                const float x2 = FastDbToLin(2.0f * level + 2.0f * comp::kSineRms);
                if(!p_live_)
                {
                    p       = x2;
                    p_live_ = true;
                }
                p += (x2 - p) * kp;
                level = 0.5f * FastLinToDb(p);
            }
            const float g = comp::CurveGr(level + o - t, s, w);
            y += (g - y) * (g > y ? ka : kr);
            gr_db[i]      = y;
        }
        offset_    = o;
        threshold_ = t;
        slope_     = s;
        knee_      = w;
        y_         = y;
        p_         = p;
    }

    float sample_rate_ = kSampleRate;
    float k_param_     = 0.0f;
    float offset_ = 0.0f, offset_t_ = 0.0f;
    float threshold_ = 0.0f, slope_ = 0.0f, knee_ = 0.0f;
    float threshold_t_ = 0.0f, slope_t_ = 0.0f, knee_t_ = 0.0f;
    float attack_ms_ = -1.0f, release_ms_ = -1.0f, k_a_ = 0.0f, k_r_ = 0.0f;
    float y_ = 0.0f, k_rms_ = 0.0f, p_ = 0.0f;
    bool  p_live_ = false;
};

} // namespace pollen::dsp
