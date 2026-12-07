// EQ: designs against the analog targets, the processed response against the
// design, identity at 0 dB, and click-free parameter moves.
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen::dsp;
using measure::Db;

namespace
{
const std::vector<double> kFreqs = measure::LogFreqs(20, 20000, 240);

double       W(double hz) { return 2 * kPiD * hz / 48000; }
const double kWm = W(eq::kMatchHz);

// Worst |digital - analog| in dB over 20 Hz-20 kHz, ignoring points where the
// target is below floor_db (deep in a high-pass stopband).
template <typename D, typename A>
double WorstError(D digital, A analog, double floor_db = -40)
{
    double worst = 0;
    for(double f : kFreqs)
    {
        const double ref = Db(analog(f));
        if(ref > floor_db)
            worst = std::fmax(worst, std::fabs(Db(digital(f)) - ref));
    }
    return worst;
}
} // namespace

TEST(eq_designs_are_identity_at_0db)
{
    double worst = 0;
    for(double f0 : {100.0, 1000.0, 8000.0})
        for(double q : {0.3, 1.0, 4.0})
        {
            const BiquadDesign d = eq::MatchedPeak(W(f0), 0.0, q, kWm);
            for(double f : kFreqs)
                worst = std::fmax(worst, std::fabs(Db(d.Response(W(f)))));
        }
    for(double fc : {30.0, 300.0, 2000.0, 16000.0})
        for(const BiquadDesign& d : {eq::LowShelf(W(fc), 0.0, kWm), eq::HighShelf(W(fc), 0.0, kWm), eq::Tilt(W(fc), 0.0, kWm)})
            for(double f : kFreqs)
                worst = std::fmax(worst, std::fabs(Db(d.Response(W(f)))));
    METRIC("worst deviation from flat at 0 dB = %.2e dB", worst);
    CHECK(worst < 1e-9);
}

TEST(eq_bell_matches_analog_to_20k)
{
    double worst = 0, wf = 0, wg = 0, wq = 0;
    // 25 centres x 25 gains x 13 Qs across the whole range.
    for(double f0 : measure::LogFreqs(100, 8000, 25))
        for(int gi = -12; gi <= 12; ++gi)
            for(double q : measure::LogFreqs(0.3, 4.0, 13))
            {
                const double g = gi;
                const BiquadDesign d = eq::MatchedPeak(W(f0), g, q, kWm);
                const double       e = WorstError([&](double f) { return d.Response(W(f)); },
                                            [&](double f) { return eq::analog::Peak(f, f0, g, q); });
                if(e > worst)
                    worst = e, wf = f0, wg = g, wq = q;
            }
    METRIC("worst bell error, 8125 designs = %.3f dB (at %.0f Hz, %+g dB, Q %.2f)", worst, wf, wg, wq);
    CHECK(worst < 0.5);
}

TEST(eq_shelves_and_tilt_match_analog_to_20k)
{
    double worst_low = 0, worst_high = 0, worst_tilt = 0, wh_f = 0, wh_g = 0;
    for(int gi = -24; gi <= 24; ++gi)
    {
        const double g = gi * 0.5;
        for(double fc : measure::LogFreqs(30, 300, 9))
        {
            const BiquadDesign d = eq::LowShelf(W(fc), g, kWm);
            worst_low = std::fmax(worst_low, WorstError([&](double f) { return d.Response(W(f)); },
                                                        [&](double f) { return eq::analog::LowShelf(f, fc, g); }));
        }
        for(double fc : measure::LogFreqs(2000, 16000, 13))
        {
            const BiquadDesign d = eq::HighShelf(W(fc), g, kWm);
            const double       e = WorstError([&](double f) { return d.Response(W(f)); },
                                        [&](double f) { return eq::analog::HighShelf(f, fc, g); });
            if(e > worst_high)
                worst_high = e, wh_f = fc, wh_g = g;
        }
    }
    for(double t : {-12.0, -9.0, -6.0, -4.5, -3.0, -1.5, -0.5, 0.5, 1.5, 3.0, 4.5, 6.0, 9.0, 12.0})
    {
        const BiquadDesign d = eq::Tilt(W(eq::kTiltPivotHz), t, kWm);
        worst_tilt = std::fmax(worst_tilt, WorstError([&](double f) { return d.Response(W(f)); },
                                                      [&](double f) { return eq::analog::Tilt(f, eq::kTiltPivotHz, t); }));
    }
    METRIC("worst low shelf error = %.3f dB", worst_low);
    METRIC("worst high shelf error = %.3f dB (at %.0f Hz, %+g dB)", worst_high, wh_f, wh_g);
    METRIC("worst tilt error = %.3f dB", worst_tilt);
    CHECK(worst_low < 0.5);
    CHECK(worst_high < 0.5);
    CHECK(worst_tilt < 0.5);
}

