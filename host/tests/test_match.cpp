// Rolling targets (core/match.h): the tone fit, the limiter's drive for a target crest,
// width, and the hold that keeps a target still while its knob moves.
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#include "core/match.h"
#include "core/engine_map.h"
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

// ------------------------------------------------------------------------------- rolling

namespace
{
// A target with flat tone at a level, a crest, a side-to-mid ratio and the bands' reduction.
core::Target FlatTarget(float plr, float side_mid, float gr0, float gr1, float gr2)
{
    core::Target t;
    t.valid       = true;
    t.trace.level = -300;
    t.plr         = core::target::Tenths(plr);
    t.side_mid    = uint16_t(side_mid * 10000.0f);
    t.gr[0]       = core::target::Tenths(gr0);
    t.gr[1]       = core::target::Tenths(gr1);
    t.gr[2]       = core::target::Tenths(gr2);
    return t;
}

// A steady window: power p (mid share mid_frac), the limiter's input the same, gain reduction gr.
m::Window Steady(float p, float side_over_mid, float g0, float g1, float g2)
{
    m::Window w;
    const float mid = p / (1.0f + side_over_mid), side = p - mid;
    w.in_power = w.lim_power = w.out_power = p;
    w.in_mid = w.out_mid = w.wid_mid = mid;
    w.in_side = w.out_side = w.wid_side = side;
    w.in_peak = w.lim_peak = w.out_peak = std::sqrt(p) * 4.0f; // a 12 dB crest
    w.gr[0] = g0;
    w.gr[1] = g1;
    w.gr[2] = g2;
    return w;
}
} // namespace

TEST(match_window_sum_makes_5ms_means)
{
    m::WindowSum s;
    m::Window    w;
    float        gr[3] = {1.0f, 2.0f, 3.0f};
    int          got   = 0;
    for(int b = 0; b < 10; ++b)
    {
        EngineSums e;
        e.n        = 48;
        e.in_power = 48.0f * (b < 5 ? 0.5f : 1.5f);
        e.out_peak = 0.1f * float(b % 5 + 1);
        gr[1]      = b < 5 ? 2.0f : 4.0f;
        if(s.Add(e, gr, b == 2, w))
        {
            ++got;
            CHECK(std::fabs(w.in_power - (got == 1 ? 0.5f : 1.5f)) < 1e-6f);
            CHECK(std::fabs(w.gr[1] - (got == 1 ? 2.0f : 4.0f)) < 1e-6f && std::fabs(w.gr[2] - 3.0f) < 1e-6f);
            CHECK(std::fabs(w.out_peak - 0.5f) < 1e-6f);
            CHECK(w.glitch == (got == 1));
        }
    }
    CHECK(got == 2);
}

TEST(match_rolling_solves_comp_balance_width_and_in)
{
    static m::Rolling r;
    r.Clear();
    const core::Target t = FlatTarget(10.0f, 0.4f, 2.0f, 5.0f, 6.0f);
    m::SolveIn         in;
    in.target     = &t;
    in.comp_drive = 3.0f;
    in.ratio      = 4.0f;
    in.width      = 1.0f;
    m::Targets out;
    uint32_t   now = 1;
    // 6 s of -24 dB programme: side 0.1 of the mid, the bands taking 3, 2, 3 dB off.
    for(int k = 0; k < 1200; ++k)
    {
        r.Push(Steady(std::pow(10.0f, -2.4f), 0.1f, 3.0f, 2.0f, 3.0f));
        if(k % 50 == 49)
        {
            in.now_ms = now += 250;
            r.Solve(in, out);
        }
    }
    METRIC("match_rolling comp %.2f bal %.2f width %.2f in %.2f measuring %d", out[m::kTargetComp].value,
           out[m::kTargetBalance].value, out[m::kTargetWidth].value, out[m::kTargetIn].value,
           out[m::kTargetComp].measuring ? 1 : 0);
    // COMP: 3 dB more reduction in the mid band at 0.75 dB a dB of drive: 4 dB more drive.
    CHECK(std::fabs(out[m::kTargetComp].value - 7.0f) < 0.05f && out[m::kTargetComp].has);
    // BALANCE: the target's high - low is 4 dB, the chain's 0: 5.33 dB toward the highs.
    CHECK(std::fabs(out[m::kTargetBalance].value - 4.0f / 0.75f) < 0.05f);
    CHECK(std::fabs(out[m::kTargetWidth].value - 2.0f) < 0.01f); // sqrt(0.4 / 0.1)
    CHECK(std::fabs(out[m::kTargetIn].value - 6.0f) < 0.05f);
    CHECK(!out[m::kTargetComp].measuring && out[m::kTargetComp].reachable);
    // No tone targets without the analyser's average of the output.
    CHECK(!out[m::kTargetLow].has && !out[m::kTargetTilt].has);
    // Asking for more than the range: the end, flagged.
    in.comp_drive = 34.0f;
    in.moving[m::kTargetComp] = false;
    for(int k = 0; k < 4; ++k)
    {
        in.now_ms = now += 250;
        r.Push(Steady(std::pow(10.0f, -2.4f), 0.1f, 3.0f, 2.0f, 3.0f));
        r.Solve(in, out);
    }
    CHECK(out[m::kTargetComp].value == m::Rolling::kCompMax && !out[m::kTargetComp].reachable);
}

