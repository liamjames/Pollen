// Pollen core: rolling targets (docs/plans/MATCH.md, docs/plans/TARGETS.md). Platform-free.
//
// Pollen listens to the chain and works out, for each mastering knob, the value that would
// meet the target (the preset's reference): the tone (TILT, LOW, MID, HIGH), the limiter's
// drive for the target's crest, the width, and the input level. Targets are shown, never
// applied unasked. Each is worked out from what its knob doesn't change, or with the knob's
// known effect taken out, so a target doesn't run after the hand.
//
// The solvers (step 1), then the rolling part (step 4c): the callback sums its blocks into
// 5 ms windows (WindowSum), the main loop keeps the last 8 s of them and solves every
// target a few times a second (Rolling).
#pragma once
#include <cmath>
#include <complex>
#include <cstdint>

#include "core/scope.h"
#include "core/target.h"
#include "dsp/engine.h"
#include "dsp/master/eq.h"

namespace pollen::core::match
{
// ------------------------------------------------------------------------------- tone

// The EQ settings the tone targets move, and the shapes they move them with.
struct ToneBands
{
    double low_hz = 100.0, mid_hz = 1000.0, mid_q = 0.7, high_hz = 8000.0;
};

// Gains (dB) of the four tone controls.
struct ToneGains
{
    double tilt = 0.0, low = 0.0, mid = 0.0, high = 0.0;
};

// The four controls' response in dB at f.
inline double ToneDb(const ToneBands& b, const ToneGains& g, double f)
{
    namespace an                 = dsp::eq::analog;
    const std::complex<double> h = an::Tilt(f, dsp::eq::kTiltPivotHz, g.tilt) * an::LowShelf(f, b.low_hz, g.low)
                                   * an::Peak(f, b.mid_hz, g.mid, b.mid_q) * an::HighShelf(f, b.high_hz, g.high);
    return 20.0 * std::log10(std::abs(h));
}

namespace detail
{
    constexpr int kCols = ScopeData::kColumns;

    // One control's gain fitted to `want` (dB per column) by least squares over the
    // columns [c0, c1], everything else held at `g`. Gauss-Newton on the exact response,
    // three steps (the shelves' dB is close to linear in their gain, so it converges in two).
    // ridge: a pull towards 0 dB (in the units of the sum of squared slopes, one column at
    // full slope = 1), so that a control whose shape barely reaches the columns it is fitted
    // on doesn't run to its end for a small difference there.
    template <typename Pick>
    double FitOne(const ToneBands& b, ToneGains g, Pick pick, const float* want, const bool* valid, int c0, int c1,
                  double lo, double hi, double ridge = 0.0)
    {
        double& x = pick(g);
        for(int it = 0; it < 3; ++it)
        {
            double num = 0.0, den = 0.0;
            for(int c = c0; c <= c1; ++c)
            {
                if(valid && !valid[c])
                    continue;
                const double f  = ScopeColumnHz(c);
                const double y0 = ToneDb(b, g, f);
                const double x0 = x;
                x               = x0 + 0.25;
                const double d  = (ToneDb(b, g, f) - y0) / 0.25; // the shape's slope in this gain
                x               = x0;
                num += d * (static_cast<double>(want[c]) - y0);
                den += d * d;
            }
            num -= ridge * x;
            den += ridge;
            if(den <= 1e-12)
                break;
            x += num / den;
            x = x < lo ? lo : x > hi ? hi : x;
        }
        return x;
    }

