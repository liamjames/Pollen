// Saturator and the 4x oversampler.
#include <algorithm>
#include "dsp/master/saturator.h"
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen::dsp;
using measure::Db;

namespace
{
const char* kTypeName[kNumSatTypes] = {"TAPE", "TRANSFORMER", "TUBE"};

template <typename F>
void Run(Saturator& s, std::vector<float>& l, std::vector<float>& r, F on_block)
{
    for(size_t i = 0, b = 0; i < l.size(); i += 48, ++b)
    {
        on_block(b);
        s.Process(&l[i], &r[i], int(std::min<size_t>(48, l.size() - i)));
    }
}
void Run(Saturator& s, std::vector<float>& l, std::vector<float>& r)
{
    Run(s, l, r, [](size_t) {});
}

Saturator Make(SatType t, float drive_db, float mix = 1.0f)
{
    Saturator s;
    s.Init();
    SaturatorSettings st;
    st.type     = t;
    st.drive_db = drive_db;
    st.mix      = mix;
    s.Set(st);
    s.Snap();
    return s;
}

// Harmonic k of a tone at hz, relative to the fundamental, in dB (mono, left channel).
struct Harmonics
{
    double h[8] = {};
};
Harmonics Measure(SatType t, float drive_db, double hz, double amp)
{
    Saturator s = Make(t, drive_db);
    const int n = 48000 + 32768;
    auto      l = measure::Sine(hz, amp, n), r = l;
    Run(s, l, r);
    const auto m  = measure::Spectrum(l, 48000, 32768);
    const auto f1 = measure::ToneAmp(m, hz, 32768);
    Harmonics  out;
    for(int k = 1; k < 8; ++k)
        out.h[k] = Db(measure::ToneAmp(m, hz * k, 32768) / f1);
    return out;
}
} // namespace

TEST(oversampler_is_flat_and_whole_sample_latency)
{
    // KALI SMASH's 4x pair: up then down is a linear-phase low-pass delayed by exactly
    // kLatency samples.
    Oversampler4x os;
    const int     n = 4800;
    auto          x = run::Impulse(n), y = std::vector<float>(n), xr = std::vector<float>(n, 0.0f), yr = y;
    for(int i = 0; i < n; i += 48)
    {
        float up[2][4 * 48];
        os.Up(&x[i], &xr[i], up[0], up[1], 48);
        os.Down(up[0], up[1], &y[i], &yr[i], 48);
    }
    int pk = 0;
    for(int i = 0; i < n; ++i)
        if(std::fabs(y[i]) > std::fabs(y[pk]))
            pk = i;
    // symmetry about the peak = linear phase
    double asym = 0;
    for(int k = 1; k <= pk; ++k)
        asym = std::max(asym, std::fabs(double(y[pk + k]) - y[pk - k]));
    double ripple = 0;
    for(double f : measure::LogFreqs(20, 20000, 200))
    {
        const double mag = std::abs(measure::DftAt(y, f));
        ripple           = std::max(ripple, std::fabs(Db(mag)));
    }
    METRIC("oversampler up+down: delay %d samples (kLatency %d), symmetric to %.1e, 20 Hz-20 kHz within %.4f dB", pk,
           Oversampler4x::kLatency, asym, ripple);
    CHECK(pk == Oversampler4x::kLatency);
    CHECK(asym < 1e-6);
    CHECK(ripple < 0.01);
}

TEST(saturator_mix_zero_nulls)
{
    // ROADMAP M2: MIX nulls at 0%, with every type at full drive.
    double worst = 0;
    for(int t = 0; t < kNumSatTypes; ++t)
    {
        Saturator  s = Make(SatType(t), 24.0f, 0.0f);
        auto       l = measure::Sine(220, 0.9, 9600), r = measure::Sine(330, 0.9, 9600);
        const auto il = l, ir = r;
        Run(s, l, r);
        for(size_t i = Saturator::Latency(); i < l.size(); ++i)
            worst = std::max({worst, std::fabs(double(l[i]) - il[i - Saturator::Latency()]),
                              std::fabs(double(r[i]) - ir[i - Saturator::Latency()])});
    }
    METRIC("MIX 0%%, full drive, every type: largest difference from the input delayed %d samples = %g",
           Saturator::Latency(), worst);
    CHECK(worst == 0.0);
}

