// Pollen DSP: lookahead brickwall limiter, the last block of the chain. Platform-free.
//
// Per sample, with L = lookahead in samples and W = L + 1:
//
//   detector    level = max(|L|, |R|) of the driven input, and with TRUE PEAK on, the
//               4x interpolated points either side of it (16 taps per phase)
//   g_req       = min(1, ceiling / level)
//   hold        h = min of g_req over the last W detections (monotonic deque)
//   release     r follows h down at once and back up with a one-pole (fixed), or a fast
//               one-pole that can only recover as far as a slow envelope of h (AUTO)
//   attack      s = two cascaded moving averages of r, lengths W1 + W2 - 1 = W
//   output      s x the input delayed by L + G, then a safety clip at the ceiling
//   makeup      (MAKEUP on) x 1 / ceiling, so the ceiling lands on 0 dBFS: CEILING then
//               sets how hard it limits, not the level (Pollen's OUTPUT sets that)
//
// Every value inside the averaging window of the gain applied to a sample is at most
// that sample's g_req (r <= h, and h holds g_req for W detections), so the gain reaches
// each peak's target exactly when the peak leaves the delay line, and the output never
// exceeds the ceiling: the clip is there for float rounding. The moving averages run
// on 2^-30 fixed point, rounded down, in exact int64 sums: no drift, and the rounding
// only ever lowers the gain.
//
// G = 8 samples is the interpolator's centre. The detector always looks at the sample
// G behind the newest, with TRUE PEAK on or off, so switching it never moves the
// timing. Latency() = L + G.
//
// Moves: drive (2 x 5 ms) and ceiling (2 x 10 ms) are smoothed per sample. The clip
// uses the ceiling each sample was detected against, so a moving ceiling cannot
// overshoot either. Release, AUTO and TRUE PEAK change the gain path smoothly. A new
// LOOKAHEAD changes the delay: the output fades out (10 ms raised cosine), the delay
// changes, the new line fills with detected audio, and it fades back in (menu setting
// only; the output is under half level for about 15 ms).
#pragma once
#include <cmath>
#include <cstdint>
#include "dsp/master/comp_vca.h" // comp::TimeCoef
#include "dsp/util/math.h"
#include "dsp/util/smooth.h"

namespace pollen::dsp
{
enum class TruePeak
{
    kOff,
    k2x, // the midpoint between samples
    k4x, // three points between samples
};

struct LimiterSettings
{
    float    ceiling_db   = -0.3f; // -12..0 dBFS
    float    drive_db     = 0.0f;  // 0..30 (the LIMIT knob)
    float    lookahead_ms = 2.0f;  // 1..5
    float    release_ms   = 80.0f; // 10..1000; with AUTO, the fast release
    bool     auto_release = true;
    TruePeak true_peak    = TruePeak::k4x; // D3 (2026-12-10): on by default
    bool     makeup       = false; // gain of 1 / ceiling after the clip: peaks at 0 dBFS
};

namespace limiter
{
    constexpr int kRing  = 512; // power of two, above the longest delay (5 ms at 96 kHz + G)
    constexpr int kMask  = kRing - 1;
    constexpr int kG     = 8;  // detector delay: the interpolator's centre
    constexpr int kTaps  = 16; // per phase
    constexpr int kHist  = 16; // input history for the interpolator (power of two)
    constexpr int kHMask = kHist - 1;
    constexpr double kOne = 1073741824.0; // 2^30: unity gain in the fixed-point averages

    constexpr float kDriveMs = 5.0f, kCeilingMs = 10.0f, kFadeMs = 10.0f;
    // AUTO's slow envelope of the held gain (linear): how sustained limiting slows recovery
    constexpr float kAutoSlowAttackMs = 400.0f, kAutoSlowReleaseMs = 2000.0f;

    inline double BesselI0(double x)
    {
        double sum = 1.0, term = 1.0;
        for(int k = 1; k < 40; ++k)
        {
            const double t = x / (2.0 * k);
            term *= t * t;
            sum += term;
        }
        return sum;
    }