    inline int ColOf(double hz)
    {
        const double c = 127.0 * std::log10(hz / 20.0) / 3.0;
        return c < 0.0 ? 0 : c > kCols - 1 ? kCols - 1 : static_cast<int>(std::lround(c));
    }
} // namespace detail

// What the tone controls should be, given `diff` (target minus live, dB per column, level
// matched) and the gains in place while it was measured. Fitted in order, so each control
// has one job and the targets stay steady (TARGETS.md): TILT on the broad slope (200 Hz-
// 5 kHz), then LOW and HIGH on what's left (each over its own end of the spectrum, from its
// shelf's centre outwards an octave and a half), then MID on what's left about MID FREQ.
// Columns with valid[c] false (the floor) are left out; valid may be null.
namespace detail
{
    // All four gains at once, least squares over every valid column (Gauss-Newton, three
    // steps, a touch of damping): the band fit's measure of how well a set of frequencies
    // can meet `want`. (The targets use FitTone's one-job-each order, which is steadier
    // but not a least-squares fit of the whole.)
    inline ToneGains FitJoint(const float* want, const bool* valid, const ToneBands& b, double range)
    {
        ToneGains g;
        double* x[4] = {&g.tilt, &g.low, &g.mid, &g.high};
        for(int it = 0; it < 3; ++it)
        {
            double a[4][5] = {};
            for(int c = 0; c < kCols; ++c)
            {
                if(valid && !valid[c])
                    continue;
                const double f  = ScopeColumnHz(c);
                const double y0 = ToneDb(b, g, f);
                double       d[4];
                for(int k = 0; k < 4; ++k)
                {
                    const double x0 = *x[k];
                    *x[k]           = x0 + 0.25;
                    d[k]            = (ToneDb(b, g, f) - y0) / 0.25;
                    *x[k]           = x0;
                }
                const double r = static_cast<double>(want[c]) - y0;
                for(int i = 0; i < 4; ++i)
                {
                    for(int j = 0; j < 4; ++j)
                        a[i][j] += d[i] * d[j];
                    a[i][4] += d[i] * r;
                }
            }
            for(int i = 0; i < 4; ++i)
                a[i][i] += 1e-3 + 1e-6 * a[i][i];
            for(int i = 0; i < 4; ++i) // Gaussian elimination (the matrix is positive definite)
            {
                for(int j = i + 1; j < 4; ++j)
                {
                    const double m = a[j][i] / a[i][i];
                    for(int k = i; k < 5; ++k)
                        a[j][k] -= m * a[i][k];
                }
            }
            double step[4];
            for(int i = 3; i >= 0; --i)
            {
                double v = a[i][4];
                for(int j = i + 1; j < 4; ++j)
                    v -= a[i][j] * step[j];
                step[i] = v / a[i][i];
            }
            for(int k = 0; k < 4; ++k)
            {
                *x[k] += step[k];
                *x[k] = *x[k] < -range ? -range : *x[k] > range ? range : *x[k];
            }
        }
        return g;
    }
} // namespace detail

// FitTone on `want`, the response that would remove the difference (dB per column). ridge
// damps LOW, MID and HIGH (detail::FitOne), not TILT, whose shape spans its whole range.
inline ToneGains FitToneWant(const float* want, const bool* valid, const ToneBands& b, double range = 18.0,
                             double ridge = 0.0)
{
    ToneGains g; // flat, then each control in turn
    g.tilt = detail::FitOne(
        b, g, [](ToneGains& t) -> double& { return t.tilt; }, want, valid, detail::ColOf(200.0),
        detail::ColOf(5000.0), -range, range); // TILT reaches all its columns: undamped
    g.low = detail::FitOne(
        b, g, [](ToneGains& t) -> double& { return t.low; }, want, valid, 0, detail::ColOf(b.low_hz * 2.83),
        -range, range, ridge);
    g.high = detail::FitOne(
        b, g, [](ToneGains& t) -> double& { return t.high; }, want, valid, detail::ColOf(b.high_hz / 2.83),
        detail::kCols - 1, -range, range, ridge);
    const double w = std::pow(2.0, 1.0 / b.mid_q); // about the bell's width either side
    g.mid          = detail::FitOne(
        b, g, [](ToneGains& t) -> double& { return t.mid; }, want, valid, detail::ColOf(b.mid_hz / w),
        detail::ColOf(b.mid_hz * w), -range, range, ridge);
    return g;
}

// The tone controls' mean response (dB) over the columns ToneDiff matches levels on
// (100 Hz-5 kHz, valid ones). ToneDiff's level match takes the EQ's own level change out of
// the difference, so the response that would remove it is the EQ's shape less this mean:
// otherwise each fit starts from the last one's level, and a cut (or boost) in the mids
// carries into the next fit as a cut everywhere, compounding until the gains reach their
// ends (the user, 2026-12-16: bands pulled as low as they go).
inline double NormMeanDb(const ToneBands& b, const ToneGains& g, const bool* valid)
{
    double s = 0.0;
    int    n = 0;
    for(int c = 0; c < ScopeData::kColumns; ++c)
        if(InNormBand(c) && (valid == nullptr || valid[c]))
        {
            s += ToneDb(b, g, ScopeColumnHz(c));
            ++n;
        }
    return n > 0 ? s / n : 0.0;
}

inline ToneGains FitTone(const float* diff, const bool* valid, const ToneBands& b, const ToneGains& now,
                         double range = 18.0, double ridge = 0.0)
{
    float        want[detail::kCols];
    const double mean = NormMeanDb(b, now, valid);
    for(int c = 0; c < detail::kCols; ++c) // the response that would remove the difference
        want[c] = static_cast<float>(ToneDb(b, now, ScopeColumnHz(c)) - mean + static_cast<double>(diff[c]));
    return FitToneWant(want, valid, b, range, ridge);
}

// What the analyser's 8 s average holds of the tone controls (the user, 2026-12-16: after
// MATCH the targets ran on past where they should stop). The average takes a while to hear
// a change of the EQ; the targets are worked out from it as if it held the EQ as set now,
// so for its first seconds a target asked for the change again on top of itself (about
// half again 6 s after a move, when the targets come back), and a second MATCH, or a
// hand following the ticks, went past it towards the gain's end. EqAverage follows the
// response the way the average does (a one-pole on its power, the analyser's time), and
// Correct() puts the live average where it would be had the EQ always been as it is now.
class EqAverage
{
  public:
    EqAverage() {}
    void Reset() { has_ = false; }

    // Every dt_s seconds, the tone controls as they are.
    void Update(const ToneBands& b, const ToneGains& g, float dt_s, float avg_s)
    {
        const double a = 1.0 - std::exp(-static_cast<double>(dt_s) / static_cast<double>(avg_s));
        for(int c = 0; c < ScopeData::kColumns; ++c)
        {
            const double p = std::pow(10.0, ToneDb(b, g, ScopeColumnHz(c)) / 10.0);
            p_[c]          = has_ ? p_[c] + (p - p_[c]) * a : p;
        }
        has_ = true;
    }

