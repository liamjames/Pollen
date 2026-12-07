// Pollen DSP: mastering saturation, 4x oversampled. Platform-free.
//
// Wet path, per block:
//   pre-emphasis (TAPE) -> up 4x -> curve (per type) -> down 4x -> de-emphasis, head
//   bump (TAPE) -> DC blocker
// then out = (dry + MIX (wet - dry)) x OUTPUT, with dry delayed by Latency() samples
// (the oversampler's, a whole number) so MIX never comb-filters.
//
// Every curve is built on the algebraic sigmoid S(v) = v / sqrt(1 + v^2), run with
// first-order antiderivative anti-aliasing (ADAA) on top of the 4x oversampling: with
// F(v) = sqrt(1 + v^2),
//     y = (F(a) - F(b)) / (a - b) = (a + b) / (F(a) + F(b))
// which is exact, has no cancellation, and needs no branch for a == b. ADAA filters
// the curve's harmonics before they fold (4x alone lets the 13th harmonic of 15 kHz
// land on 3 kHz). For small signals it is a 2-sample average at 192 kHz: half a sample
// of delay and cos(pi f / 192k) of droop. A second 2-sample average makes the delay
// exactly one 192 kHz sample (the oversampler pads one less, so the total stays whole),
// and a 7-tap zero-phase FIR at 48 kHz (tools/adaa_comp.py) takes out the cos^2 droop
// to within 0.02 dB at 20 kHz. Latency() = 37 + 3 = 40 samples.
//
// Curves are normalised to unity gain for small signals: wet = (K / g) S(g x / K),
// with g the DRIVE gain and K = 4 the headroom: at 24 dB a 0 dBFS peak goes 4x into
// the curve. Up to 24 dB, DRIVE changes how hard peaks are rounded, not the level of
// quiet material. Past 24 dB (to 48, the knob's extreme end) the compensation stays at
// 24 dB's: wet = (K / g24) S(g x / K), so the extra drive is gain into a fixed ceiling
// of K / g24 (-12 dBFS) and quiet material is pushed into the curve too, up to a
// near-square wave at 48 dB. The two meet exactly at 24 dB (the same arithmetic below).
//
//   TAPE         +3 dB high shelf at 3 kHz before the curve and its exact inverse
//                after (highs saturate first), symmetric curve (odd harmonics), head
//                bump +2 dB at 70 Hz. (No hysteresis: a smooth play operator stalls
//                at low levels, which a mastering stage must not do.)
//   TRANSFORMER  below 120 Hz the curve is driven 6 dB harder, above it 12 dB softer;
//                a fixed bias makes the curve asymmetric (even harmonics).
//   TUBE         asymmetric curve whose bias rises with the programme (envelope 20 ms
//                up, 300 ms down): louder passages get more second harmonic.
//
// Moves: DRIVE (2 x 5 ms, per 4x sample), MIX and OUTPUT (2 x 5 ms), emphasis and
// head bump (smoothed in dB, coefficients ramped) are click-free; a TYPE change
// crossfades the curves over 20 ms (raised cosine).
#pragma once
#include <cmath>
#include "dsp/master/eq.h"
#include "dsp/util/math.h"
#include "dsp/util/oversampler.h"
#include "dsp/util/smooth.h"
#include "dsp/util/svf.h"

namespace pollen::dsp
{
enum class SatType
{
    kTape,
    kTransformer,
    kTube,
};
constexpr int kNumSatTypes = 3;

struct SaturatorSettings
{
    SatType type      = SatType::kTape;
    float   drive_db  = 0.0f; // 0..48 (the SATURATION knob); past 24, gain into a fixed ceiling
    float   mix       = 1.0f; // 0..1
    float   output_db = 0.0f; // -12..+12
};

namespace sat
{
    constexpr float kHeadroom = 4.0f;
    constexpr float kMaxDriveDb = 48.0f, kLevelledDb = 24.0f; // compensated up to kLevelledDb
    constexpr float kEmphHz = 3000.0f, kEmphDb = 3.0f;
    constexpr float kBumpHz = 70.0f, kBumpDb = 2.0f, kBumpQ = 0.9f;
    constexpr float kXfHz = 120.0f, kXfLoGain = 2.0f, kXfHiGain = 0.25f, kXfBias = 0.3f;
    constexpr float kTubeBias = 0.15f, kTubeBiasMax = 0.6f, kTubeAttackMs = 20.0f, kTubeReleaseMs = 300.0f;
    constexpr float kDcHz = 2.0f;
    constexpr float kTypeFadeMs = 20.0f, kGainMs = 5.0f, kFilterMs = 8.0f;