    // 4x interpolation prototype, Kaiser-windowed sinc (beta 4, 65 taps), as phases:
    // coef[p - 1][k] multiplies x[n - k] for the point p/4 of a sample after x[n - kG].
    // Flat to -0.06 / +0.09 dB from 0 to 20 kHz at 48 kHz.
    inline void DesignInterpolator(float (&coef)[3][kTaps])
    {
        const double beta = 4.0, half = 32.0, i0b = BesselI0(beta);
        for(int p = 1; p <= 3; ++p)
            for(int k = 0; k < kTaps; ++k)
            {
                const double d = 4.0 * (k - kG) + p, u = d / half;
                const double x = kPiD * d / 4.0;
                const double w = BesselI0(beta * std::sqrt(1.0 - u * u)) / i0b;
                coef[p - 1][k] = static_cast<float>(std::sin(x) / x * w);
            }
    }
} // namespace limiter

class Limiter
{
  public:
    void Init(float sample_rate = kSampleRate)
    {
        sample_rate_ = sample_rate;
        limiter::DesignInterpolator(coef_);
        k_drive_ = BlockSmoothingCoef(limiter::kDriveMs, sample_rate, 1);
        k_ceil_  = BlockSmoothingCoef(limiter::kCeilingMs, sample_rate, 1);
        fade_len_ = static_cast<int>(limiter::kFadeMs * 0.001f * sample_rate);
        k_slow_a_ = comp::TimeCoef(limiter::kAutoSlowAttackMs, sample_rate);
        k_slow_r_ = comp::TimeCoef(limiter::kAutoSlowReleaseMs, sample_rate);
        release_ms_ = -1.0f;
        Set(LimiterSettings{});
        lookahead_ = lookahead_target_;
        Snap();
        Reset();
    }

    // Clamps to the documented ranges.
    void Set(const LimiterSettings& s)
    {
        ceiling_t_ = DbToGain(Clamp(s.ceiling_db, -12.0f, 0.0f));
        drive_t_   = DbToGain(Clamp(s.drive_db, 0.0f, 30.0f));
        const float r = Clamp(s.release_ms, 10.0f, 1000.0f);
        if(r != release_ms_)
        {
            release_ms_ = r;
            k_rel_      = comp::TimeCoef(r, sample_rate_);
        }
        auto_      = s.auto_release;
        true_peak_ = s.true_peak;
        makeup_    = s.makeup;
        inv_ceil_t_ = 1.0f / ceiling_t_;
        int l = static_cast<int>(std::lround(Clamp(s.lookahead_ms, 1.0f, 5.0f) * 0.001f * sample_rate_));
        if(l > limiter::kRing - limiter::kG - 1)
            l = limiter::kRing - limiter::kG - 1;
        lookahead_target_ = l < 1 ? 1 : l;
    }

    // Jump the smoothed settings (and the lookahead) to their targets.
    void Snap()
    {
        drive_.Snap(drive_t_);
        ceiling_.Snap(ceiling_t_);
        if(lookahead_ != lookahead_target_)
        {
            lookahead_ = lookahead_target_;
            Reset();
        }
    }

    // Clear the delay lines and the gain path (unity gain, full output).
    void Reset()
    {
        for(int i = 0; i < limiter::kRing; ++i)
        {
            line_[0][i] = line_[1][i] = 0.0f;
            ceil_line_[i]             = ceiling_.value;
        }
        for(auto& ch : hist_)
            for(float& v : ch)
                v = 0.0f;
        ResetGainPath();
        fade_pos_ = fade_len_;
        fade_dir_ = 0;
        hold_     = 0;
        min_gain_ = 1.0f;
        over_     = 0.0f;
    }

    // In-to-out delay in samples (the current lookahead; changes after a LOOKAHEAD move
    // has faded through).
    int Latency() const { return lookahead_ + limiter::kG; }

    // Gain reduction in dB, the most since the last call (>= 0). For the meters.
    float TakeGainReductionDb()
    {
        const float g = min_gain_;
        min_gain_     = 1.0f;
        return g >= 1.0f ? 0.0f : -20.0f * std::log10(g);
    }

    // The largest |output before the safety clip| / ceiling since the last call: above 1
    // means the clip acted. For tests and a clip indicator.
    float TakeOverRatio()
    {
        const float o = over_;
        over_         = 0.0f;
        return o;
    }