TEST(saturator_aliasing_15k_full_drive)
{
    // ROADMAP M2: aliasing of a 15 kHz sine at full drive below -60 dB. Everything in
    // 20 Hz-20 kHz other than the tone itself is an alias (its harmonics are all above
    // 20 kHz), relative to the tone at the output.
    double worst = -1e9;
    for(int t = 0; t < kNumSatTypes; ++t)
        for(double amp : {1.0, 0.5})
        {
            Saturator s = Make(SatType(t), 24.0f);
            const int n = 24000 + 32768;
            auto      l = measure::Sine(15000, amp, n), r = l;
            Run(s, l, r);
            const auto   m     = measure::Spectrum(l, 24000, 32768);
            const double tone  = measure::ToneAmp(m, 15000, 32768);
            const double alias = Db(measure::MaxBetween(m, 20, 20000, {15000}, 32768) / tone);
            const double a3k   = Db(measure::ToneAmp(m, 3000, 32768) / tone);
            worst              = std::max(worst, alias);
            CHECK_MSG(alias < -60.0, "%s at %.0f dBFS: alias %.1f dB", kTypeName[t], Db(amp), alias);
            METRIC("  %-11s 15 kHz at %3.0f dBFS, drive 24 dB: worst alias %.1f dB (the 13th harmonic's at 3 kHz: %.1f dB)",
                   kTypeName[t], Db(amp), alias, a3k);
        }
    METRIC("aliasing of a 15 kHz sine at drive 24 dB: worst %.1f dB (target < -60)", worst);
    // The knob's extreme end, 48 dB: measured, no target (a square wave's harmonics)
    for(int t = 0; t < kNumSatTypes; ++t)
        for(double amp : {1.0, 0.1})
        {
            Saturator s = Make(SatType(t), 48.0f);
            const int n = 24000 + 32768;
            auto      l = measure::Sine(15000, amp, n), r = l;
            Run(s, l, r);
            const auto   m     = measure::Spectrum(l, 24000, 32768);
            const double tone  = measure::ToneAmp(m, 15000, 32768);
            const double alias = Db(measure::MaxBetween(m, 20, 20000, {15000}, 32768) / tone);
            METRIC("  %-11s 15 kHz at %3.0f dBFS, drive 48 dB: worst alias %.1f dB", kTypeName[t], Db(amp), alias);
        }
}

