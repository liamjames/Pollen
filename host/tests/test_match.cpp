// Rolling targets (core/match.h): the tone fit, the limiter's drive for a target crest,
// width, and the hold that keeps a target still while its knob moves.
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#include "core/match.h"
#include "dsp/master/limiter.h"
#include "test.h"

using namespace pollen;
namespace m = pollen::core::match;

namespace
{
constexpr int kCols = core::ScopeData::kColumns;

// A difference (target minus live) that the controls `g` would remove exactly.
void DiffOf(const m::ToneBands& b, const m::ToneGains& g, float* diff)
{
    for(int c = 0; c < kCols; ++c)
        diff[c] = static_cast<float>(m::ToneDb(b, g, core::ScopeColumnHz(c)));
}

// RMS over the columns of `diff` minus what the fitted gains (added to `now`) remove.
double Residual(const m::ToneBands& b, const m::ToneGains& now, const m::ToneGains& fit, const float* diff)
{
    double s = 0.0;
    for(int c = 0; c < kCols; ++c)
    {
        const double f = core::ScopeColumnHz(c);
        const double e = (m::ToneDb(b, fit, f) - m::ToneDb(b, now, f)) - diff[c];
        s += e * e;
    }
    return std::sqrt(s / kCols);
}

// Drums with a bass line: a kick every beat, a snare on 2 and 4, hats on the eighths,
// a sub bass under it; 120 BPM, stereo (the hats and snare panned a little).
void Drums(std::vector<float>& l, std::vector<float>& r, double seconds, unsigned seed)
{
    const int    n    = static_cast<int>(seconds * 48000.0);
    const double beat = 0.5;
    l.assign(n, 0.0f);
    r.assign(n, 0.0f);
    std::mt19937                     rng(seed);
    std::normal_distribution<double> noise(0.0, 1.0);
    for(int i = 0; i < n; ++i)
    {
        const double t  = i / 48000.0;
        const double tb = std::fmod(t, beat), t8 = std::fmod(t, beat / 2), t2 = std::fmod(t, 2 * beat);
        const double kick  = 0.9 * std::exp(-tb * 18.0) * std::sin(2 * dsp::kPiD * (50.0 + 90.0 * std::exp(-tb * 40.0)) * tb);
        const double snare = (t2 >= beat && t2 < beat + 0.2) ? 0.5 * std::exp(-(t2 - beat) * 22.0) * noise(rng) : 0.0;
        const double hat   = 0.12 * std::exp(-t8 * 90.0) * noise(rng);
        const double bass  = 0.25 * std::sin(2 * dsp::kPiD * 55.0 * t);
        l[i] = static_cast<float>(0.5 * (kick + bass + 1.1 * snare + 0.8 * hat));
        r[i] = static_cast<float>(0.5 * (kick + bass + 0.9 * snare + 1.2 * hat));
    }
}

double Plr(const std::vector<float>& l, const std::vector<float>& r, size_t from)
{
    double pk = 0.0, pw = 0.0;
    for(size_t i = from; i < l.size(); ++i)
    {
        pk = std::max({pk, std::fabs(double(l[i])), std::fabs(double(r[i]))});
        pw += 0.5 * (double(l[i]) * l[i] + double(r[i]) * r[i]);
    }
    return 20.0 * std::log10(pk) - 10.0 * std::log10(pw / double(l.size() - from));
}

void Windows(const std::vector<float>& l, const std::vector<float>& r, m::LimiterWindows& w)
{
    w.Clear();
    for(size_t i = 0; i + 240 <= l.size(); i += 240)
    {
        float pk = 0.0f, pw = 0.0f;
        for(size_t j = i; j < i + 240; ++j)
        {
            pk = std::max({pk, std::fabs(l[j]), std::fabs(r[j])});
            pw += 0.5f * (l[j] * l[j] + r[j] * r[j]);
        }
        w.Push(pk, pw / 240.0f);
    }
}

double RenderPlr(const std::vector<float>& l0, const std::vector<float>& r0, float drive, bool auto_release)
{
    static dsp::Limiter lim;
    lim.Init();
    dsp::LimiterSettings s;
    s.ceiling_db   = -1.0f;
    s.drive_db     = drive;
    s.release_ms   = 80.0f;
    s.auto_release = auto_release;
    s.makeup       = true;
    lim.Set(s);
    std::vector<float> l = l0, r = r0;
    for(size_t i = 0; i < l.size(); i += 48)
        lim.Process(&l[i], &r[i], int(std::min<size_t>(48, l.size() - i)));
    return Plr(l, r, 48000); // the first second out: the limiter settling
}
} // namespace