    // Zero-phase droop correction for the two 192 kHz averages, cos^2(pi f / 192k), at
    // 48 kHz (least squares to 20.5 kHz, tools/adaa_comp.py): within 0.017 dB to 20 kHz.
    constexpr int   kCompTaps = 7, kCompDelay = 3;
    constexpr float kComp[kCompTaps] = {-0.00193542929f, 0.00678797354f, -0.0312873019f, 1.05206826f,
                                        -0.0312873019f,  0.00678797354f, -0.00193542929f};

    inline float S(float v) { return v / std::sqrt(1.0f + v * v); }
    // 1 / S'(b), S'(b) = (1 + b^2)^-3/2
    inline float InvSlope(float b)
    {
        const float q = 1.0f + b * b;
        return q * std::sqrt(q);
    }

    // Type t's curve at drive_db for a slowly moving input x, as the SAT page's panel
    // draws it: the same normalisation as the running curve (small signals at unity up
    // to kLevelledDb). TRANSFORMER shows its low branch (which carries DC), TUBE its
    // resting bias. Not used by the audio path.
    inline float StaticCurve(SatType t, float x, float drive_db)
    {
        const float K  = kHeadroom;
        const float g  = DbToGain(drive_db);
        const float lv = DbToGain(drive_db < kLevelledDb ? drive_db : kLevelledDb);
        switch(t)
        {
            case SatType::kTape: return (K / lv) * S(g * x / K);
            case SatType::kTransformer:
                return (K / (lv * kXfLoGain)) * (S(g * kXfLoGain * x / K + kXfBias) - S(kXfBias)) * InvSlope(kXfBias);
            case SatType::kTube:
            default: return (K / lv) * (S(g * x / K + kTubeBias) - S(kTubeBias)) * InvSlope(kTubeBias);
        }
    }

    // First-order ADAA of S: one sqrt per sample.
    struct Adaa
    {
        float u = 0.0f, f = 0.0f; // f = 0 at start: the first Step() is then exactly S(v)
        float Step(float v)
        {
            const float fv = std::sqrt(1.0f + v * v);
            const float y  = (v + u) / (fv + f);
            u              = v;
            f              = fv;
            return y;
        }
        void Reset(float v)
        {
            u = v;
            f = std::sqrt(1.0f + v * v);
        }
    };

    // Exact inverse of a first-order design (zero inside the unit circle).
    inline BiquadDesign InverseFirstOrder(const BiquadDesign& d)
    {
        return {1.0 / d.b0, d.a1 / d.b0, 0.0, d.b1 / d.b0, 0.0};
    }
    // First-order high-pass, for the DC blocker.
    inline BiquadDesign DcBlocker(double w)
    {
        const double a = std::exp(-w), c = 0.5 * (1.0 + a);
        return {c, -c, 0.0, -a, 0.0};
    }
} // namespace sat

class Saturator
{
  public:
    using Os                       = Oversampler4xT<1>;
    static constexpr int kMaxBlock = Os::kMaxBlock;
    static_assert((Os::kDelay192 + 1) % 4 == 0, "curve delay + oversampler must be whole 48 kHz samples");

    // Not constexpr on purpose: a static instance is then zeroed in .bss and set up by
    // Init(), rather than stored whole in .data (flash and RAM).
    Saturator() {}

    void Init(float sample_rate = kSampleRate)
    {
        fs_       = sample_rate;
        k_gain_   = BlockSmoothingCoef(sat::kGainMs, fs_, 1);
        k_drive_  = BlockSmoothingCoef(sat::kGainMs, 4.0f * fs_, 1);
        k_xf_lp_  = 1.0f - std::exp(-2.0f * kPi * sat::kXfHz / (4.0f * fs_));
        k_tube_a_ = BlockSmoothingCoef(sat::kTubeAttackMs, 4.0f * fs_, 1);
        k_tube_r_ = BlockSmoothingCoef(sat::kTubeReleaseMs, 4.0f * fs_, 1);
        fade_len_ = static_cast<int>(sat::kTypeFadeMs * 0.001f * 4.0f * fs_);
        dc_       = ToSvf1(sat::DcBlocker(HzToW(sat::kDcHz, fs_)));
        g_cap_    = DbToGain(sat::kLevelledDb);
        xf_sb_    = sat::S(sat::kXfBias);
        xf_is_    = sat::InvSlope(sat::kXfBias);
        Set(SaturatorSettings{});
        type_ = old_type_ = target_type_;
        fade_pos_         = fade_len_;
        Snap();
        Reset();
    }