    // live (the analyser's average, untilted dB) as if the EQ had been at b, g all along.
    void Correct(const float* live, const ToneBands& b, const ToneGains& g, float* out) const
    {
        for(int c = 0; c < ScopeData::kColumns; ++c)
        {
            if(!has_ || live[c] <= ScopeData::kFloorDb + 1.0f)
            {
                out[c] = live[c];
                continue;
            }
            const double now = ToneDb(b, g, ScopeColumnHz(c));
            out[c]           = static_cast<float>(static_cast<double>(live[c]) + now - 10.0 * std::log10(p_[c]));
        }
    }

  private:
    double p_[ScopeData::kColumns] = {};
    bool   has_                    = false;
};

// The EQ's frequencies fitted to a target (the user, 2026-12-13: when a new target loads,
// LOW FREQ, MID FREQ and HIGH FREQ drift to where the bands best fit it, so nobody has to
// hunt for them live). A coordinate search: each band in turn (LOW, HIGH, MID; three
// passes) tries every candidate in its range 1/6 octave apart, with the four gains refitted
// for each (detail::FitJoint), and keeps the one with the smallest residual. Nothing moves
// unless the result fits clearly better (10% less residual) than the bands as they were. One candidate per Step(): the main loop spreads the work (each is one FitTone).
//
// The bands keep apart (the user, 2026-12-14: a fit once took MID to 100 Hz, and the next
// target pulled two bands into the mids together): LOW, MID and HIGH stay in that order,
// each at least kMinGapOct above the one below. A candidate closer than that isn't tried,
// and bands that start closer (set by hand, or by an older build's fit) are first spread
// apart, so the result is always spaced, even when nothing else moves.
struct BandRanges
{
    double low_lo = 30.0, low_hi = 300.0, mid_lo = 100.0, mid_hi = 7900.0, high_lo = 2000.0, high_hi = 16000.0;
};

class BandFit
{
  public:
    static constexpr double kStep = 1.122462048309373; // 2^(1/6)
    static constexpr int    kPasses = 3;
    static constexpr double kFitLoHz = 40.0, kFitHiHz = 12000.0;
    static constexpr double kMinGapOct = 2.0; // a +6 dB band shows about 0.8 dB at its neighbour (1.5 dB at 1.5 octaves)
    static constexpr double kMinGap    = 4.0;                // 2^kMinGapOct

    BandFit() {}

    // LOW, MID, HIGH in order, each kMinGap above the last (a tiny tolerance for the
    // parameters' rounding).
    static bool Spaced(const ToneBands& b)
    {
        return b.mid_hz >= b.low_hz * kMinGap * 0.999 && b.high_hz >= b.mid_hz * kMinGap * 0.999;
    }
    // b within the ranges and spaced, moving as little as it can: MID up from LOW, HIGH up
    // from MID; if HIGH runs out of range, it comes back down and pushes MID and LOW down.
    static ToneBands Spread(ToneBands b, const BandRanges& r)
    {
        auto clamp = [](double x, double lo, double hi) { return x < lo ? lo : x > hi ? hi : x; };
        b.low_hz  = clamp(b.low_hz, r.low_lo, r.low_hi);
        b.mid_hz  = clamp(b.mid_hz, r.mid_lo, r.mid_hi);
        b.high_hz = clamp(b.high_hz, r.high_lo, r.high_hi);
        if(b.mid_hz < b.low_hz * kMinGap)
            b.mid_hz = b.low_hz * kMinGap;
        if(b.mid_hz > r.mid_hi)
        {
            b.mid_hz = r.mid_hi;
            b.low_hz = b.mid_hz / kMinGap < b.low_hz ? b.mid_hz / kMinGap : b.low_hz;
        }
        if(b.high_hz < b.mid_hz * kMinGap)
            b.high_hz = b.mid_hz * kMinGap;
        if(b.high_hz > r.high_hi)
        {
            b.high_hz = r.high_hi;
            if(b.mid_hz > b.high_hz / kMinGap)
                b.mid_hz = b.high_hz / kMinGap;
            if(b.low_hz > b.mid_hz / kMinGap)
                b.low_hz = b.mid_hz / kMinGap;
        }
        return b;
    }

    // diff and gains as FitTone takes them; b: the bands in place while it was measured.
    void Start(const float* diff, const bool* valid, const ToneBands& b, const ToneGains& now, const BandRanges& r,
               double range = 12.0)
    {
        const double mean = NormMeanDb(b, now, valid); // as FitTone
        for(int c = 0; c < detail::kCols; ++c)
        {
            // not the extremes: sub-bass and the top octave differ between any two masters
            // (and an MP3's top stops at 16 kHz), and would pull the shelves to their ends
            const double hz = ScopeColumnHz(c);
            want_[c]  = static_cast<float>(ToneDb(b, now, hz) - mean + static_cast<double>(diff[c]));
            valid_[c] = (valid == nullptr || valid[c]) && hz >= kFitLoHz && hz <= kFitHiHz;
        }
        r_ = r;
        range_ = range;
        const ToneBands s = Spread(b, r); // the bands as they were, spaced
        best_b_ = s;
        start_b_ = s;
        best_e_ = Residual(s);
        start_e_ = best_e_;
        pass_ = 0;
        band_ = 0;
        f_    = Lo(0);
        cur_e_ = best_e_;
        done_ = false;
        steps_ = 0;
        band_first_ = true;
    }