TEST(match_rolling_gates_quiet_and_glitched_windows)
{
    static m::Rolling r;
    r.Clear();
    const core::Target t = FlatTarget(10.0f, 0.1f, 0.0f, 3.0f, 0.0f);
    m::SolveIn         in;
    in.target = &t;
    m::Targets out;
    // Loud programme with 2 dB of reduction, then a 30 dB quieter tail and glitched
    // windows with 10 dB: neither may move the averages.
    for(int k = 0; k < 800; ++k)
        r.Push(Steady(0.01f, 0.1f, 0.0f, 2.0f, 0.0f));
    for(int k = 0; k < 800; ++k)
    {
        r.Push(Steady(0.00001f, 0.1f, 0.0f, 10.0f, 0.0f));
        m::Window g = Steady(0.01f, 1.0f, 0.0f, 10.0f, 0.0f);
        g.glitch    = true;
        r.Push(g);
    }
    METRIC("match_rolling_gate mid gr %.2f dB side/mid %.3f in %.1f dB", r.GrDb(1), r.SideOverMid(), r.InLoudDb());
    CHECK(std::fabs(r.GrDb(1) - 2.0f) < 0.01f);
    CHECK(std::fabs(r.SideOverMid() - 0.1f) < 1e-3f);
    CHECK(std::fabs(r.InLoudDb() + 20.0f) < 0.01f);
    // Silence from the start: nothing measured, no target shown.
    r.Clear();
    for(int k = 0; k < 400; ++k)
        r.Push(m::Window{});
    in.now_ms = 1000;
    r.Solve(in, out);
    CHECK(!out[m::kTargetComp].has && !out[m::kTargetLimit].has && !out[m::kTargetIn].has);
}

TEST(match_rolling_tone_targets_from_the_spectrum)
{
    // The live output is the target's (flat) spectrum through a +4 dB tilt, 6 dB louder:
    // TILT's target is -4 from where it is (0), the others stay near 0.
    static m::Rolling r;
    r.Clear();
    core::Target t = FlatTarget(10.0f, 0.1f, 0, 0, 0);
    m::ToneBands b;
    m::ToneGains tilt;
    tilt.tilt = 4.0;
    float live[kCols];
    for(int c = 0; c < kCols; ++c)
        live[c] = t.Db(c) + 6.0f + float(m::ToneDb(b, tilt, core::ScopeColumnHz(c)));
    m::SolveIn in;
    in.target = &t;
    in.live   = live;
    in.bands  = b;
    m::Targets out;
    uint32_t   now = 1;
    for(int k = 0; k < 1000; ++k)
    {
        r.Push(Steady(0.01f, 0.1f, 0, 0, 0));
        if(k % 50 == 49)
        {
            in.now_ms = now += 250;
            r.Solve(in, out);
        }
    }
    METRIC("match_rolling_tone tilt %.2f low %.2f mid %.2f high %.2f", out[m::kTargetTilt].value,
           out[m::kTargetLow].value, out[m::kTargetMid].value, out[m::kTargetHigh].value);
    CHECK(std::fabs(out[m::kTargetTilt].value + 4.0f) < 0.3f);
    CHECK(std::fabs(out[m::kTargetLow].value) < 0.5f && std::fabs(out[m::kTargetHigh].value) < 0.5f);
    CHECK(std::fabs(out[m::kTargetMid].value) < 0.5f);
    // With the tilt already in place (the knob at +4 while the same was measured) the target
    // is where the knob is less the difference: 0.
    in.gains.tilt = 4.0;
    for(int k = 0; k < 400; ++k)
    {
        r.Push(Steady(0.01f, 0.1f, 0, 0, 0));
        if(k % 50 == 49)
        {
            in.now_ms = now += 250;
            r.Solve(in, out);
        }
    }
    CHECK(std::fabs(out[m::kTargetTilt].value) < 0.3f);
}