    // Clamps to the documented ranges.
    void Set(const SaturatorSettings& s)
    {
        drive_t_ = DbToGain(Clamp(s.drive_db, 0.0f, sat::kMaxDriveDb));
        mix_t_   = Clamp(s.mix, 0.0f, 1.0f);
        out_t_   = DbToGain(Clamp(s.output_db, -12.0f, 12.0f));
        target_type_ = s.type;
    }

    // Jump every smoothed setting (and the type) to its target.
    void Snap()
    {
        drive_.Snap(drive_t_);
        mix_.Snap(mix_t_);
        out_.Snap(out_t_);
        type_ = old_type_ = target_type_;
        fade_pos_         = fade_len_;
        emph_db_.target   = type_ == SatType::kTape ? sat::kEmphDb : 0.0f;
        bump_db_.target   = type_ == SatType::kTape ? sat::kBumpDb : 0.0f;
        emph_db_.Snap();
        bump_db_.Snap();
        DesignFilters(emph_pre_, emph_de_, bump_);
    }

    void Reset()
    {
        os_ = Os{};
        for(int c = 0; c < 2; ++c)
        {
            avg_[c] = 0.0f;
            for(float& v : comp_[c])
                v = 0.0f;
        }
        for(int c = 0; c < 2; ++c)
        {
            pre_st_[c].Reset();
            de_st_[c].Reset();
            bump_st_[c].Reset();
            dc_st_[c].Reset();
            for(int t = 0; t < kNumSatTypes; ++t)
                ResetType(SatType(t), c);
        }
        for(auto& ch : dry_)
            for(float& v : ch)
                v = 0.0f;
    }

    // Wet-path delay in samples; the dry path is delayed to match.
    static constexpr int Latency() { return (Os::kDelay192 + 1) / 4 + sat::kCompDelay; }

    // Stereo, in place, any n.
    void Process(float* left, float* right, int n)
    {
        while(n > 0)
        {
            const int m = n < kMaxBlock ? n : kMaxBlock;
            ProcessBlock(left, right, m);
            left += m;
            right += m;
            n -= m;
        }
    }

  private:
    static constexpr int kDryLen = 64, kDryMask = kDryLen - 1;
    static_assert((Os::kDelay192 + 1) / 4 + sat::kCompDelay < kDryLen, "dry delay line too short");

    // Clear one type's states (the curve's input history at rest).
    void ResetType(SatType t, int c)
    {
        switch(t)
        {
            case SatType::kTape: tape_[c].Reset(0.0f); break;
            case SatType::kTransformer:
                xf_lo_[c].Reset(sat::kXfBias);
                xf_hi_[c].Reset(sat::kXfBias);
                xf_lp_[c] = 0.0f;
                break;
            case SatType::kTube:
            default:
                tube_env_[c] = 0.0f;
                tube_b_[c]   = sat::kTubeBias;
                tube_sb_[c]  = sat::S(sat::kTubeBias);
                tube_is_[c]  = sat::InvSlope(sat::kTubeBias);
                tube_[c].Reset(sat::kTubeBias);
                break;
        }
    }

    void DesignFilters(Svf1Coefs& pre, Svf1Coefs& de, Svf2Coefs& bump) const
    {
        const double       wm = HzToW(eq::kMatchHz, fs_);
        const BiquadDesign p  = eq::HighShelf(HzToW(sat::kEmphHz, fs_), static_cast<double>(emph_db_.value), wm);
        pre                   = ToSvf1(p);
        de                    = ToSvf1(sat::InverseFirstOrder(p));
        bump                  = ToSvf2(eq::MatchedPeak(HzToW(sat::kBumpHz, fs_), static_cast<double>(bump_db_.value),
                                                       static_cast<double>(sat::kBumpQ), wm));
    }