    // One candidate; true when the search has finished.
    bool Step()
    {
        if(done_)
            return true;
        ToneBands t = best_b_;
        Hz(t, band_)  = f_;
        ++steps_;
        if(Spaced(t)) // too close to a neighbour: not a candidate
        {
            const double e = Residual(t);
            if(e < band_best_e_ || band_first_)
            {
                band_best_e_ = e;
                band_best_f_ = f_;
                band_first_  = false;
            }
        }
        f_ *= kStep;
        if(f_ > Hi(band_) * 1.0001)
        {
            if(!band_first_ && band_best_e_ < cur_e_)
            {
                Hz(best_b_, band_) = band_best_f_;
                cur_e_             = band_best_e_;
                best_e_            = band_best_e_;
            }
            band_first_ = true;
            if(++band_ == 3)
            {
                band_ = 0;
                if(++pass_ == kPasses)
                {
                    // not worth a move unless it clearly fits better (10% of the residual)
                    if(best_e_ > 0.9 * start_e_)
                    {
                        best_b_ = start_b_;
                        best_e_ = start_e_;
                    }
                    done_ = true;
                    return true;
                }
            }
            f_ = Lo(band_);
        }
        return false;
    }
    bool      Done() const { return done_; }
    ToneBands Result() const { return best_b_; }
    // RMS residual (dB) before and after.
    double StartRms() const { return start_e_; }
    double ResultRms() const { return best_e_; }
    int    Steps() const { return steps_; }

  private:
    // The order: LOW, HIGH, MID (the shelves set the ends, the bell what's left).
    double& Hz(ToneBands& b, int k) const { return k == 0 ? b.low_hz : k == 1 ? b.high_hz : b.mid_hz; }
    double  Hz(const ToneBands& b, int k) const { return k == 0 ? b.low_hz : k == 1 ? b.high_hz : b.mid_hz; }
    double  Lo(int k) const { return k == 0 ? r_.low_lo : k == 1 ? r_.high_lo : r_.mid_lo; }
    double  Hi(int k) const { return k == 0 ? r_.low_hi : k == 1 ? r_.high_hi : r_.mid_hi; }

    double Residual(const ToneBands& b) const
    {
        const ToneGains g = detail::FitJoint(want_, valid_, b, range_);
        double          e = 0.0;
        int             n = 0;
        for(int c = 0; c < detail::kCols; ++c)
        {
            if(!valid_[c])
                continue;
            const double d = static_cast<double>(want_[c]) - ToneDb(b, g, ScopeColumnHz(c));
            e += d * d;
            ++n;
        }
        return n > 0 ? std::sqrt(e / n) : 0.0;
    }

    float      want_[detail::kCols] = {};
    bool       valid_[detail::kCols] = {};
    BandRanges r_;
    ToneBands  best_b_, start_b_;
    double     range_ = 12.0, best_e_ = 0.0, start_e_ = 0.0, cur_e_ = 0.0, f_ = 0.0;
    double     band_best_e_ = 0.0, band_best_f_ = 0.0;
    int        pass_ = 0, band_ = 0, steps_ = 0;
    bool       done_ = true, band_first_ = true;
};

// ------------------------------------------------------------------------------- limiter

// The limiter's input as 5 ms windows of peak and power over the last 8 s (TARGETS.md),
// in 0.1 dB steps (int16, 6.4 KB: DTCM is full, so the firmware puts it in D2 or SDRAM).
// The callback's blocks feed it; the main loop solves on it.
class LimiterWindows
{
  public:
    static constexpr int   kWindows  = 1600;          // 8 s of 5 ms
    static constexpr float kFloorDb  = -120.0f;

    LimiterWindows() { Clear(); }
    void Clear()
    {
        for(int i = 0; i < kWindows; ++i)
            peak_[i] = power_[i] = static_cast<int16_t>(kFloorDb * 10.0f);
        n_ = head_ = 0;
    }

    // One window: its largest |sample| of either channel, and its mean power (L^2 + R^2) / 2.
    void Push(float peak, float power)
    {
        peak_[head_]  = Q(20.0f * std::log10(peak > 1e-9f ? peak : 1e-9f));
        power_[head_] = Q(10.0f * std::log10(power > 1e-18f ? power : 1e-18f));
        head_         = (head_ + 1) % kWindows;
        n_            = n_ < kWindows ? n_ + 1 : kWindows;
    }
    int   Count() const { return n_; }
    float PeakDb(int i) const { return 0.1f * static_cast<float>(peak_[Index(i)]); }
    float PowerDb(int i) const { return 0.1f * static_cast<float>(power_[Index(i)]); }

  private:
    static int16_t Q(float db)
    {
        const long v = std::lround(db * 10.0f);
        return static_cast<int16_t>(v < -32000 ? -32000 : v > 32000 ? 32000 : v);
    }
    int Index(int i) const { return (head_ - n_ + i + 2 * kWindows) % kWindows; } // oldest first

