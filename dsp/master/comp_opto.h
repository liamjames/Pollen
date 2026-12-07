// Pollen DSP: OPTO compressor character (LA-2A-style T4B cell: behaviour, not a circuit).
// Platform-free.
//
// Same shape and the same user settings as CompVca: THRESHOLD, RATIO and KNEE set the
// static curve (comp::CurveGr, identical to the VCA's), ATTACK and RELEASE set the cell's
// times. The character is in how the cell gets there:
//
//   cell:    the gain comes from a light-dependent resistor in a divider, so gain
//            reduction is gr = 20 log10(1 + c) of the cell's conductance c. The static
//            curve's reduction g sets the conductance target c_t = 10^(g/20) - 1, and the
//            cell's dynamics run on c, not on dB. Charging (ATTACK) and emptying (RELEASE)
//            exponentially in conductance makes the dB trajectory depth-dependent: deep
//            reduction arrives sooner than the setting and lets go slowly at first, then
//            faster, the opto "breathing".
//   stores:  the conductance is two stores, c = c_fast + c_slow, sharing the target
//            (kSlowShare of it in the slow store). Both charge with ATTACK. On release the
//            fast store empties with RELEASE and the slow one kSlowMinX to kSlowMaxX times
//            slower (at most kSlowCapMs), so reduction drops to about half quickly, then
//            creeps back.
//   memory:  m follows the conductance slowly (rising over kMemRiseMs, falling over
//            kMemFallMs). The slow store's release stretches with m, so the longer and
//            harder the cell has been lit, the slower it recovers (after Parker &
//            D'Angelo's vactrol model, where the rates depend on state and history).
//   colour:  the multiband wrapper adds the soft second harmonic of the tube make-up
//            stage (TubeColour below), at a fixed amount.
#pragma once
#include <cmath>
#include "dsp/master/comp_vca.h"
#include "dsp/util/fastmath.h"
#include "dsp/util/math.h"

namespace pollen::dsp
{
namespace opto
{
    constexpr float kSlowShare  = 0.3f;     // share of the conductance in the slow store
    constexpr float kSlowMinX   = 8.0f;     // slow store release / RELEASE, no history
    constexpr float kSlowMaxX   = 80.0f;    // and with full history
    constexpr float kSlowCapMs  = 10000.0f; // the slow store's longest release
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
        k_mem_rise_  = comp::TimeCoef(opto::kMemRiseMs, sample_rate);
        k_mem_fall_  = comp::TimeCoef(opto::kMemFallMs, sample_rate);
        attack_ms_ = release_ms_ = -1.0f;
        Set(CompSettings{});
        SnapParams();
        Reset();
    }

    // Clamps to the documented ranges (as CompVca).
    void Set(const CompSettings& s)
    {
        threshold_t_ = Clamp(s.threshold_db, -48.0f, 0.0f);
        slope_t_     = 1.0f - 1.0f / Clamp(s.ratio, 1.0f, 50.0f);
        knee_t_      = Clamp(s.knee_db, 0.0f, 24.0f);
        const float a = Clamp(s.attack_ms, 0.1f, 100.0f), r = Clamp(s.release_ms, 10.0f, 3000.0f);
        if(a != attack_ms_)
        {
            attack_ms_ = a;
            k_attack_  = comp::TimeCoef(a, sample_rate_);
        }
        if(r != release_ms_)
        {
            release_ms_ = r;
            k_fast_     = comp::TimeCoef(r, sample_rate_);
            // 1/tau of the slow store, per sample, at no and at full history
            const float lo = std::fmin(r * opto::kSlowMinX, opto::kSlowCapMs);
            const float hi = std::fmin(r * opto::kSlowMaxX, opto::kSlowCapMs);
            r_slow_max_    = 1000.0f / (lo * sample_rate_);
            r_slow_min_    = 1000.0f / (hi * sample_rate_);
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
        float       o = offset_, t = threshold_, s = slope_, w = knee_;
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
                w += (knee_t_ - w) * k;
            }
            // the static curve's reduction, as the conductance that gives it
            const float g  = comp::CurveGr(level_db[i] + o - t, s, w);
            float       ct = g > 0.0f ? FastDbToLin(g) - 1.0f : 0.0f;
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
        knee_      = w;
        fast_      = cf;
        slow_      = cs;
        mem_       = m;
        y_         = n > 0 ? gr_db[n - 1] : y_;
    }

    float sample_rate_ = 0.0f;
    float k_param_ = 0.0f, k_attack_ = 0.0f, k_fast_ = 0.0f, k_mem_rise_ = 0.0f, k_mem_fall_ = 0.0f;
    float attack_ms_ = 0.0f, release_ms_ = 0.0f;
    float r_slow_min_ = 0.0f, r_slow_max_ = 0.0f;
    float offset_ = 0.0f, offset_t_ = 0.0f, threshold_ = 0.0f, threshold_t_ = 0.0f;
    float slope_ = 0.0f, slope_t_ = 0.0f, knee_ = 0.0f, knee_t_ = 0.0f;
    float fast_ = 0.0f, slow_ = 0.0f, mem_ = 0.0f, y_ = 0.0f;
};

} // namespace pollen::dsp