TEST(saturator_harmonic_signatures)
{
    // ROADMAP M2: each type's harmonic signature.
    // TAPE: odd harmonics (symmetric curve).
    const auto tape = Measure(SatType::kTape, 12.0f, 1000, 0.5);
    METRIC("TAPE 1 kHz, -6 dBFS, drive 12 dB: H2 %.1f, H3 %.1f, H5 %.1f dB", tape.h[2], tape.h[3], tape.h[5]);
    CHECK(tape.h[3] > -50.0 && tape.h[2] < tape.h[3] - 40.0);
    // TRANSFORMER: even harmonics, and more distortion low down than high up.
    const auto xf_lo = Measure(SatType::kTransformer, 12.0f, 50, 0.5);
    const auto xf_hi = Measure(SatType::kTransformer, 12.0f, 1000, 0.5);
    METRIC("TRANSFORMER -6 dBFS, drive 12 dB: 50 Hz H2 %.1f H3 %.1f dB; 1 kHz H2 %.1f H3 %.1f dB", xf_lo.h[2], xf_lo.h[3],
           xf_hi.h[2], xf_hi.h[3]);
    CHECK(xf_lo.h[2] > -40.0);
    CHECK(xf_lo.h[2] > xf_hi.h[2] + 10.0);
    // TUBE: second harmonic leads, and grows faster than a fixed curve would as the
    // programme gets louder (a fixed bias gives +20 dB of relative H2 per 20 dB of level).
    const auto tube_loud  = Measure(SatType::kTube, 12.0f, 1000, 0.5);
    const auto tube_quiet = Measure(SatType::kTube, 12.0f, 1000, 0.05);
    METRIC("TUBE 1 kHz, drive 12 dB: at -6 dBFS H2 %.1f H3 %.1f dB; at -26 dBFS H2 %.1f H3 %.1f dB (H2 rises %.1f dB for "
           "20 dB of level)",
           tube_loud.h[2], tube_loud.h[3], tube_quiet.h[2], tube_quiet.h[3], tube_loud.h[2] - tube_quiet.h[2]);
    CHECK(tube_loud.h[2] > tube_loud.h[3] && tube_quiet.h[2] > tube_quiet.h[3]);

    // The bias follows the programme: the same quiet tone carries more second harmonic
    // just after a loud passage (bias still raised) than 2 s later (bias back at rest).
    Saturator s = Make(SatType::kTube, 12.0f);
    const int n = 48000 + 3 * 48000;
    auto      l = measure::Sine(1000, 0.05, n);
    for(int i = 0; i < 48000; ++i)
        l[i] *= 10.0f; // 1 s at -6 dBFS, then -26 dBFS
    auto r = l;
    Run(s, l, r);
    auto h2 = [&](size_t from) {
        const auto m = measure::Spectrum(l, from, 4096);
        return Db(measure::ToneAmp(m, 2000, 4096) / measure::ToneAmp(m, 1000, 4096));
    };
    const double early = h2(48000 + 480), late = h2(size_t(n) - 4096);
    METRIC("TUBE -26 dBFS tone: H2 %.1f dB in the 85 ms after 1 s at -6 dBFS, %.1f dB 2 s later", early, late);
    CHECK(early > late + 3.0);
}

TEST(saturator_small_signals_pass_flat)
{
    // At -40 dBFS every type is (nearly) linear: the wet response is flat apart from
    // TAPE's head bump, and the wet path's delay matches the dry one.
    for(int t = 0; t < kNumSatTypes; ++t)
    {
        Saturator s = Make(SatType(t), 24.0f);
        auto      l = run::Impulse(96000), r = std::vector<float>(96000, 0.0f);
        for(auto& v : l)
            v *= 0.01f;
        Run(s, l, r);
        for(auto& v : l)
            v *= 100.0f;
        int pk = 0;
        for(int i = 0; i < 400; ++i)
            if(std::fabs(l[i]) > std::fabs(l[pk]))
                pk = i;
        double worst = 0, at = 0;
        for(double f : measure::LogFreqs(20, 20000, 120))
        {
            // phase-free magnitude; the head bump's target from the same design as the code
            double target = 0;
            if(t == int(SatType::kTape))
                target = Db(std::abs(eq::analog::Peak(HzToW(float(f), 48000.0f), HzToW(sat::kBumpHz, 48000.0f), double(sat::kBumpDb), double(sat::kBumpQ))));
            const double e = Db(std::abs(measure::DftAt(l, f))) - target;
            if(std::fabs(e) > std::fabs(worst))
            {
                worst = e;
                at    = f;
            }
        }
        METRIC("  %-11s at -40 dBFS: impulse peak at sample %d, response within %+.3f dB of flat%s (worst at %.0f Hz)",
               kTypeName[t], pk, worst, t == 0 ? " + head bump" : "", at);
        CHECK(pk == Saturator::Latency());
        CHECK(std::fabs(worst) < 0.25);
    }
}