    int16_t peak_[kWindows];
    int16_t power_[kWindows];
    int     n_ = 0, head_ = 0;
};

// The output's peak to loudness ratio (dB) a drive would give, by a model of the limiter run
// on its input: gain reduction where a window's peak passes the ceiling, held by the release,
// takes the window's power down; peaks under the ceiling stay where they are.
// MATCH.md: anchored at the drive now, within 0.83 dB of the rendered PLR across +-8 dB of
// drive on the corpus (tools/match_probe.py).
inline float PredictPlr(const LimiterWindows& w, float drive_db, float ceiling_db, float release_ms)
{
    const int n = w.Count();
    if(n == 0)
        return 0.0f;
    const double a   = std::exp(-0.005 / (static_cast<double>(release_ms) * 0.001));
    const double d   = static_cast<double>(drive_db), c = static_cast<double>(ceiling_db);
    double       env = 0.0, sum = 0.0, pmax = -1e9;
    for(int i = 0; i < n; ++i)
    {
        const double p  = static_cast<double>(w.PeakDb(i));
        const double gr = p + d - c;
        env             = std::fmax(gr > 0.0 ? gr : 0.0, env * a);
        sum += std::pow(10.0, (static_cast<double>(w.PowerDb(i)) + d - env) / 10.0);
        pmax = std::fmax(pmax, p);
    }
    const double loud = 10.0 * std::log10(sum / n + 1e-30);
    const double top  = std::fmin(pmax + d, c);
    return static_cast<float>(top - loud);
}

struct DriveTarget
{
    float drive     = 0.0f; // dB on the limiter
    bool  reachable = true; // false: the target crest is past what the limiter can give (the
                            // drive shown is where it stops getting closer)
};

// LIMIT's target: the drive whose predicted PLR, anchored at the PLR measured now (at the
// drive now), equals the target's. PLR falls with drive and flattens where the limiter can't
// take any more off (about 16 dB of drive on the corpus), so past the floor the target is
// the smallest drive within 0.5 dB of it.
inline DriveTarget SolveLimitDrive(const LimiterWindows& w, float target_plr, float measured_plr, float drive_now,
                                   float ceiling_db, float release_ms, float max_drive = 30.0f)
{
    const float bias = measured_plr - PredictPlr(w, drive_now, ceiling_db, release_ms);
    auto        plr  = [&](float d) { return PredictPlr(w, d, ceiling_db, release_ms) + bias; };
    DriveTarget t;
    if(plr(0.0f) <= target_plr)
        return t; // already at or under the target crest with no drive
    const float floor_plr = plr(max_drive);
    if(floor_plr > target_plr + 0.5f)
    {
        t.reachable = false;
        target_plr  = floor_plr + 0.5f;
    }
    float lo = 0.0f, hi = max_drive;
    for(int it = 0; it < 12; ++it) // 30 dB / 2^12: under 0.01 dB
    {
        const float mid = 0.5f * (lo + hi);
        (plr(mid) > target_plr ? lo : hi) = mid;
    }
    t.drive = hi;
    // Near the floor the model is at its least sure (on the reference tracks it promised
    // the last dB that the limiter never gave, and the target ran to 30 dB of drive): the
    // target stops at the knee: past the first 1 dB taken off (under it the peaks may not
    // reach the ceiling yet), the first drive where 2 dB more takes under 0.3 dB off.
    const float top = plr(0.0f);
    for(float d = 0.0f; d + 2.0f <= t.drive; d += 1.0f)
        if(top - plr(d) >= 1.0f && plr(d) - plr(d + 2.0f) < 0.3f)
        {
            t.drive     = d;
            t.reachable = false;
            break;
        }
    return t;
}

// ------------------------------------------------------------------------------- width, level

// WIDTH's target: the side gain (1 = as it comes, 0-2) that gives the target's side-to-mid
// power ratio. Measured before the width stage, so the knob doesn't move its own measure.
inline float WidthTarget(float side_over_mid_target, float side_over_mid_in)
{
    // Next to no side (a mono passage; on the reference tracks a breakdown's 0.001):
    // nothing to widen, leave it rather than ask for 200%.
    if(side_over_mid_in < 0.005f)
        return 1.0f;
    const float w = std::sqrt(side_over_mid_target / side_over_mid_in);
    return w < 0.0f ? 0.0f : w > 2.0f ? 2.0f : w;
}

// IN's target (mini L): the gain that puts the input's loudness (before IN, gated) at the
// level the presets expect (TARGETS.md: -18 dBFS RMS until M9's tuning fixes it).
constexpr float kPresetInputDb = -18.0f;
inline float InputGainTarget(float input_loudness_db) { return kPresetInputDb - input_loudness_db; }

// ------------------------------------------------------------------------------- holding

// A target is frozen while its knob moves and for kHoldMs after (until the 8 s averages have
// refilled enough to trust), and reads as MEASURING until kSettleMs of programme have been
// seen since the last change (TARGETS.md, Rolling targets).
class TargetHold
{
  public:
    static constexpr uint32_t kHoldMs = 3000, kSettleMs = 3000;

