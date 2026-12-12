// Pollen core: rolling targets (docs/plans/MATCH.md, docs/plans/TARGETS.md). Platform-free.
//
// Pollen listens to the chain and works out, for each mastering knob, the value that would
// meet the target (the preset's reference): the tone (TILT, LOW, MID, HIGH), the limiter's
// drive for the target's crest, the width, and the input level. Targets are shown, never
// applied unasked. Each is worked out from what its knob doesn't change, or with the knob's
// known effect taken out, so a target doesn't run after the hand.
//
// Step 1 of M7 part 1: the solvers. The rolling accumulators and the firmware wiring come
// with the screens.
#pragma once
#include <cmath>
#include <complex>
#include <cstdint>

#include "core/scope.h"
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
    template <typename Pick>
    double FitOne(const ToneBands& b, ToneGains g, Pick pick, const float* want, const bool* valid, int c0, int c1,
                  double lo, double hi)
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
inline ToneGains FitTone(const float* diff, const bool* valid, const ToneBands& b, const ToneGains& now,
                         double range = 18.0)
{
    float want[detail::kCols];
    for(int c = 0; c < detail::kCols; ++c) // the response that would remove the difference
        want[c] = static_cast<float>(ToneDb(b, now, ScopeColumnHz(c)) + static_cast<double>(diff[c]));

    ToneGains g; // flat, then each control in turn
    g.tilt = detail::FitOne(
        b, g, [](ToneGains& t) -> double& { return t.tilt; }, want, valid, detail::ColOf(200.0),
        detail::ColOf(5000.0), -range, range);
    g.low = detail::FitOne(
        b, g, [](ToneGains& t) -> double& { return t.low; }, want, valid, 0, detail::ColOf(b.low_hz * 2.83),
        -range, range);
    g.high = detail::FitOne(
        b, g, [](ToneGains& t) -> double& { return t.high; }, want, valid, detail::ColOf(b.high_hz / 2.83),
        detail::kCols - 1, -range, range);
    const double w = std::pow(2.0, 1.0 / b.mid_q); // about the bell's width either side
    g.mid          = detail::FitOne(
        b, g, [](ToneGains& t) -> double& { return t.mid; }, want, valid, detail::ColOf(b.mid_hz / w),
        detail::ColOf(b.mid_hz * w), -range, range);
    return g;
}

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

} // namespace pollen::core::match