TEST(saturator_moves_are_click_free)
{
    // 120 Hz at -14 dBFS, jumps of every setting, checked above 6 kHz. Each move is
    // compared with the steady residual of its two end settings (the curves' own
    // harmonics), and must add nothing above both.
    struct Move
    {
        const char*       name;
        SaturatorSettings a, b;
    };
    auto mk = [](const char* name, SatType ta, float da, float ma, float oa, SatType tb, float db, float mb, float ob) {
        Move m{name, {}, {}};
        m.a = {ta, da, ma, oa};
        m.b = {tb, db, mb, ob};
        return m;
    };
    const SatType T = SatType::kTape, X = SatType::kTransformer, U = SatType::kTube;
    const Move    moves[] = {
        mk("drive 0 -> 24 dB", T, 0, 1, 0, T, 24, 1, 0),        mk("drive 24 -> 0 dB", U, 24, 1, 0, U, 0, 1, 0),
        mk("drive 24 -> 48 dB", X, 24, 1, 0, X, 48, 1, 0),      mk("drive 48 -> 0 dB", T, 48, 1, 0, T, 0, 1, 0),
        mk("mix 0 -> 100%", X, 18, 0, 0, X, 18, 1, 0),          mk("mix 100 -> 0%", T, 18, 1, 0, T, 18, 0, 0),
        mk("output 0 -> +12 dB", T, 12, 1, 0, T, 12, 1, 12),    mk("TAPE -> TRANSFORMER", T, 18, 1, 0, X, 18, 1, 0),
        mk("TRANSFORMER -> TUBE", X, 18, 1, 0, U, 18, 1, 0),    mk("TUBE -> TAPE", U, 18, 1, 0, T, 18, 1, 0),
    };
    auto residual = [](const SaturatorSettings& a, const SaturatorSettings* b) {
        Saturator s;
        s.Init();
        s.Set(a);
        s.Snap();
        auto l = run::SoftTone(120, 0.2, 96000), r = l;
        Run(s, l, r, [&](size_t blk) {
            if(b && blk == 1000)
                s.Set(*b);
        });
        return Db(measure::Peak(run::ClickResidual(l), 24000) / 0.2);
    };
    double worst = -1e9;
    for(const auto& m : moves)
    {
        const double steady = std::max(residual(m.a, nullptr), residual(m.b, nullptr));
        const double moved  = residual(m.a, &m.b);
        const double added  = moved - steady;
        worst               = std::max(worst, std::max(moved, -80.0) - std::max(steady, -80.0));
        METRIC("  %-20s residual above 6 kHz %.1f dB (steady at either end %.1f dB)", m.name, moved, steady);
        CHECK_MSG(moved <= std::max(steady + 1.0, -80.0), "%s: %.1f dB (steady %.1f, added %.1f)", m.name, moved, steady,
                  added);
    }
    METRIC("saturator setting moves: worst rise over max(steady, -80 dB) = %.1f dB", worst);
}

TEST(saturator_past_24_db_is_gain_into_a_ceiling)
{
    // The knob's extreme half (24..48 dB): quiet material gains what DRIVE adds past
    // 24 dB, and the output stays bounded however hard it is driven: TAPE and TUBE near
    // K / g24 (-12 dBFS), TRANSFORMER higher at low frequencies (its high branch is
    // driven 12 dB softer, so it keeps 12 dB more headroom). The limiter follows.
    const double ceiling = 4.0; // dBFS, any type
    double       worst_gain = 0, worst_peak = -1e9;
    for(int t = 0; t < kNumSatTypes; ++t)
    {
        for(float d : {24.0f, 30.0f, 36.0f, 42.0f, 48.0f})
        {
            Saturator s = Make(SatType(t), d);
            const int n = 48000 + 16384;
            auto      l = measure::Sine(1000, 0.001, n), r = l;
            Run(s, l, r);
            const auto   m    = measure::Spectrum(l, 48000, 16384);
            const double gain = Db(measure::ToneAmp(m, 1000, 16384) / 0.001);
            const double e    = gain - (d - sat::kLevelledDb);
            worst_gain        = std::max(worst_gain, std::fabs(e));
            CHECK_MSG(std::fabs(e) < 0.5, "%s drive %.0f: -60 dBFS gains %.2f dB", kTypeName[t], double(d), gain);
        }
        for(double amp : {0.01, 0.1, 1.0})
        {
            Saturator s = Make(SatType(t), 48.0f);
            const int n = 48000;
            auto      l = measure::Sine(100, amp, n), r = l;
            Run(s, l, r);
            const double pk = Db(measure::Peak(l, 24000));
            worst_peak      = std::max(worst_peak, pk);
            METRIC("  %-11s drive 48 dB, 100 Hz at %3.0f dBFS: output peak %.1f dBFS", kTypeName[t], Db(amp), pk);
            CHECK_MSG(pk < ceiling, "%s: peak %.1f dBFS", kTypeName[t], pk);
        }
    }
    METRIC("drive past 24 dB: small-signal gain within %.2f dB of DRIVE - 24; output peak at most %+.1f dBFS (bound %+.0f)",
           worst_gain, worst_peak, ceiling);
}