    void Process(float* left, float* right, int n)
    {
        // a new lookahead: fade out, switch once silent, refill, fade back in
        if(lookahead_target_ != lookahead_ && fade_dir_ == 0 && hold_ == 0)
            fade_dir_ = -1;
        for(int i = 0; i < n; ++i)
        {
            const float g_in = drive_.Next(drive_t_, k_drive_);
            const float c    = ceiling_.Next(ceiling_t_, k_ceil_);
            const float xl = left[i] * g_in, xr = right[i] * g_in;

            // ---- detector, on the sample kG behind the newest
            // the history is written twice, kHist apart, so the newest kHist samples
            // always lie contiguous below hist_[ch][hp_ + kHist]
            hp_ = (hp_ + 1) & limiter::kHMask;
            hist_[0][hp_] = hist_[0][hp_ + limiter::kHist] = xl;
            hist_[1][hp_] = hist_[1][hp_ + limiter::kHist] = xr;
            const float* nl    = &hist_[0][hp_ + limiter::kHist];
            const float* nr    = &hist_[1][hp_ + limiter::kHist];
            float        level = std::fmax(std::fabs(nl[-limiter::kG]), std::fabs(nr[-limiter::kG]));
            if(true_peak_ != TruePeak::kOff)
            {
                // the points after this sample; the points before it were last sample's
                const float next = true_peak_ == TruePeak::k2x ? Points2x(nl, nr) : Points4x(nl, nr);
                level            = std::fmax(level, std::fmax(next, prev_points_));
                prev_points_     = next;
            }
            else
                prev_points_ = 0.0f;
            const float g_req = level > c ? c / level : 1.0f;

            // ---- hold: minimum over the last W detections
            const uint32_t t = ++count_;
            while(dq_tail_ != dq_head_ && dq_val_[(dq_tail_ - 1) & limiter::kMask] >= g_req)
                --dq_tail_;
            dq_val_[dq_tail_ & limiter::kMask] = g_req;
            dq_idx_[dq_tail_ & limiter::kMask] = t;
            ++dq_tail_;
            const uint32_t w = static_cast<uint32_t>(lookahead_ + 1);
            while(t - dq_idx_[dq_head_ & limiter::kMask] >= w)
                ++dq_head_;
            const float h = dq_val_[dq_head_ & limiter::kMask];

            // ---- release
            if(auto_)
            {
                y_slow_ += (h - y_slow_) * (h < y_slow_ ? k_slow_a_ : k_slow_r_);
                const float target = std::fmin(h, y_slow_);
                y_fast_            = h < y_fast_ ? h : y_fast_ + (target - y_fast_) * k_rel_;
            }
            else
            {
                y_fast_ = h < y_fast_ ? h : y_fast_ + (h - y_fast_) * k_rel_;
                y_slow_ = y_fast_;
            }
            const float r = std::fmin(y_fast_, h);

            // ---- attack: two moving averages in exact fixed point, rounded down
            // r 2^30 is exact in float, so this truncates exactly as in double
            const auto q = static_cast<int32_t>(r * static_cast<float>(limiter::kOne));
            sum1_ += q - q_line_[(t - static_cast<uint32_t>(w1_)) & limiter::kMask];
            q_line_[t & limiter::kMask] = q;
            sum2_ += sum1_ - s1_line_[(t - static_cast<uint32_t>(w2_)) & limiter::kMask];
            s1_line_[t & limiter::kMask] = sum1_;
            const float s = static_cast<float>(ToDouble(sum2_) * inv_);
            if(s < min_gain_)
                min_gain_ = s;

            // ---- delay, gain, safety clip at the ceiling this sample was detected against
            line_[0][t & limiter::kMask] = xl;
            line_[1][t & limiter::kMask] = xr;
            ceil_line_[t & limiter::kMask] = c;
            const uint32_t d  = static_cast<uint32_t>(lookahead_ + limiter::kG);
            const float    cd = ceil_line_[(t - static_cast<uint32_t>(lookahead_)) & limiter::kMask];
            const float    gf = fade_dir_ == 0 && hold_ == 0 ? s : s * Fade();
            float          yl = line_[0][(t - d) & limiter::kMask] * gf;
            float          yr = line_[1][(t - d) & limiter::kMask] * gf;
            const float    a  = std::fmax(std::fabs(yl), std::fabs(yr));
            if(a > over_ * cd) // divide only when the meter may move
                over_ = std::fmax(over_, a / cd);
            if(makeup_)
            {
                // the clip at 0 dBFS after the makeup, so rounding in 1 / cd can't pass it
                const float mk = cd == ceiling_t_ ? inv_ceil_t_ : 1.0f / cd;
                left[i]        = Clamp(yl * mk, -1.0f, 1.0f);
                right[i]       = Clamp(yr * mk, -1.0f, 1.0f);
            }
            else
            {
                left[i]  = Clamp(yl, -cd, cd);
                right[i] = Clamp(yr, -cd, cd);
            }
        }
        drive_.Settle(drive_t_, 1e-6f);
        ceiling_.Settle(ceiling_t_, 1e-6f);
    }