TEST(match_tone_fit_finds_each_control)
{
    const m::ToneBands b;
    float              diff[kCols];
    double             worst = 0.0;
    // Each control alone, and a mix, from a flat start and from a non-flat one.
    const m::ToneGains cases[] = {{3, 0, 0, 0}, {0, -4, 0, 0}, {0, 0, 2.5, 0}, {0, 0, 0, 5}, {1, -3, 2, 4}, {-2, 6, -3, -2}};
    for(const auto& want : cases)
        for(const m::ToneGains now : {m::ToneGains{}, m::ToneGains{1.5, 2, -1, 0}})
        {
            // the live signal has `now` on it; the target wants `want`: the difference
            // between them is what the fit has to explain
            for(int c = 0; c < kCols; ++c)
            {
                const double f = core::ScopeColumnHz(c);
                diff[c]        = static_cast<float>(m::ToneDb(b, want, f) - m::ToneDb(b, now, f));
            }
            const m::ToneGains fit = m::FitTone(diff, nullptr, b, now);
            worst                  = std::max(worst, Residual(b, now, fit, diff));
        }
    METRIC("match_tone_fit_residual_rms %.3f dB (worst of 12; target < 0.5)", worst);
    CHECK(worst < 0.5);

    // A pure tilt is TILT's alone: the shelves and the bell stay near zero.
    DiffOf(b, {3, 0, 0, 0}, diff);
    const m::ToneGains t = m::FitTone(diff, nullptr, b, {});
    METRIC("match_tone_fit_pure_tilt tilt %.2f low %.2f mid %.2f high %.2f dB", t.tilt, t.low, t.mid, t.high);
    CHECK(std::fabs(t.tilt - 3.0) < 0.3);
    CHECK(std::fabs(t.low) < 0.5 && std::fabs(t.mid) < 0.5 && std::fabs(t.high) < 0.5);
}

TEST(match_tone_fit_skips_floor_columns)
{
    const m::ToneBands b;
    float              diff[kCols];
    bool               valid[kCols];
    DiffOf(b, {0, 0, 0, 4}, diff);
    for(int c = 0; c < kCols; ++c)
    {
        valid[c] = c < 110;
        if(!valid[c])
            diff[c] = -60.0f; // the floor: no signal up there
    }
    const m::ToneGains g = m::FitTone(diff, valid, b, {});
    // Above the floor nothing is known, so only the measured columns are judged: the
    // curve there must match, and the floor's -60 dB must not drag the HIGH shelf down.
    double s = 0.0;
    int    n = 0;
    for(int c = 0; c < kCols; ++c)
        if(valid[c])
        {
            const double e = m::ToneDb(b, g, core::ScopeColumnHz(c)) - diff[c];
            s += e * e;
            ++n;
        }
    const double rms = std::sqrt(s / n);
    METRIC("match_tone_fit_with_floor residual %.3f dB under 8 kHz, high %.2f tilt %.2f dB (high shelf +4 wanted)", rms,
           g.high, g.tilt);
    CHECK(rms < 0.5);
    CHECK(g.high > 1.0);
}