TEST(saturator_static_curve_is_what_the_panel_should_draw)
{
    // Small signals at unity up to 24 dB, a ceiling of K / g24 past it; TAPE odd, the others
    // asymmetric.
    for(int t = 0; t < kNumSatTypes; ++t)
        for(float db : {0.0f, 12.0f, 24.0f})
        {
            const float slope = sat::StaticCurve(SatType(t), 1e-4f, db) / 1e-4f;
            CHECK(std::fabs(slope - 1.0f) < 1e-3f);
        }
    const float odd  = sat::StaticCurve(SatType::kTape, 0.8f, 12.0f) + sat::StaticCurve(SatType::kTape, -0.8f, 12.0f);
    const float even = sat::StaticCurve(SatType::kTransformer, 0.8f, 12.0f)
                       + sat::StaticCurve(SatType::kTransformer, -0.8f, 12.0f);
    CHECK(std::fabs(odd) < 1e-6f && std::fabs(even) > 0.05f);

    // Never past the ceiling K / g (K / g24 beyond 24 dB)
    for(int t = 0; t < kNumSatTypes; ++t)
        for(float db : {0.0f, 12.0f, 24.0f, 48.0f})
            for(float x : {-1.0f, -0.5f, 0.5f, 1.0f})
            {
                const float lv = DbToGain(std::min(db, 24.0f));
                CHECK(std::fabs(sat::StaticCurve(SatType(t), x, db)) <= sat::kHeadroom / lv * 1.5f);
            }

    // Against the running saturator: TAPE, a 25 Hz sine at gentle drive, where the filters
    // after the curve (head bump +2 dB at 70 Hz) barely shape the peaks. At heavy drive
    // they lift the square-ish wave's harmonics, so the running peaks exceed the curve's
    // (by up to 1.6 dB at 24 dB): the panel shows the curve itself.
    double worst = 0.0;
    for(float db : {0.0f, 6.0f, 12.0f})
        for(double amp : {0.25, 0.5})
        {
            Saturator s = Make(SatType::kTape, db);
            auto      l = measure::Sine(25.0, amp, 48000), r = l;
            Run(s, l, r);
            float hi = 0.0f, lo = 0.0f;
            for(size_t i = 24000; i < l.size(); ++i)
            {
                hi = std::max(hi, l[i]);
                lo = std::min(lo, l[i]);
            }
            const float a = static_cast<float>(amp);
            worst = std::max(worst, std::fabs(Db(hi / sat::StaticCurve(SatType::kTape, a, db))));
            worst = std::max(worst, std::fabs(Db(lo / sat::StaticCurve(SatType::kTape, -a, db))));
        }
    METRIC("SAT panel: TAPE's static curve vs the running saturator at 25 Hz (0-12 dB, 0.25-0.5 peak): worst %.2f dB", worst);
    CHECK(worst < 0.5);
}