TEST(eq_hpf_matches_butterworth_and_off_is_flat)
{
    double worst = 0;
    for(bool s24 : {false, true})
        for(float fc : {20.0f, 40.0f, 80.0f, 150.0f})
        {
            Eq eq;
            eq.Init();
            EqSettings s;
            s.hpf_on   = true;
            s.hpf_hz   = fc;
            s.hpf_24db = s24;
            eq.SetTarget(s);
            eq.Snap();
            worst = std::fmax(worst, WorstError([&](double f) { return eq.Response(float(f)); },
                                                [&](double f) { return eq::analog::Hpf(f, fc, s24); }));
        }
    METRIC("worst HPF error vs analog Butterworth (12 and 24 dB) = %.3f dB", worst);
    CHECK(worst < 0.5);

    for(bool s24 : {false, true})
    {
        Eq eq;
        eq.Init();
        EqSettings s;
        s.hpf_24db = s24;
        eq.SetTarget(s);
        eq.Snap();
        double off = 0;
        for(double f : kFreqs)
            off = std::fmax(off, std::fabs(Db(eq.Response(float(f)))));
        METRIC("HPF off (%s): worst deviation from flat, 20 Hz-20 kHz = %.4f dB", s24 ? "24 dB" : "12 dB", off);
        CHECK(off < 0.05);
    }
}

TEST(eq_processed_response_matches_design_and_analog)
{
    // Every section in use at once, run through Process(): the measured response
    // against the current coefficients, and against the product of analog targets.
    EqSettings s;
    s.hpf_on   = true;
    s.hpf_hz   = 35;
    s.hpf_24db = true;
    s.low_db   = 4;
    s.low_hz   = 90;
    s.bell_db  = -5;
    s.bell_hz  = 2500;
    s.bell_q   = 1.4f;
    s.high_db  = 6;
    s.high_hz  = 10000;
    s.tilt_db  = -2;
    Eq eq;
    eq.Init();
    eq.SetTarget(s);
    eq.Snap();
    std::vector<float> h = run::Impulse(1 << 16);
    run::Eq(eq, h);

    double vs_design = 0, vs_analog = 0;
    for(double f : kFreqs)
    {
        const double measured = Db(measure::DftAt(h, f));
        const auto   target   = eq::analog::Hpf(f, 35, true) * eq::analog::LowShelf(f, 90, 4)
                            * eq::analog::Peak(f, 2500, -5, 1.4) * eq::analog::HighShelf(f, 10000, 6)
                            * eq::analog::Tilt(f, eq::kTiltPivotHz, -2);
        if(Db(target) > -40)
        {
            vs_design = std::fmax(vs_design, std::fabs(measured - Db(eq.Response(float(f)))));
            vs_analog = std::fmax(vs_analog, std::fabs(measured - Db(target)));
        }
    }
    METRIC("all sections: processed vs design = %.4f dB, processed vs analog = %.3f dB", vs_design, vs_analog);
    CHECK(vs_design < 0.01);
    CHECK(vs_analog < 0.5);
}

namespace
{
// Peak click residual (dB re tone amplitude) after 50 ms, with `change` applied at 200 ms.
template <typename Change>
double ClickDb(double tone_hz, const EqSettings& start, Change change, bool snap = false)
{
    Eq eq;
    eq.Init();
    eq.SetTarget(start);
    eq.Snap();
    std::vector<float> x = run::SoftTone(tone_hz, 0.5, 48000);
    run::Eq(eq, x, [&](int block) {
        if(block == 200)
        {
            EqSettings s = start;
            change(s);
            eq.SetTarget(s);
            if(snap)
                eq.Snap();
        }
    });
    return Db(measure::Peak(run::ClickResidual(x), 2400) / 0.5);
}
} // namespace