    // now_ms: the main loop's clock; moving: the knob moved this tick; programme: this tick
    // counted (loud enough, no glitch, the gate open); fresh: the solver's newest value.
    void Tick(uint32_t now_ms, bool moving, bool programme, float fresh)
    {
        if(moving)
        {
            moved_ms_ = now_ms;
            seen_ms_  = 0;
            any_move_ = true;
        }
        if(!moving && programme && last_ms_ != 0)
            seen_ms_ += now_ms - last_ms_;
        last_ms_ = now_ms;
        const bool held = any_move_ && now_ms - moved_ms_ < kHoldMs;
        if(!held && (seen_ms_ >= kSettleMs || !has_))
        {
            value_ = fresh;
            has_   = seen_ms_ >= kSettleMs || has_;
        }
    }
    float Value() const { return value_; }
    bool  Measuring() const { return seen_ms_ < kSettleMs; }

  private:
    float    value_ = 0.0f;
    uint32_t moved_ms_ = 0, last_ms_ = 0, seen_ms_ = 0;
    bool     any_move_ = false, has_ = false;
};

// ------------------------------------------------------------------------------- rolling

// A 5 ms window of what the targets measure (EngineSums as means; peaks the most),
// with the bands' gain reduction and whether a glitch played.
struct Window
{
    float in_power = 0.0f, in_mid = 0.0f, in_side = 0.0f, in_peak = 0.0f;
    float wid_mid = 0.0f, wid_side = 0.0f;
    float lim_power = 0.0f, lim_peak = 0.0f;
    float out_power = 0.0f, out_mid = 0.0f, out_side = 0.0f, out_peak = 0.0f;
    float gr[3]  = {};
    bool  glitch = false;
};

// The callback's side: each block's sums into the window; Add says when one is complete.
class WindowSum
{
  public:
    static constexpr int kSamples = 240; // 5 ms at 48 kHz

    WindowSum() {}

    bool Add(const ::pollen::EngineSums& s, const float (&gr_db)[3], bool glitch, Window& out)
    {
        a_.in_power += s.in_power;
        a_.in_mid += s.in_mid;
        a_.in_side += s.in_side;
        a_.wid_mid += s.wid_mid;
        a_.wid_side += s.wid_side;
        a_.lim_power += s.lim_power;
        a_.out_power += s.out_power;
        a_.out_mid += s.out_mid;
        a_.out_side += s.out_side;
        a_.in_peak  = std::fmax(a_.in_peak, s.in_peak);
        a_.lim_peak = std::fmax(a_.lim_peak, s.lim_peak);
        a_.out_peak = std::fmax(a_.out_peak, s.out_peak);
        for(int b = 0; b < 3; ++b)
            a_.gr[b] += gr_db[b] * static_cast<float>(s.n);
        a_.glitch = a_.glitch || glitch;
        n_ += s.n;
        if(n_ < kSamples)
            return false;
        const float k = 1.0f / static_cast<float>(n_);
        out           = a_;
        for(float* v : {&out.in_power, &out.in_mid, &out.in_side, &out.wid_mid, &out.wid_side, &out.lim_power,
                        &out.out_power, &out.out_mid, &out.out_side, &out.gr[0], &out.gr[1], &out.gr[2]})
            *v *= k;
        a_ = Window{};
        n_ = 0;
        return true;
    }

  private:
    Window a_;
    int    n_ = 0;
};

// The rolling targets, one per targeted control (TARGETS.md, Targets and the knobs).
enum TargetId : int
{
    kTargetLow,     // K3 LOW, dB
    kTargetMid,     // K4 MID, dB
    kTargetHigh,    // K5 HIGH, dB
    kTargetTilt,    // SHIFT + K5 TILT, dB
    kTargetComp,    // K6 COMP drive, dB
    kTargetBalance, // SHIFT + K6 BALANCE, dB
    kTargetLimit,   // mini R LIMIT drive, dB
    kTargetWidth,   // K8 WIDTH, the side's gain (1 = 100%)
    kTargetIn,      // mini L IN, dB
    kNumTargets
};

struct KnobTarget
{
    float value     = 0.0f; // in the control's own units (physical, as ParamDef reads it)
    bool  has       = false; // a target to show (a target loaded, something measured)
    bool  measuring = true;  // under 3 s of programme since the last change: hollow
    bool  reachable = true;  // false: the control's range stops short; value is its end
};

struct Targets
{
    KnobTarget t[kNumTargets];
    const KnobTarget& operator[](int i) const { return t[i]; }
};

// What the solvers need from the chain as it is now.
struct SolveIn
{
    uint32_t      now_ms = 0;
    const Target* target = nullptr;
    const float*  live   = nullptr; // the analyser's average of the output, untilted dB; null if it's on IN
    ToneBands     bands;            // the EQ's frequencies as set
    ToneGains     gains;            // its gains as they are (BASE + knob)
    float         lim_drive = 0.0f, ceiling_db = -0.3f, lim_release_ms = 76.0f;
    float         comp_drive = 0.0f, balance = 0.0f, ratio = 4.0f; // ratio: the mid band's
    float         width = 1.0f, in_db = 0.0f;
    bool          moving[kNumTargets] = {}; // the control moved this tick: its target holds
    bool          limit = true;             // solve LIMIT this time (the dearest; 1 Hz is plenty)
};

// The main loop's side: the last 8 s of windows that count as programme (not more than
// 20 dB under the loudest of the last 8 s, no glitch playing) and the targets solved on them.
class Rolling
{
  public:
    static constexpr float kGateDb = 20.0f, kSeconds = 8.0f, kWindowS = 0.005f;
    static constexpr float kToneRange = 12.0f, kCompMax = 36.0f, kBalanceMax = 12.0f, kLimitMax = 30.0f;
    // The tone fit's damping (FitOne's ridge; the user, 2026-12-16: light). On the reference
    // tracks against each other it took the gains at their ends after one MATCH from 39 of
    // 256 to 11, for 0.06 dB more residual (host/match_sim.cpp).
    static constexpr double kToneRidge = 3.0;