  private:
    // The lookahead fade, stepped once per sample while a LOOKAHEAD change is under way:
    // fade out, switch the delay once silent, hold silent while the new line fills with
    // audio detected through the new path, fade in.
    float Fade()
    {
        if(hold_ > 0)
        {
            if(--hold_ == 0)
                fade_dir_ = 1;
            return 0.0f;
        }
        fade_pos_ += fade_dir_;
        if(fade_pos_ <= 0)
        {
            fade_pos_  = 0;
            fade_dir_  = 0;
            lookahead_ = lookahead_target_;
            ResetGainPath();
            hold_ = lookahead_ + limiter::kG;
            return 0.0f;
        }
        if(fade_pos_ >= fade_len_)
        {
            fade_pos_ = fade_len_;
            fade_dir_ = 0;
            return 1.0f;
        }
        return 0.5f - 0.5f * std::cos(kPi * static_cast<float>(fade_pos_) / static_cast<float>(fade_len_));
    }

    // One interpolated point: x points at the newest sample, older ones below it.
    static float Tap(const float* cf, const float* x)
    {
        float acc = 0.0f;
#pragma GCC unroll 16
        for(int k = 0; k < limiter::kTaps; ++k)
            acc += cf[k] * x[-k];
        return acc;
    }
    // Largest |interpolated point| between the detected sample and the next, both channels.
    float Points2x(const float* nl, const float* nr) const
    {
        return std::fmax(std::fabs(Tap(coef_[1], nl)), std::fabs(Tap(coef_[1], nr)));
    }
    float Points4x(const float* nl, const float* nr) const
    {
        float m = 0.0f;
        for(int p = 0; p < 3; ++p)
            m = std::fmax(m, std::fmax(std::fabs(Tap(coef_[p], nl)), std::fabs(Tap(coef_[p], nr))));
        return m;
    }

    // Exact int64 to double (|v| < 2^53) from two 32-bit halves: hardware conversions on
    // the M7, where a direct int64 conversion is a library call.
    static double ToDouble(int64_t v)
    {
        const auto hi = static_cast<int32_t>(v >> 32);
        const auto lo = static_cast<uint32_t>(v);
        return static_cast<double>(hi) * 4294967296.0 + static_cast<double>(lo);
    }

    // Unity gain path for the current lookahead; keeps the audio and ceiling lines.
    void ResetGainPath()
    {
        dq_head_ = dq_tail_ = 0;
        y_fast_ = y_slow_ = 1.0f;
        prev_points_      = 0.0f;
        const int w       = lookahead_ + 1;
        w1_               = (w + 2) / 2;
        w2_               = w + 1 - w1_;
        const auto one    = static_cast<int32_t>(limiter::kOne);
        for(int i = 0; i < limiter::kRing; ++i)
        {
            q_line_[i]  = one;
            s1_line_[i] = static_cast<int64_t>(one) * w1_;
        }
        sum1_ = static_cast<int64_t>(one) * w1_;
        sum2_ = sum1_ * w2_;
        inv_  = 1.0 / (static_cast<double>(w1_) * w2_ * limiter::kOne);
    }

    // Every member starts at zero (so an instance lives in .bss, not .data); Init() sets them.
    float sample_rate_ = 0.0f;
    float coef_[3][limiter::kTaps] = {};

    // settings
    float    ceiling_t_ = 0.0f, drive_t_ = 0.0f, release_ms_ = 0.0f, k_rel_ = 0.0f;
    float    inv_ceil_t_ = 0.0f;
    bool     auto_      = false, makeup_ = false;
    TruePeak true_peak_ = TruePeak::kOff;
    int      lookahead_ = 0, lookahead_target_ = 0;

    // smoothing
    Smooth2 drive_, ceiling_;
    float   k_drive_ = 0.0f, k_ceil_ = 0.0f;
    int     fade_len_ = 0, fade_pos_ = 0, fade_dir_ = 0, hold_ = 0;

    // detector
    float hist_[2][2 * limiter::kHist] = {};
    int   hp_                       = 0;
    float prev_points_              = 0.0f;

    // hold (monotonic deque) and release
    float    dq_val_[limiter::kRing] = {};
    uint32_t dq_idx_[limiter::kRing] = {};
    uint32_t dq_head_ = 0, dq_tail_ = 0, count_ = 0;
    float    y_fast_ = 0.0f, y_slow_ = 0.0f, k_slow_a_ = 0.0f, k_slow_r_ = 0.0f;

    // attack averages
    int32_t q_line_[limiter::kRing]  = {};
    int64_t s1_line_[limiter::kRing] = {};
    int64_t sum1_ = 0, sum2_ = 0;
    int     w1_ = 0, w2_ = 0;
    double  inv_ = 0.0;

    // delay lines
    float line_[2][limiter::kRing] = {};
    float ceil_line_[limiter::kRing] = {};

    // meters
    float min_gain_ = 0.0f, over_ = 0.0f;
};

} // namespace pollen::dsp