TEST(eq_parameter_moves_are_click_free)
{
    struct Move
    {
        const char* name;
        double      tone;
        EqSettings  start;
        void (*change)(EqSettings&);
    };
    EqSettings bell;
    bell.bell_hz = 300;
    bell.bell_q  = 1;
    EqSettings bell_up = bell;
    bell_up.bell_db    = 12;
    EqSettings hpf;
    hpf.hpf_on = true;
    hpf.hpf_hz = 20;
    const Move moves[] = {
        {"bell gain -12 -> +12 dB at the tone", 300, [] { EqSettings s; s.bell_hz = 300; s.bell_q = 1; s.bell_db = -12; return s; }(),
         [](EqSettings& s) { s.bell_db = 12; }},
        {"bell 100 Hz -> 8 kHz, +12 dB Q 4, across the tone", 300, [] { EqSettings s; s.bell_hz = 100; s.bell_q = 4; s.bell_db = 12; return s; }(),
         [](EqSettings& s) { s.bell_hz = 8000; }},
        {"bell Q 0.3 -> 4 at +12 dB", 300, bell_up, [](EqSettings& s) { s.bell_q = 4; }},
        {"low shelf -12 -> +12 dB", 150, [] { EqSettings s; s.low_db = -12; s.low_hz = 150; return s; }(),
         [](EqSettings& s) { s.low_db = 12; }},
        {"high shelf 2 -> 16 kHz at +12 dB", 300, [] { EqSettings s; s.high_db = 12; s.high_hz = 2000; return s; }(),
         [](EqSettings& s) { s.high_hz = 16000; }},
        {"tilt -12 -> +12 dB", 300, [] { EqSettings s; s.tilt_db = -12; return s; }(), [](EqSettings& s) { s.tilt_db = 12; }},
        {"HPF off -> on at 150 Hz", 100, EqSettings{}, [](EqSettings& s) { s.hpf_on = true; s.hpf_hz = 150; }},
        {"HPF 12 -> 24 dB at 150 Hz", 100, [] { EqSettings s; s.hpf_on = true; s.hpf_hz = 150; return s; }(),
         [](EqSettings& s) { s.hpf_24db = true; }},
        {"HPF 20 -> 150 Hz, 24 dB", 100, [] { EqSettings s; s.hpf_on = true; s.hpf_hz = 20; s.hpf_24db = true; return s; }(),
         [](EqSettings& s) { s.hpf_hz = 150; }},
    };
    double worst = -300;
    for(const Move& m : moves)
    {
        const double base   = ClickDb(m.tone, m.start, [](EqSettings&) {});
        const double moved  = ClickDb(m.tone, m.start, m.change);
        const double jumped = ClickDb(m.tone, m.start, m.change, true);
        METRIC("%-48s residual %6.1f dB (still %6.1f, unsmoothed jump %6.1f)", m.name, moved, base, jumped);
        worst = std::fmax(worst, moved);
        CHECK_MSG(moved < -80.0, "%s: click residual %.1f dB", m.name, moved);
    }
    METRIC("worst click residual = %.1f dB re tone", worst);
}

TEST(eq_unsmoothed_jump_is_detected)
{
    // The detector itself: an instant gain jump must register well above the threshold.
    EqSettings s;
    s.bell_hz = 300;
    s.bell_db = -12;
    const double jumped = ClickDb(300, s, [](EqSettings& t) { t.bell_db = 12; }, true);
    METRIC("instant bell jump -12 -> +12 dB: residual %.1f dB", jumped);
    CHECK(jumped > -70.0); // well above the -80 dB pass threshold
}

TEST(eq_settles_and_stops_redesigning)
{
    Eq eq;
    eq.Init();
    EqSettings s;
    s.bell_db = 6;
    eq.SetTarget(s);
    std::vector<float> x(48000, 0.0f);
    run::Eq(eq, x); // 1 s, 50 time constants
    const Svf2Coefs before = eq.BellCoefs();
    run::Eq(eq, x);
    const Svf2Coefs after = eq.BellCoefs();
    CHECK(before.g == after.g && before.k == after.k && before.m1 == after.m1 && before.m2 == after.m2);
    Eq snapped;
    snapped.Init();
    snapped.SetTarget(s);
    snapped.Snap();
    CHECK(snapped.BellCoefs().m1 == after.m1 && snapped.BellCoefs().g == after.g);
}