TEST(match_rolling_through_the_engine)
{
    // A take of the drums through the chain with LIMIT at 10 dB is the target; the same
    // drums with LIMIT at 2 dB: LIMIT's target comes out near 10 (or where the limiter
    // stops getting closer), WIDTH's near 100%.
    std::vector<float> l0, r0;
    Drums(l0, r0, 12.0, 7);
    pollen::core::ParamSet ps;
    ps.Defaults();
    auto run = [&](float drive, m::Rolling* roll, core::TargetTaker* take, float* plr_out) {
        static Engine e;
        e.Init();
        ps.SetPhysical(core::ParamId::kLimDrive, drive);
        e.Set(core::ToEngine(ps));
        e.Snap();
        EngineMeters   em;
        m::WindowSum   ws;
        m::Window      w;
        std::vector<float> ol(l0.size()), orr(r0.size());
        for(size_t i = 0; i + 48 <= l0.size(); i += 48)
        {
            const float* in[2]  = {&l0[i], &r0[i]};
            float*       out[2] = {&ol[i], &orr[i]};
            e.Process(in, out, 48, em);
            if(i < 48000 || !ws.Add(em.sums, em.band_gr_db, false, w))
                continue;
            if(roll)
                roll->Push(w);
            if(take)
            {
                take->Window(w.out_peak, w.out_power, w.out_side, w.out_mid);
                take->Gr(w.gr);
            }
        }
        *plr_out = float(Plr(ol, orr, 48000));
    };
    core::TargetTaker take;
    take.Start();
    float plr10 = 0.0f, plr2 = 0.0f;
    run(10.0f, nullptr, &take, &plr10);
    float flat[kCols];
    for(float& v : flat)
        v = -40.0f;
    take.Frame(flat);
    const core::Target t = take.Finish();
    static m::Rolling  r;
    r.Clear();
    run(2.0f, &r, nullptr, &plr2);
    m::SolveIn in;
    in.target     = &t;
    in.lim_drive  = 2.0f;
    in.ceiling_db = ps.Physical(core::ParamId::kCeiling);
    in.now_ms     = 5000;
    m::Targets out;
    r.Solve(in, out);
    METRIC("match_rolling_engine target plr %.1f (rendered %.1f), at 2 dB %.1f (measured %.1f): LIMIT target %.1f "
           "reachable %d, WIDTH %.2f",
           t.PlrDb(), plr10, plr2, r.MeasuredPlr(), out[m::kTargetLimit].value,
           out[m::kTargetLimit].reachable ? 1 : 0, out[m::kTargetWidth].value);
    CHECK(out[m::kTargetLimit].has);
    CHECK(std::fabs(out[m::kTargetLimit].value - 10.0f) < 2.0f || !out[m::kTargetLimit].reachable);
    CHECK(out[m::kTargetLimit].value > 4.0f);
    CHECK(std::fabs(out[m::kTargetWidth].value - 1.0f) < 0.05f);
}

TEST(match_band_fit_finds_the_frequencies)
{
    // A target that differs from the live by a low shelf at 60 Hz (+6 dB), a bell at 1.2 kHz
    // (-4 dB, Q 0.7) and a high shelf at 6 kHz (+4 dB), measured with the bands at 100 Hz,
    // 600 Hz and 10 kHz, gains flat: the fit moves each frequency to within 1/6 octave of
    // the real one and the residual falls.
    m::ToneBands real{60.0, 1200.0, 0.7, 6000.0}, now{100.0, 600.0, 0.7, 10000.0};
    const m::ToneGains g{0.0, 6.0, -4.0, 4.0};
    float diff[kCols];
    for(int c = 0; c < kCols; ++c)
        diff[c] = float(m::ToneDb(real, g, core::ScopeColumnHz(c)));
    m::BandFit f;
    f.Start(diff, nullptr, now, m::ToneGains{}, m::BandRanges{});
    int guard = 0;
    while(!f.Step() && ++guard < 1000)
    {
    }
    const m::ToneBands b = f.Result();
    METRIC("band fit: LOW %.0f Hz (60), MID %.0f Hz (1200), HIGH %.0f Hz (6000); residual %.2f -> %.2f dB RMS in %d "
           "steps",
           b.low_hz, b.mid_hz, b.high_hz, f.StartRms(), f.ResultRms(), f.Steps());
    auto oct = [](double a, double x) { return std::fabs(std::log2(a / x)); };
    CHECK(f.Done() && guard < 1000);
    CHECK(oct(b.low_hz, 60.0) <= 1.0 / 6.0 + 1e-6 && oct(b.mid_hz, 1200.0) <= 1.0 / 6.0 + 1e-6
          && oct(b.high_hz, 6000.0) <= 1.0 / 6.0 + 1e-6);
    CHECK(f.ResultRms() < 0.3 * f.StartRms());

    // already where they should be: nothing moves
    f.Start(diff, nullptr, real, m::ToneGains{}, m::BandRanges{});
    while(!f.Step())
    {
    }
    CHECK(f.Result().low_hz == 60.0 && f.Result().mid_hz == 1200.0 && f.Result().high_hz == 6000.0);
}

