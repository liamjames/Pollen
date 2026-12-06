// Pollen DSP: OPTO compressor character (LA-2A-style T4B cell: behaviour, not a circuit).
// Platform-free.
//
// Same shape as CompVca: detector level in dB in, gain reduction in dB out.
//
//   light:   the level above THRESHOLD drives the cell's conductance target,
//              c_t = (A / A_T)^s,   A = 10^(level/20), A_T = 10^(threshold/20),
//            with s = 1 - 1/RATIO (RATIO sets how hard the cell is lit: about 3:1 is the
//            LA-2A's COMPRESS, 10:1 and up its LIMIT).
//   gain:    the cell is the lower leg of a divider, so gr = 20 log10(1 + c). There is no
//            ratio or knee as such: gr is 6 dB at the threshold, rises from nothing
//            below it, and approaches the slope s above it (a wide soft knee).
//   cell:    the conductance is two stores, c = c_fast + c_slow, sharing the target
//            (kSlowShare of it in the slow store). Both charge with the attack (~10 ms).
//            On release the fast store empties in kFastMs and the slow one in 0.5-5 s,
//            so gain reduction drops to about half quickly, then creeps back.
//   memory:  m follows the conductance slowly (rising over kMemRiseMs, falling over
//            kMemFallMs). The slow store's release time grows with m, so the longer and
//            harder the cell has been lit, the slower it recovers (after Parker &
//            D'Angelo's vactrol model, where the rates depend on state and history).
//
//   colour:  the multiband wrapper adds the soft second harmonic of the tube make-up
//            stage (TubeColour below), at a fixed amount.
//
// ATTACK, RELEASE and KNEE are fixed by the character and ignored here.
#pragma once
#include <cmath>
#include "dsp/master/comp_vca.h"
#include "dsp/util/fastmath.h"
#include "dsp/util/math.h"

namespace pollen::dsp
{
namespace opto
{
    constexpr float kAttackMs   = 12.0f;   // conductance charge (gr reaches 63% in ~6-12 ms)
    constexpr float kFastMs     = 60.0f;   // fast store release
    constexpr float kSlowShare  = 0.3f;    // share of the conductance in the slow store
    constexpr float kSlowMinMs  = 500.0f;  // slow store release, no history
    constexpr float kSlowMaxMs  = 5000.0f; // slow store release, full history
    constexpr float kMemRiseMs  = 4000.0f;
    constexpr float kMemFallMs  = 15000.0f;
    constexpr float kMemFull    = 4.0f;    // conductance (14 dB gr) for full history
    constexpr float kMaxCond    = 1000.0f; // 60 dB gr: keeps the state finite

    // The tube make-up stage's colour: the added part a S(y)^2, S(y) = y / sqrt(1 + y^2),
    // a bounded square, so mostly second harmonic (about -35 dB at a -6 dBFS band level). The
    // caller removes its DC.
    constexpr float kTubeAmount = 0.07f;
    inline float    TubeColour(float y, float a)
    {
        const float s2 = y * y / (1.0f + y * y);
        return a * s2;
    }

    // The static curve, in double, for tests and the UI's transfer-curve panel.
    inline double StaticGr(double level_db, double threshold_db, double ratio)
    {
        const double s = 1.0 - 1.0 / ratio;
        return 20.0 * std::log10(1.0 + std::pow(10.0, s * (level_db - threshold_db) / 20.0));
    }
} // namespace opto

class CompOpto
{
  public:
    // Not constexpr: static instances go to .bss, set up by Init().
    CompOpto() {}

    void Init(float sample_rate = kSampleRate)
    {
        sample_rate_ = sample_rate;
        k_param_     = comp::TimeCoef(10.0f, sample_rate);
        k_attack_    = comp::TimeCoef(opto::kAttackMs, sample_rate);
        k_fast_      = comp::TimeCoef(opto::kFastMs, sample_rate);
        k_mem_rise_  = comp::TimeCoef(opto::kMemRiseMs, sample_rate);
        k_mem_fall_  = comp::TimeCoef(opto::kMemFallMs, sample_rate);
        // 1/tau of the slow store, per sample, at no and at full history
        r_slow_min_ = 1000.0f / (opto::kSlowMaxMs * sample_rate);
        r_slow_max_ = 1000.0f / (opto::kSlowMinMs * sample_rate);
        Set(CompSettings{});
        SnapParams();
        Reset();
    }