    Rolling() { Clear(); }

    void Clear()
    {
        lim_.Clear();
        out_.Clear();
        in_pow_ = in_w_ = wid_mid_ = wid_side_ = w_ = 0.0;
        for(double& g : gr_)
            g = 0.0;
        loud_ = in_loud_ = -200.0f;
        prog_            = false;
        last_limit_      = 0.0f;
        limit_reach_     = true;
        for(TargetHold& h : hold_)
            h = TargetHold{};
    }

    void Push(const Window& w)
    {
        constexpr double a    = static_cast<double>(kWindowS / kSeconds); // an 8 s one-pole a window
        constexpr float  fall = kGateDb * kWindowS / kSeconds;           // the hold falls 20 dB in 8 s
        // IN on its own gate (IN can silence what comes after it)
        const float in_db = 10.0f * std::log10(w.in_power > 1e-18f ? w.in_power : 1e-18f);
        in_loud_          = std::fmax(in_db, in_loud_ - fall);
        if(!w.glitch && w.in_power > 1e-12f && in_db >= in_loud_ - kGateDb)
        {
            in_pow_ += (static_cast<double>(w.in_power) - in_pow_) * a;
            in_w_ += (1.0 - in_w_) * a;
        }
        const float db = 10.0f * std::log10(w.lim_power > 1e-18f ? w.lim_power : 1e-18f);
        loud_          = std::fmax(db, loud_ - fall);
        if(w.glitch || w.lim_power <= 1e-12f || db < loud_ - kGateDb)
            return;
        prog_ = true;
        lim_.Push(w.lim_peak, w.lim_power);
        out_.Push(w.out_peak, w.out_power);
        wid_mid_ += (static_cast<double>(w.wid_mid) - wid_mid_) * a;
        wid_side_ += (static_cast<double>(w.wid_side) - wid_side_) * a;
        for(int b = 0; b < 3; ++b)
            gr_[b] += (static_cast<double>(w.gr[b]) - gr_[b]) * a;
        w_ += (1.0 - w_) * a; // what the one-poles have seen: their means are x / w_
    }

    // The output's peak to loudness over the windows kept (dB), as the target's PLR reads.
    float MeasuredPlr() const
    {
        const int n = out_.Count();
        if(n == 0)
            return 0.0f;
        double sum = 0.0, top = -1e9;
        for(int i = 0; i < n; ++i)
        {
            sum += std::pow(10.0, static_cast<double>(out_.PowerDb(i)) / 10.0);
            top = std::fmax(top, static_cast<double>(out_.PeakDb(i)));
        }
        return static_cast<float>(top - 10.0 * std::log10(sum / n + 1e-30));
    }
    float GrDb(int b) const { return w_ > 0.0 ? static_cast<float>(gr_[b] / w_) : 0.0f; }
    float SideOverMid() const { return wid_mid_ > 1e-15 ? static_cast<float>(wid_side_ / wid_mid_) : 0.0f; }
    float InLoudDb() const
    {
        return in_w_ > 0.0 && in_pow_ > 0.0 ? static_cast<float>(10.0 * std::log10(in_pow_ / in_w_)) : -200.0f;
    }

    // The targets now (each held while its control moves and 3 s after: TargetHold).
    void Solve(const SolveIn& in, Targets& out)
    {
        const bool prog = prog_;
        prog_           = false;
        float      fresh[kNumTargets] = {};
        bool       has[kNumTargets]   = {}, reach[kNumTargets];
        for(bool& r : reach)
            r = true;
        const Target* t = in.target;
        if(t != nullptr && t->valid && w_ > 0.0)
        {
            if(in.live != nullptr)
                Tone(*t, in, fresh, has, reach);
            const float slope = in.ratio > 1.01f ? 1.0f - 1.0f / in.ratio : 0.0f;
            if(slope > 0.0f && t->HasGr())
            {
                // COMP (P11): the drive that brings the mid band's average reduction to the
                // target's; BALANCE: the low-high difference, the same way (each dB of drive
                // over the threshold takes 1 - 1/RATIO dB off)
                const float c = in.comp_drive + (t->GrDb(1) - GrDb(1)) / slope;
                const float d = (t->GrDb(2) - t->GrDb(0)) - (GrDb(2) - GrDb(0));
                const float b = in.balance + d / slope;
                fresh[kTargetComp]    = Clamp(c, 0.0f, kCompMax, reach[kTargetComp]);
                fresh[kTargetBalance] = Clamp(b, -kBalanceMax, kBalanceMax, reach[kTargetBalance]);
                has[kTargetComp] = has[kTargetBalance] = true;
            }
            if(in.limit && lim_.Count() > 0)
            {
                const DriveTarget d = SolveLimitDrive(lim_, t->PlrDb(), MeasuredPlr(), in.lim_drive, in.ceiling_db,
                                                      in.lim_release_ms, kLimitMax);
                last_limit_  = d.drive;
                limit_reach_ = d.reachable;
            }
            fresh[kTargetLimit] = last_limit_;
            reach[kTargetLimit] = limit_reach_;
            has[kTargetLimit]   = lim_.Count() > 0;
            fresh[kTargetWidth] = WidthTarget(t->SideMid(), SideOverMid());
            has[kTargetWidth]   = wid_mid_ > 0.0;
        }
        if(in_w_ > 0.0)
        {
            fresh[kTargetIn] = InputGainTarget(InLoudDb());
            has[kTargetIn]   = true;
        }
        for(int i = 0; i < kNumTargets; ++i)
        {
            hold_[i].Tick(in.now_ms, in.moving[i], prog, fresh[i]);
            out.t[i].value     = hold_[i].Value();
            out.t[i].has       = has[i];
            out.t[i].measuring = hold_[i].Measuring();
            out.t[i].reachable = reach[i];
        }
    }