TEST(match_band_fit_keeps_the_bands_apart)
{
    // The user, 2026-12-14: one target took MID to about 100 Hz, the next pulled two bands
    // into the mids together. Whatever the target and wherever the bands start, the result
    // keeps LOW < MID < HIGH, each at least two octaves above the one below, within range.
    auto oct = [](double a, double x) { return std::log2(a / x); };
    const m::BandRanges r;

    // the case on the module: LOW 60 Hz, MID dragged down to 100 Hz; the target wants a low
    // shelf and a bell both around 300-400 Hz
    {
        const m::ToneBands real{300.0, 400.0, 0.7, 8000.0}, now{60.0, 100.0, 0.7, 8000.0};
        const m::ToneGains g{0.0, 5.0, 4.0, -3.0};
        float diff[kCols];
        for(int c = 0; c < kCols; ++c)
            diff[c] = float(m::ToneDb(real, g, core::ScopeColumnHz(c)));
        m::BandFit f;
        f.Start(diff, nullptr, now, m::ToneGains{}, r);
        while(!f.Step())
        {
        }
        const m::ToneBands b = f.Result();
        METRIC("band fit from MID at 100 Hz, target bands at 300 / 400 Hz: LOW %.0f, MID %.0f, HIGH %.0f Hz (gaps %.2f, "
               "%.2f octaves)",
               b.low_hz, b.mid_hz, b.high_hz, oct(b.mid_hz, b.low_hz), oct(b.high_hz, b.mid_hz));
        CHECK(m::BandFit::Spaced(b));
    }

    // random targets and starts, half of the starts too close together
    uint32_t seed = 12345u;
    auto     rnd  = [&](double lo, double hi) {
        seed = seed * 1664525u + 1013904223u;
        return lo * std::pow(hi / lo, double(seed >> 8) / double(1u << 24));
    };
    auto gain = [&] { return rnd(1.0, 13.0) - 7.0; };
    int  bad = 0, moved = 0, worst_steps = 0;
    double min_gap = 99.0;
    for(int k = 0; k < 60; ++k)
    {
        const m::ToneBands real{rnd(30, 300), rnd(100, 7900), 0.7, rnd(2000, 16000)};
        m::ToneBands       now{rnd(30, 300), rnd(100, 7900), 0.7, rnd(2000, 16000)};
        if(k % 2)
            now.mid_hz = now.low_hz * rnd(1.1, 2.0); // a start on top of LOW
        const m::ToneGains g{0.0, gain(), gain(), gain()};
        float diff[kCols];
        for(int c = 0; c < kCols; ++c)
            diff[c] = float(m::ToneDb(real, g, core::ScopeColumnHz(c)));
        m::BandFit f;
        f.Start(diff, nullptr, now, m::ToneGains{}, r);
        while(!f.Step())
        {
        }
        const m::ToneBands b = f.Result();
        const bool in_range = b.low_hz >= r.low_lo * 0.999 && b.low_hz <= r.low_hi * 1.001 && b.mid_hz >= r.mid_lo * 0.999
                              && b.mid_hz <= r.mid_hi * 1.001 && b.high_hz >= r.high_lo * 0.999
                              && b.high_hz <= r.high_hi * 1.001;
        bad += !(m::BandFit::Spaced(b) && in_range);
        moved += b.low_hz != now.low_hz || b.mid_hz != now.mid_hz || b.high_hz != now.high_hz;
        worst_steps = std::max(worst_steps, f.Steps());
        min_gap     = std::min(min_gap, std::min(oct(b.mid_hz, b.low_hz), oct(b.high_hz, b.mid_hz)));
    }
    METRIC("band fit, 60 random targets (half starting with MID on LOW): %d unspaced or out of range, closest gap %.2f "
           "octaves, %d moved, at most %d candidates",
           bad, min_gap, moved, worst_steps);
    CHECK(bad == 0 && min_gap >= 2.0 - 0.01);
}