    // One sample of type t's curve at 4x, channel c; g = drive gain.
    float Curve(SatType t, int c, float x, float g)
    {
        const float K = sat::kHeadroom;
        switch(t)
        {
            case SatType::kTape: return (K / Levelled(g)) * tape_[c].Step(g * x / K);
            case SatType::kTransformer:
            {
                xf_lp_[c] += (x - xf_lp_[c]) * k_xf_lp_;
                const float lo = xf_lp_[c], hi = x - xf_lp_[c];
                const float gl = g * sat::kXfLoGain, gh = g * sat::kXfHiGain;
                const float ol = Levelled(g) * sat::kXfLoGain, oh = Levelled(g) * sat::kXfHiGain;
                return (K / ol) * (xf_lo_[c].Step(gl * lo / K + sat::kXfBias) - xf_sb_) * xf_is_
                       + (K / oh) * (xf_hi_[c].Step(gh * hi / K + sat::kXfBias) - xf_sb_) * xf_is_;
            }
            case SatType::kTube:
            default:
            {
                const float v = g * x / K;
                const float a = std::fabs(v);
                tube_env_[c] += (a - tube_env_[c]) * (a > tube_env_[c] ? k_tube_a_ : k_tube_r_);
                return (K / Levelled(g)) * (tube_[c].Step(v + tube_b_[c]) - tube_sb_[c]) * tube_is_[c];
            }
        }
    }

    void ProcessBlock(float* left, float* right, int n)
    {
        float* io[2] = {left, right};
        float  wet[2][kMaxBlock];
        if(target_type_ != type_ && fade_pos_ >= fade_len_)
        {
            // crossfade from the running type to the new one, which starts from rest
            old_type_ = type_;
            type_     = target_type_;
            fade_pos_ = 0;
            for(int c = 0; c < 2; ++c)
                ResetType(type_, c);
        }
        emph_db_.target = type_ == SatType::kTape ? sat::kEmphDb : 0.0f;
        bump_db_.target = type_ == SatType::kTape ? sat::kBumpDb : 0.0f;
        for(int c = 0; c < 2; ++c)
            for(int i = 0; i < n; ++i)
                wet[c][i] = io[c][i];

        // ---- emphasis and head bump: smoothed in dB, ramped across the block
        const float k_f = BlockSmoothingCoef(sat::kFilterMs, fs_, n);
        const bool  mv_e = emph_db_.Step(k_f, 1e-4f); // both must step: no short circuit
        const bool  mv_b = bump_db_.Step(k_f, 1e-4f);
        const bool  mv   = mv_e || mv_b;
        Svf1Coefs   pre_n = emph_pre_, de_n = emph_de_;
        Svf2Coefs   bump_n = bump_;
        if(mv)
            DesignFilters(pre_n, de_n, bump_n);
        const bool emph_on = mv || emph_db_.value != 0.0f;
        const bool bump_on = mv || bump_db_.value != 0.0f;
        if(emph_on)
            for(int c = 0; c < 2; ++c)
            {
                if(mv)
                    ProcessRamp(emph_pre_, pre_n, pre_st_[c], wet[c], n);
                else
                    dsp::ProcessBlock(emph_pre_, pre_st_[c], wet[c], n);
            }

        // ---- the curves at 4x
        float up[2][4 * kMaxBlock];
        os_.Up(wet[0], wet[1], up[0], up[1], n);
        const int m = 4 * n;
        if(fade_pos_ < fade_len_)
            CurvesFading(up, m);
        else if(drive_.Settled(drive_t_))
            Curves<false>(up, m);
        else
            Curves<true>(up, m);
        drive_.Settle(drive_t_, 1e-6f);
        os_.Down(up[0], up[1], wet[0], wet[1], n);

        // ---- de-emphasis, head bump, DC blocker
        for(int c = 0; c < 2; ++c)
        {
            if(emph_on)
            {
                if(mv)
                    ProcessRamp(emph_de_, de_n, de_st_[c], wet[c], n);
                else
                    dsp::ProcessBlock(emph_de_, de_st_[c], wet[c], n);
            }
            if(bump_on)
            {
                if(mv)
                    ProcessRamp(bump_, bump_n, bump_st_[c], wet[c], n);
                else
                    dsp::ProcessBlock(bump_, bump_st_[c], wet[c], n);
            }
            dsp::ProcessBlock(dc_, dc_st_[c], wet[c], n);
            // droop correction (7-tap symmetric FIR), over the history and the block laid
            // out contiguously: x[j] is the sample j - (kCompTaps - 1) of this block
            constexpr int kH = sat::kCompTaps - 1;
            float*        h  = comp_[c]; // h[k]: the sample k before the next one
            float         x[kH + kMaxBlock];
            for(int k = 0; k < kH; ++k)
                x[kH - 1 - k] = h[k];
            for(int i = 0; i < n; ++i)
                x[kH + i] = wet[c][i];
            for(int i = 0; i < n; ++i)
            {
                const float* xi = &x[kH + i];
                float        a  = 0.0f;
#pragma GCC unroll 7
                for(int k = 0; k < sat::kCompTaps; ++k)
                    a += sat::kComp[k] * xi[-k];
                wet[c][i] = a;
            }
            for(int k = 0; k < kH; ++k)
                h[k] = x[kH + n - 1 - k];
        }
        if(mv)
        {
            emph_pre_ = pre_n;
            emph_de_  = de_n;
            bump_     = bump_n;
        }

        // ---- MIX against the latency-matched dry, then OUTPUT
        const bool still = mix_.Settled(mix_t_) && out_.Settled(out_t_);
        for(int i = 0; i < n; ++i)
        {
            const float mx = still ? mix_.value : mix_.Next(mix_t_, k_gain_);
            const float o  = still ? out_.value : out_.Next(out_t_, k_gain_);
            dry_pos_       = (dry_pos_ + 1) & kDryMask;
            for(int c = 0; c < 2; ++c)
            {
                dry_[c][dry_pos_] = io[c][i];
                const float d     = dry_[c][(dry_pos_ - Latency()) & kDryMask];
                io[c][i]          = (d + mx * (wet[c][i] - d)) * o;
            }
        }
        mix_.Settle(mix_t_, 1e-6f);
        out_.Settle(out_t_, 1e-6f);
    }