TEST(match_limit_drive_predicts_the_limiters_crest)
{
    std::vector<float> l, r;
    Drums(l, r, 9.0, 7);
    m::LimiterWindows w;
    Windows(l, r, w); // the newest 8 s
    const float drives[] = {0, 4, 8, 12, 16, 20, 24};
    double      meas[7];
    for(int i = 0; i < 7; ++i)
        meas[i] = RenderPlr(l, r, drives[i], false);
    double worst = 0.0;
    for(int now = 1; now <= 4; ++now) // anchored at 4, 8, 12, 16 dB
    {
        const double bias = meas[now] - m::PredictPlr(w, drives[now], -1.0f, 80.0f);
        for(int i = 0; i < 7; ++i)
            if(std::fabs(drives[i] - drives[now]) <= 8.0f)
                worst = std::max(worst, std::fabs(m::PredictPlr(w, drives[i], -1.0f, 80.0f) + bias - meas[i]));
    }
    METRIC("match_limit_plr rendered %.1f %.1f %.1f %.1f %.1f %.1f %.1f dB at 0-24 dB of drive", meas[0], meas[1],
           meas[2], meas[3], meas[4], meas[5], meas[6]);
    METRIC("match_limit_plr_err %.2f dB (anchored, +-8 dB of drive; MATCH.md: within 1)", worst);
    CHECK(worst < 1.0);

    // The solver: from 4 dB of drive, aim for the crest that 12 dB gave.
    const m::DriveTarget t = m::SolveLimitDrive(w, float(meas[3]), float(meas[1]), 4.0f, -1.0f, 80.0f);
    const double         got = RenderPlr(l, r, t.drive, false);
    METRIC("match_limit_solve target %.2f dB PLR: drive %.1f dB gives %.2f (error %.2f)", meas[3], t.drive, got,
           got - meas[3]);
    CHECK(t.reachable && std::fabs(got - meas[3]) < 1.0);

    // With AUTO release (the factory presets' setting) the model is rougher: report it.
    const double a4 = RenderPlr(l, r, 4.0f, true), a12 = RenderPlr(l, r, 12.0f, true);
    const double pa = m::PredictPlr(w, 12.0f, -1.0f, 80.0f) - m::PredictPlr(w, 4.0f, -1.0f, 80.0f);
    METRIC("match_limit_plr_err_auto_release %.2f dB (4 -> 12 dB of drive)", std::fabs(a4 + pa - a12));

    // A crest the limiter can't reach: flagged, and the drive where it stops getting closer.
    const m::DriveTarget far = m::SolveLimitDrive(w, 1.0f, float(meas[1]), 4.0f, -1.0f, 80.0f);
    METRIC("match_limit_unreachable drive %.1f dB reachable %d", far.drive, far.reachable ? 1 : 0);
    CHECK(!far.reachable && far.drive < 30.0f);
    // Already under the target with no drive: zero.
    CHECK(m::SolveLimitDrive(w, 40.0f, float(meas[0]), 0.0f, -1.0f, 80.0f).drive == 0.0f);
}

TEST(match_width_and_level_targets)
{
    CHECK(std::fabs(m::WidthTarget(0.25f, 0.25f) - 1.0f) < 1e-6f);
    CHECK(std::fabs(m::WidthTarget(0.25f, 1.0f) - 0.5f) < 1e-6f);
    CHECK(m::WidthTarget(4.0f, 0.1f) == 2.0f); // clamped at 200%
    CHECK(m::WidthTarget(0.3f, 0.0f) == 1.0f); // mono in: leave it
    CHECK(std::fabs(m::InputGainTarget(-24.0f) - 6.0f) < 1e-6f);
}

TEST(match_target_holds_while_the_knob_moves)
{
    m::TargetHold h;
    uint32_t      t = 0;
    for(; t < 4000; t += 250) // 4 s of programme: settles on 5
        h.Tick(t, false, true, 5.0f);
    CHECK(!h.Measuring() && h.Value() == 5.0f);
    for(; t < 6000; t += 250) // the knob turns for 2 s; the solver's figure runs about
    {
        h.Tick(t, true, true, 5.0f + float(t % 1000) * 0.01f);
        CHECK(h.Value() == 5.0f && h.Measuring());
    }
    for(; t < 8750; t += 250) // still for 2.75 s: held (3 s), and measuring
    {
        h.Tick(t, false, true, 9.0f);
        CHECK(h.Value() == 5.0f);
    }
    for(; t < 10000; t += 250) // past 3 s of programme since the move: the new figure
        h.Tick(t, false, true, 9.0f);
    METRIC("match_hold value %.1f measuring %d after the knob rests 4 s", h.Value(), h.Measuring() ? 1 : 0);
    CHECK(h.Value() == 9.0f && !h.Measuring());
    // Silence doesn't count as programme: measuring again after a move, until 3 s of music.
    h.Tick(t, true, true, 9.0f);
    for(int k = 0; k < 20; ++k)
        h.Tick(t += 250, false, false, 2.0f);
    CHECK(h.Measuring() && h.Value() == 9.0f);
}