namespace
{
// A programme's spectrum before the EQ: a downward slope with a low-mid bump (untilted dB).
float PreEq(double hz)
{
    return float(-30.0 - 4.0 * std::log2(hz / 1000.0) + 5.0 * std::exp(-std::pow(std::log2(hz / 250.0), 2.0)));
}
// A target that wants a dip in the mids and more top: its first fit cuts the mids, so its
// response is lower in 100 Hz-5 kHz than out of it.
core::Target DipTarget()
{
    core::Target t = FlatTarget(10.0f, 0.1f, 0, 0, 0);
    for(int c = 0; c < kCols; ++c)
    {
        const double hz = core::ScopeColumnHz(c);
        const double db = PreEq(hz) + 30.0 - 6.0 * std::exp(-std::pow(std::log2(hz / 1000.0), 2.0))
                          + (hz > 6000.0 ? 3.0 : 0.0);
        t.trace.shape[c] = int8_t(std::lround(2.0 * db));
    }
    return t;
}
} // namespace

TEST(match_repeated_match_holds_still)
{
    // MATCH again and again on a programme that doesn't change: each MATCH sets the gains to
    // the targets, the output then carries them. The targets must not move from the first
    // (the user, 2026-12-16: they compounded, a cut in the mids carried into the next fit as
    // a cut everywhere, until the gains reached their ends).
    const core::Target t = DipTarget();
    m::ToneBands       b;
    m::ToneGains       g, first;
    double             drift = 0.0;
    for(int k = 0; k < 6; ++k)
    {
        float live[kCols], diff[kCols];
        bool  valid[kCols];
        for(int c = 0; c < kCols; ++c)
            live[c] = PreEq(core::ScopeColumnHz(c)) + float(m::ToneDb(b, g, core::ScopeColumnHz(c)));
        CHECK(m::Rolling::ToneDiff(t, live, diff, valid));
        g = m::FitTone(diff, valid, b, g, 12.0);
        if(k == 0)
            first = g;
        drift = std::max({drift, std::fabs(g.tilt - first.tilt), std::fabs(g.low - first.low),
                          std::fabs(g.mid - first.mid), std::fabs(g.high - first.high)});
    }
    METRIC("match_repeat first tilt %+.2f low %+.2f mid %+.2f high %+.2f; after 6 MATCHes moved at most %.3f dB",
           first.tilt, first.low, first.mid, first.high, drift);
    CHECK(first.mid < -2.0);
    CHECK(drift < 0.1);
}

TEST(match_eq_average_follows_the_analyser)
{
    // The analyser's 8 s average (a one-pole on power, a frame every 2048 samples) of a
    // steady programme through an EQ that moves at 10 s; EqAverage updated every 250 ms.
    // 6 s after the move (when the targets come back) the average still holds half the old
    // EQ; corrected, it reads as the programme through the EQ as set now.
    m::ToneBands b;
    m::ToneGains g;
    m::EqAverage eq;
    double       p[kCols]; // settled on the programme through the flat EQ
    for(int c = 0; c < kCols; ++c)
        p[c] = std::pow(10.0, PreEq(core::ScopeColumnHz(c)) / 10.0);
    const double dt = 2048.0 / 48000.0, a = 1.0 - std::exp(-dt / 8.0);
    double       next_update = 0.0, worst_raw = 0.0, worst_fixed = 0.0;
    for(double t = 0.0; t < 16.0; t += dt)
    {
        if(t >= 10.0)
            g = m::ToneGains{0.0, -6.0, 4.0, 3.0};
        for(int c = 0; c < kCols; ++c)
        {
            const double hz = core::ScopeColumnHz(c);
            p[c] += (std::pow(10.0, (PreEq(hz) + m::ToneDb(b, g, hz)) / 10.0) - p[c]) * a;
        }
        while(next_update <= t)
        {
            eq.Update(b, g, 0.25f, m::Rolling::kSeconds);
            next_update += 0.25;
        }
    }
    float avg[kCols], fixed[kCols];
    for(int c = 0; c < kCols; ++c)
        avg[c] = float(10.0 * std::log10(p[c]));
    eq.Correct(avg, b, g, fixed);
    for(int c = 0; c < kCols; ++c)
    {
        const double hz = core::ScopeColumnHz(c), want = PreEq(hz) + m::ToneDb(b, g, hz);
        worst_raw   = std::max(worst_raw, std::fabs(double(avg[c]) - want));
        worst_fixed = std::max(worst_fixed, std::fabs(double(fixed[c]) - want));
    }
    METRIC("match_eq_average 6 s after a move: the average off by up to %.2f dB, corrected %.3f dB", worst_raw,
           worst_fixed);
    CHECK(worst_raw > 2.0);
    CHECK(worst_fixed < 0.1);
}