    // The 4x curves during a TYPE crossfade: both types, DRIVE per sample.
    void CurvesFading(float (&up)[2][4 * kMaxBlock], int m)
    {
        for(int i = 0; i < m; ++i)
        {
            const float g = drive_.Next(drive_t_, k_drive_);
            if((i & 3) == 0 && (type_ == SatType::kTube || (fade_pos_ < fade_len_ && old_type_ == SatType::kTube)))
                UpdateTubeBias();
            float w = 1.0f;
            if(fade_pos_ < fade_len_)
                w = 0.5f - 0.5f * std::cos(kPi * static_cast<float>(++fade_pos_) / static_cast<float>(fade_len_));
            for(int c = 0; c < 2; ++c)
            {
                const float x = up[c][i];
                float       y = Curve(type_, c, x, g);
                if(w < 1.0f)
                {
                    const float yo = Curve(old_type_, c, x, g);
                    y              = yo + (y - yo) * w;
                }
                up[c][i] = 0.5f * (y + avg_[c]); // the second average: a whole-sample delay
                avg_[c]  = y;
            }
        }
    }

    // The 4x curves with no TYPE crossfade: the same arithmetic as Curve(), with the type
    // chosen once per block, and DRIVE's gain and K / g worked out once per 4x sample
    // (kMove) or once per block.
    template <bool kMove>
    void Curves(float (&up)[2][4 * kMaxBlock], int m)
    {
        constexpr float K = sat::kHeadroom;
        float           gb[kMove ? 4 * kMaxBlock : 1], kgb[kMove ? 4 * kMaxBlock : 1];
        if constexpr(kMove)
            for(int i = 0; i < m; ++i)
            {
                gb[i]  = drive_.Next(drive_t_, k_drive_);
                kgb[i] = K / Levelled(gb[i]);
            }
        else
        {
            gb[0]  = drive_.value;
            kgb[0] = K / Levelled(gb[0]);
        }
        switch(type_)
        {
            case SatType::kTape:
                for(int c = 0; c < 2; ++c)
                {
                    float* u = up[c];
                    float  a = avg_[c];
                    for(int i = 0; i < m; ++i)
                    {
                        const int   j = kMove ? i : 0;
                        const float y = kgb[j] * tape_[c].Step(gb[j] * u[i] / K);
                        u[i]          = 0.5f * (y + a);
                        a             = y;
                    }
                    avg_[c] = a;
                }
                break;
            case SatType::kTransformer:
                for(int c = 0; c < 2; ++c)
                {
                    float*      u = up[c];
                    float       a = avg_[c], lp = xf_lp_[c];
                    for(int i = 0; i < m; ++i)
                    {
                        const int   j  = kMove ? i : 0;
                        const float gl = gb[j] * sat::kXfLoGain, gh = gb[j] * sat::kXfHiGain;
                        const float kgl = K / (Levelled(gb[j]) * sat::kXfLoGain), kgh = K / (Levelled(gb[j]) * sat::kXfHiGain);
                        const float x   = u[i];
                        lp += (x - lp) * k_xf_lp_;
                        const float lo = lp, hi = x - lp;
                        const float y = kgl * (xf_lo_[c].Step(gl * lo / K + sat::kXfBias) - xf_sb_) * xf_is_
                                        + kgh * (xf_hi_[c].Step(gh * hi / K + sat::kXfBias) - xf_sb_) * xf_is_;
                        u[i] = 0.5f * (y + a);
                        a    = y;
                    }
                    avg_[c]  = a;
                    xf_lp_[c] = lp;
                }
                break;
            case SatType::kTube:
            default:
                for(int i = 0; i < m; i += 4)
                {
                    UpdateTubeBias();
                    for(int c = 0; c < 2; ++c)
                    {
                        float*      u  = up[c];
                        float       a  = avg_[c], e = tube_env_[c];
                        const float b = tube_b_[c], sb = tube_sb_[c], is = tube_is_[c];
                        for(int j = i; j < i + 4; ++j)
                        {
                            const int   q  = kMove ? j : 0;
                            const float v  = gb[q] * u[j] / K;
                            const float av = std::fabs(v);
                            e += (av - e) * (av > e ? k_tube_a_ : k_tube_r_);
                            const float y = kgb[q] * (tube_[c].Step(v + b) - sb) * is;
                            u[j]          = 0.5f * (y + a);
                            a             = y;
                        }
                        avg_[c]      = a;
                        tube_env_[c] = e;
                    }
                }
                break;
        }
    }