  private:
    static float Clamp(float v, float lo, float hi, bool& reach)
    {
        reach = v >= lo && v <= hi;
        return v < lo ? lo : v > hi ? hi : v;
    }

  public:
    // The target's spectrum level-matched to the live average (over 100 Hz-5 kHz), minus
    // the live: what the tone controls have to add (dB per column). False with nothing to
    // compare. valid[c]: both above the analyser's floor.
    static bool ToneDiff(const Target& t, const float* live, float* diff, bool* valid)
    {
        constexpr int kCols = ScopeData::kColumns;
        double        off   = 0.0;
        int           n     = 0;
        for(int c = 0; c < kCols; ++c)
        {
            valid[c] = live[c] > ScopeData::kFloorDb + 1.0f && t.Db(c) > ScopeData::kFloorDb + 1.0f;
            if(valid[c] && InNormBand(c))
            {
                off += static_cast<double>(live[c] - t.Db(c));
                ++n;
            }
        }
        if(n == 0)
            return false;
        off /= n;
        for(int c = 0; c < kCols; ++c)
            diff[c] = static_cast<float>(static_cast<double>(t.Db(c)) + off - static_cast<double>(live[c]));
        return true;
    }

    // The CV outs' DIFF L / M / H (core/cv_sources.h): ToneDiff averaged over each
    // compressor band's columns (LOW below xo_lo, MID to xo_hi, HIGH above), dB the target
    // has more than the output. False (and zeros) with no target or no output.
    static bool ToneBandDiffs(const Target& t, const float* live, float xo_lo, float xo_hi, float (&out)[3])
    {
        constexpr int kCols = ScopeData::kColumns;
        bool          valid[kCols];
        float         diff[kCols];
        out[0] = out[1] = out[2] = 0.0f;
        if(!live || !ToneDiff(t, live, diff, valid))
            return false;
        double sum[3] = {};
        int    n[3]   = {};
        for(int c = 0; c < kCols; ++c)
            if(valid[c])
            {
                const double hz = ScopeColumnHz(c);
                const int    b  = hz < static_cast<double>(xo_lo) ? 0 : hz < static_cast<double>(xo_hi) ? 1 : 2;
                sum[b] += static_cast<double>(diff[c]);
                ++n[b];
            }
        for(int b = 0; b < 3; ++b)
            out[b] = n[b] ? static_cast<float>(sum[b] / n[b]) : 0.0f;
        return true;
    }

  private:
    // The tone targets: the difference (ToneDiff) fitted on TILT, then LOW and HIGH, then MID.
    void Tone(const Target& t, const SolveIn& in, float* fresh, bool* has, bool* reach) const
    {
        constexpr int kCols = ScopeData::kColumns;
        bool          valid[kCols];
        float         diff[kCols];
        if(!ToneDiff(t, in.live, diff, valid))
            return;
        for(int c = 0; c < kCols; ++c) // not the extremes, as the band fit (BandFit::Start)
            valid[c] = valid[c] && ScopeColumnHz(c) >= BandFit::kFitLoHz && ScopeColumnHz(c) <= BandFit::kFitHiHz;
        const ToneGains g  = FitTone(diff, valid, in.bands, in.gains, 18.0, kToneRidge);
        const double    v[4] = {g.low, g.mid, g.high, g.tilt};
        const int       id[4] = {kTargetLow, kTargetMid, kTargetHigh, kTargetTilt};
        for(int k = 0; k < 4; ++k)
        {
            fresh[id[k]] = Clamp(static_cast<float>(v[k]), -kToneRange, kToneRange, reach[id[k]]);
            has[id[k]]   = true;
        }
    }

    LimiterWindows lim_, out_; // 12.8 KB: the firmware keeps a Rolling in D2
    double         in_pow_, in_w_, wid_mid_, wid_side_, gr_[3], w_;
    float          loud_, in_loud_, last_limit_;
    bool           prog_, limit_reach_;
    TargetHold     hold_[kNumTargets];
};

} // namespace pollen::core::match