    void Set(const CompSettings& s)
    {
        threshold_t_ = Clamp(s.threshold_db, -48.0f, 0.0f);
        slope_t_     = 1.0f - 1.0f / Clamp(s.ratio, 1.0f, 50.0f);
    }
    void SetOffset(float offset_db) { offset_t_ = offset_db; }
    void SnapParams()
    {
        offset_    = offset_t_;
        threshold_ = threshold_t_;
        slope_     = slope_t_;
    }
    // Starts the cell at a given gain reduction, with no history.
    void Reset(float gr_db = 0.0f)
    {
        const float c = gr_db > 0.0f ? std::pow(10.0f, gr_db * 0.05f) - 1.0f : 0.0f;
        slow_         = c * opto::kSlowShare;
        fast_         = c - slow_;
        mem_          = 0.0f;
        y_            = gr_db > 0.0f ? gr_db : 0.0f;
    }
    float State() const { return y_; }

    void Process(const float* level_db, float* gr_db, int n)
    {
        if(offset_ == offset_t_ && threshold_ == threshold_t_ && slope_ == slope_t_)
            Run<false>(level_db, gr_db, n);
        else
        {
            Run<true>(level_db, gr_db, n);
            comp::SnapTo(offset_, offset_t_, comp::kSnapDb);
            comp::SnapTo(threshold_, threshold_t_, comp::kSnapDb);
            comp::SnapTo(slope_, slope_t_, comp::kSnapSlope);
        }
    }

  private:
    template <bool kMove>
    void Run(const float* level_db, float* gr_db, int n)
    {
        float       o = offset_, t = threshold_, s = slope_;
        float       cf = fast_, cs = slow_, m = mem_;
        const float k = k_param_, ka = k_attack_, kf = k_fast_;
        const float share = opto::kSlowShare;
        for(int i = 0; i < n; ++i)
        {
            if constexpr(kMove)
            {
                o += (offset_t_ - o) * k;
                t += (threshold_t_ - t) * k;
                s += (slope_t_ - s) * k;
            }
            // light: c_t = 10^(s (level - threshold) / 20), floored where it no longer matters
            const float e  = s * (level_db[i] + o - t);
            float       ct = e > -80.0f ? FastDbToLin(e) : 0.0f;
            ct             = ct > opto::kMaxCond ? opto::kMaxCond : ct;
            const float tf = ct * (1.0f - share), ts = ct * share;
            cf += (tf - cf) * (tf > cf ? ka : kf);
            if(ts > cs)
                cs += (ts - cs) * ka;
            else
            {
                const float h = m * (1.0f / opto::kMemFull);
                const float r = r_slow_max_ + (r_slow_min_ - r_slow_max_) * (h > 1.0f ? 1.0f : h);
                cs += (ts - cs) * r;
            }
            const float c = cf + cs;
            m += (c - m) * (c > m ? k_mem_rise_ : k_mem_fall_);
            gr_db[i] = FastLinToDb(1.0f + c);
        }
        offset_    = o;
        threshold_ = t;
        slope_     = s;
        fast_      = cf;
        slow_      = cs;
        mem_       = m;
        y_         = n > 0 ? gr_db[n - 1] : y_;
    }

    float sample_rate_ = 0.0f;
    float k_param_ = 0.0f, k_attack_ = 0.0f, k_fast_ = 0.0f, k_mem_rise_ = 0.0f, k_mem_fall_ = 0.0f;
    float r_slow_min_ = 0.0f, r_slow_max_ = 0.0f;
    float offset_ = 0.0f, offset_t_ = 0.0f, threshold_ = 0.0f, threshold_t_ = 0.0f;
    float slope_ = 0.0f, slope_t_ = 0.0f;
    float fast_ = 0.0f, slow_ = 0.0f, mem_ = 0.0f, y_ = 0.0f;
};

} // namespace pollen::dsp