    // The gain the curve's output is compensated by: DRIVE's own up to 24 dB, then held.
    float Levelled(float g) const { return g < g_cap_ ? g : g_cap_; }

    void UpdateTubeBias()
    {
        for(int c = 0; c < 2; ++c)
        {
            const float e = tube_env_[c];
            const float b = sat::kTubeBias + (sat::kTubeBiasMax - sat::kTubeBias) * (2.0f * e) / (1.0f + 2.0f * e);
            tube_b_[c]    = b;
            tube_sb_[c]   = sat::S(b);
            tube_is_[c]   = sat::InvSlope(b);
        }
    }

    // Init() sets every member.
    float fs_ = 0.0f, k_gain_ = 0.0f, k_drive_ = 0.0f, k_xf_lp_ = 0.0f, k_tube_a_ = 0.0f, k_tube_r_ = 0.0f;

    float   drive_t_ = 0.0f, mix_t_ = 0.0f, out_t_ = 0.0f;
    Smooth2 drive_, mix_, out_;
    SatType type_ = SatType::kTape, old_type_ = SatType::kTape, target_type_ = SatType::kTape;
    int     fade_len_ = 0, fade_pos_ = 0;
    float   xf_sb_ = 0.0f, xf_is_ = 0.0f, g_cap_ = 0.0f;

    BlockSmoother emph_db_, bump_db_;
    Svf1Coefs     emph_pre_, emph_de_, dc_;
    Svf2Coefs     bump_;
    Svf1State     pre_st_[2], de_st_[2], dc_st_[2];
    Svf2State     bump_st_[2];

    Os            os_;
    float         avg_[2] = {}, comp_[2][sat::kCompTaps] = {};
    sat::Adaa     tape_[2], xf_lo_[2], xf_hi_[2], tube_[2];
    float         xf_lp_[2] = {}, tube_env_[2] = {}, tube_b_[2] = {}, tube_sb_[2] = {}, tube_is_[2] = {};

    float dry_[2][kDryLen] = {};
    int   dry_pos_         = 0;
};

} // namespace pollen::dsp
