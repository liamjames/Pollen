// FET and OPTO compressor characters, and switching characters in the 3-band wrapper.
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen::dsp;
using measure::Db;

namespace
{
constexpr double kFs = 48000.0;

template <class C>
float Hold(C& c, float level_db, int n, std::vector<float>* trace = nullptr)
{
    std::vector<float> lv(n, level_db), gr(n);
    c.Process(lv.data(), gr.data(), n);
    if(trace)
        trace->insert(trace->end(), gr.begin(), gr.end());
    return gr.back();
}

// Seconds from the trace's start until it first crosses `target` (linear interpolation).
double TimeTo(const std::vector<float>& gr, double target)
{
    const bool falling = gr.front() > target;
    for(size_t i = 1; i < gr.size(); ++i)
        if((falling && gr[i] <= target) || (!falling && gr[i] >= target))
        {
            const double f = (target - gr[i - 1]) / (double(gr[i]) - gr[i - 1]);
            return (double(i - 1) + f) / kFs;
        }
    return -1;
}

// 63.2% time constant of a trace that starts at `from` and heads to `to`.
double Tau(const std::vector<float>& gr, double from, double to)
{
    std::vector<float> t(1, float(from));
    t.insert(t.end(), gr.begin(), gr.end());
    return TimeTo(t, from + (to - from) * (1.0 - std::exp(-1.0)));
}

CompSettings Comp(float threshold, float ratio, float knee, float attack, float release)
{
    CompSettings s;
    s.threshold_db = threshold;
    s.ratio        = ratio;
    s.knee_db      = knee;
    s.attack_ms    = attack;
    s.release_ms   = release;
    return s;
}

// THD (harmonics 2-10 over the fundamental) of a 500 Hz sine at -6 dBFS through the
// 3-band compressor, every band the same; 60 Hz / 10 kHz splits keep it in the mid band.
double MultibandThd(CompCharacter ch, float threshold, float release, double* gr = nullptr, double hz = 500)
{
    Multiband mb;
    mb.Init();
    MultibandSettings s;
    s.xover_lo_hz = 60;
    s.xover_hi_hz = 10000;
    for(auto& b : s.band)
    {
        b.comp      = Comp(threshold, 4, 0, 0.5f, release);
        b.character = ch;
    }
    mb.SetTarget(s);
    mb.Snap();
    std::vector<float> l = measure::Sine(hz, 0.5, 48000 + 32768), r = l;
    run::Multiband(mb, l, r);
    const auto   m = measure::Spectrum(l, 48000, 32768);
    const double f = measure::ToneAmp(m, hz, 32768);
    double       h = 0;
    for(int k = 2; k <= 10; ++k)
        h += std::pow(measure::ToneAmp(m, hz * k, 32768), 2);
    if(gr)
        *gr = -6.02 - Db(f);
    return Db(std::sqrt(h) / f);
}
} // namespace

// ---------------------------------------------------------------- FET

TEST(comp_fet_static_curve_matches_spec)
{
    double worst = 0;
    int    cases = 0;
    for(float t : {-40.0f, -20.0f, -6.0f})
        for(float ratio : {1.5f, 4.0f, 10.0f, 50.0f})
            for(float knee : {0.0f, 6.0f, 12.0f})
            {
                CompFet c;
                c.Init();
                c.Set(Comp(t, ratio, knee, 1, 10));
                c.SnapParams();
                for(float level = -60.0f; level <= 6.0f; level += 0.5f)
                {
                    const double got = Hold(c, level, 4800);
                    worst = std::fmax(worst, std::fabs(got - comp::StaticGr(level, t, ratio, knee)));
                    ++cases;
                }
            }
    METRIC("FET static curve: worst |gr - spec| = %.4f dB over %d points (36 settings)", worst, cases);
    CHECK(worst < 0.5);
}

TEST(comp_fet_attack_and_release_time_constants)
{
    // Attack: a step from rest to 20 dB of reduction. Release: after a 10 ms burst at
    // 12 dB, short enough to leave the programme-dependent stretch below 1%.
    double worst = 0;
    for(float attack : {0.1f, 0.5f, 2.0f, 10.0f, 50.0f, 100.0f})
    {
        CompFet c;
        c.Init();
        c.Set(Comp(-30, 50, 0, attack, 100));
        c.SnapParams();
        std::vector<float> tr;
        Hold(c, -30.0f + 20.0f / (1.0f - 1.0f / 50.0f), int(kFs), &tr);
        const double err = Tau(tr, 0, 20) * 1000.0 / attack - 1.0;
        worst            = std::fmax(worst, std::fabs(err));
        METRIC("FET attack %6.1f ms: measured %+.2f%%", attack, 100 * err);
    }
    for(float release : {20.0f, 150.0f, 1000.0f, 3000.0f})
    {
        CompFet c;
        c.Init();
        c.Set(Comp(-30, 50, 0, 0.1f, release));
        c.SnapParams();
        const float g0 = Hold(c, -30.0f + 12.0f / (1.0f - 1.0f / 50.0f), 480);
        std::vector<float> tr;
        Hold(c, -100.0f, int(kFs * release / 100.0f), &tr);
        const double err = Tau(tr, g0, 0) * 1000.0 / release - 1.0;
        worst            = std::fmax(worst, std::fabs(err));
        METRIC("FET release %6.0f ms after a 10 ms burst: measured %+.2f%%", release, 100 * err);
    }
    METRIC("FET worst time-constant error = %.2f%%", 100 * worst);
    CHECK(worst < 0.10);
}

TEST(comp_fet_release_depends_on_programme)
{
    // The same 12 dB of reduction, held for a peak's worth or for a long passage.
    double tau[4];
    const double held_ms[4] = {10, 300, 1000, 4000};
    for(int k = 0; k < 4; ++k)
    {
        CompFet c;
        c.Init();
        c.Set(Comp(-30, 50, 0, 0.1f, 150));
        c.SnapParams();
        const float g0 = Hold(c, -30.0f + 12.0f / (1.0f - 1.0f / 50.0f), int(kFs * held_ms[k] / 1000.0));
        std::vector<float> tr;
        Hold(c, -100.0f, int(kFs * 3), &tr);
        tau[k] = Tau(tr, g0, 0) * 1000.0;
    }
    METRIC("FET release (set 150 ms) after 12 dB held 10 ms / 300 ms / 1 s / 4 s: %.0f / %.0f / %.0f / %.0f ms",
           tau[0], tau[1], tau[2], tau[3]);
    CHECK(tau[1] > tau[0] && tau[2] > tau[1] && tau[3] > tau[2]);
    CHECK(tau[3] > 2.0 * tau[0]);
}

TEST(comp_fet_distortion_rises_with_gain_reduction_and_fast_release)
{
    // 500 Hz at -6 dBFS, 4:1 hard knee, attack 0.5 ms: thresholds for about 0, 6, 12, 20 dB.
    const float thresholds[4] = {0, -14, -22, -32.7f};
    double      fet[4], vca[4], gr[4];
    for(int k = 0; k < 4; ++k)
    {
        fet[k] = MultibandThd(CompCharacter::kFet, thresholds[k], 150, &gr[k]);
        vca[k] = MultibandThd(CompCharacter::kVca, thresholds[k], 150);
        METRIC("release 150 ms, GR %5.1f dB: THD FET %6.1f dB, VCA %6.1f dB", gr[k], fet[k], vca[k]);
    }
    for(int k = 1; k < 4; ++k)
    {
        CHECK(fet[k] > fet[k - 1] + 1.0);
        CHECK(fet[k] > vca[k] + 3.0);
    }
    // Fast release: the detector's ripple, largest at low frequencies (100 Hz here).
    const double fast  = MultibandThd(CompCharacter::kFet, -22, 20, nullptr, 100);
    const double slow  = MultibandThd(CompCharacter::kFet, -22, 1000, nullptr, 100);
    const double vfast = MultibandThd(CompCharacter::kVca, -22, 20, nullptr, 100);
    const double vslow = MultibandThd(CompCharacter::kVca, -22, 1000, nullptr, 100);
    METRIC("100 Hz, threshold -22 dB: THD FET %.1f dB at release 20 ms, %.1f dB at 1 s (VCA %.1f / %.1f dB)", fast,
           slow, vfast, vslow);
    CHECK(fast > slow + 3.0);
}

// ---------------------------------------------------------------- OPTO

TEST(comp_opto_static_curve_matches_the_vca)
{
    // THRESHOLD, RATIO and KNEE mean the same on every character: the cell settles at
    // the VCA's static curve.
    double worst = 0;
    int    cases = 0;
    for(float t : {-40.0f, -20.0f, -6.0f})
        for(float ratio : {2.0f, 3.0f, 10.0f, 50.0f})
            for(float knee : {0.0f, 6.0f, 24.0f})
            {
                CompOpto c;
                c.Init();
                c.Set(Comp(t, ratio, knee, 10, 100));
                c.SnapParams();
                for(float level = -60.0f; level <= 6.0f; level += 1.0f)
                {
                    const double got  = Hold(c, level, 48000);
                    const double want = comp::StaticGr(level, t, ratio, knee);
                    worst             = std::fmax(worst, std::fabs(got - want));
                    ++cases;
                }
            }
    METRIC("OPTO static curve: worst |gr - VCA curve| = %.4f dB over %d points (36 settings)", worst, cases);
    CHECK(worst < 0.05);
}

namespace
{
// The level that the static curve (knee 0, threshold -30) reduces by gr at `ratio`.
float LevelFor(double gr, double ratio) { return float(-30.0 + gr / (1.0 - 1.0 / ratio)); }
} // namespace

TEST(comp_opto_attack_follows_the_setting)
{
    // The cell charges in conductance with ATTACK, so in dB deep reduction arrives sooner:
    // the 63% time is the setting at light reduction, about half of it at 20 dB.
    double lo = 1e9, hi = 0;
    for(float attack : {1.0f, 10.0f, 50.0f})
    {
        double prev = 1e9;
        for(float gr : {3.0f, 10.0f, 20.0f})
        {
            CompOpto c;
            c.Init();
            c.Set(Comp(-30, 3, 0, attack, 100));
            c.SnapParams();
            Hold(c, -100.0f, 100);
            std::vector<float> tr;
            const float        end = Hold(c, LevelFor(gr, 3), int(kFs), &tr);
            const double       r   = Tau(tr, 0, end) * 1000.0 / attack;
            METRIC("OPTO attack %4.0f ms, to %4.1f dB: 63%% in %.2f x the setting", attack, gr, r);
            CHECK(r < prev); // deeper is sooner
            prev = r;
            lo   = std::fmin(lo, r);
            hi   = std::fmax(hi, r);
        }
    }
    CHECK(lo > 0.35 && hi < 1.0);
}

namespace
{
// Release of the cell after `held_s` at about `gr` dB: times to 50% and to 10% of the
// starting reduction, and the slow tail's time constant (from 30% to 30%/e).
struct OptoRelease
{
    double start, t50, t10, tail;
};
OptoRelease Release(float gr, double held_s, float release_ms = 60)
{
    CompOpto c;
    c.Init();
    c.Set(Comp(-30, 3, 0, 10, release_ms));
    c.SnapParams();
    OptoRelease r;
    r.start = Hold(c, LevelFor(gr, 3), int(kFs * held_s));
    std::vector<float> tr(1, float(r.start));
    Hold(c, -100.0f, int(kFs * 30), &tr);
    r.t50             = TimeTo(tr, 0.5 * r.start);
    r.t10             = TimeTo(tr, 0.1 * r.start);
    const double t30  = TimeTo(tr, 0.3 * r.start);
    const double t30e = TimeTo(tr, 0.3 * r.start / std::exp(1.0));
    r.tail            = t30e - t30;
    return r;
}
} // namespace

TEST(comp_opto_releases_in_two_stages)
{
    const OptoRelease r = Release(12, 2);
    METRIC("OPTO RELEASE 60 ms, from %.1f dB (2 s held): 50%% in %.0f ms, 10%% in %.2f s, slow tail tau %.2f s",
           r.start, 1000 * r.t50, r.t10, r.tail);
    CHECK(r.t50 > 0.02 && r.t50 < 0.2); // fast to about half
    CHECK(r.t10 > 5 * r.t50);           // then slow
    CHECK(r.tail > 0.5 && r.tail < 5.0);
}

TEST(comp_opto_release_follows_the_setting)
{
    // Both stages scale with RELEASE (the slow one up to 10 s).
    const OptoRelease a = Release(12, 2, 30), b = Release(12, 2, 300);
    METRIC("OPTO from 12 dB: RELEASE 30 ms: 50%% in %.0f ms, 10%% in %.2f s; RELEASE 300 ms: 50%% in %.0f ms, 10%% "
           "in %.2f s",
           1000 * a.t50, a.t10, 1000 * b.t50, b.t10);
    CHECK(b.t50 > 7 * a.t50 && b.t50 < 13 * a.t50);
    CHECK(b.t10 > 5 * a.t10);
}

TEST(comp_opto_recovers_more_slowly_after_long_compression)
{
    const OptoRelease short_ = Release(14, 1), long_ = Release(14, 10);
    METRIC("OPTO 14 dB held 1 s: 10%% in %.2f s (tail %.2f s); held 10 s: 10%% in %.2f s (tail %.2f s)", short_.t10,
           short_.tail, long_.t10, long_.tail);
    CHECK(long_.t10 > 1.5 * short_.t10);
    const OptoRelease light = Release(4, 10);
    METRIC("OPTO 4 dB held 10 s (lighter): 10%% in %.2f s (tail %.2f s)", light.t10, light.tail);
    CHECK(long_.tail > light.tail);
}

// ---------------------------------------------------------------- switching

TEST(multiband_character_switch_is_click_free)
{
    struct Move
    {
        const char*   name;
        CompCharacter from, to, then;
    };
    const Move moves[] = {
        {"VCA -> FET", CompCharacter::kVca, CompCharacter::kFet, CompCharacter::kFet},
        {"FET -> OPTO", CompCharacter::kFet, CompCharacter::kOpto, CompCharacter::kOpto},
        {"OPTO -> VCA", CompCharacter::kOpto, CompCharacter::kVca, CompCharacter::kVca},
        {"VCA -> OPTO", CompCharacter::kVca, CompCharacter::kOpto, CompCharacter::kOpto},
        {"VCA -> FET -> OPTO, 1 ms apart", CompCharacter::kVca, CompCharacter::kFet, CompCharacter::kOpto},
    };
    double worst = -300;
    for(const Move& m : moves)
        for(StereoMode mode : {StereoMode::kLink, StereoMode::kMidSide})
        {
            Multiband mb;
            mb.Init();
            MultibandSettings s;
            s.stereo = mode;
            for(auto& b : s.band)
            {
                b.comp      = Comp(-12, 4, 6, 5, 200);
                b.character = m.from;
            }
            mb.SetTarget(s);
            mb.Snap();
            std::vector<float> l = run::SoftTone(300, 0.5, 48000);
            std::vector<float> r = run::SoftTone(300, 0.4, 48000);
            run::Multiband(mb, l, r, [&](int block) {
                if(block == 200 || block == 201)
                {
                    s.band[1].character = block == 200 ? m.to : m.then;
                    mb.SetTarget(s);
                }
            });
            CHECK(mb.Character(1) == m.then);
            const double res = Db(measure::Peak(run::ClickResidual(l), 4800) / 0.5);
            METRIC("%-32s %s residual %6.1f dB", m.name, mode == StereoMode::kLink ? "LINK" : "M/S ", res);
            worst = std::fmax(worst, res);
            CHECK_MSG(res < -80.0, "%s: %.1f dB", m.name, res);
        }
    METRIC("worst character-switch residual = %.1f dB re tone", worst);
}

TEST(multiband_character_switch_settles_to_the_new_character)
{
    // VCA -> FET mid-signal ends where a band started as FET would (the FET's history
    // differs for a while, so compare after it has had 4 s to forget).
    for(CompCharacter to : {CompCharacter::kFet, CompCharacter::kOpto})
    {
        auto run = [&](bool switch_mid) {
            Multiband mb;
            mb.Init();
            MultibandSettings s;
            for(auto& b : s.band)
            {
                b.comp      = Comp(-24, 4, 6, 5, 100);
                b.character = switch_mid ? CompCharacter::kVca : to;
            }
            mb.SetTarget(s);
            mb.Snap();
            std::vector<float> l = measure::Sine(300, 0.5, 48000 * 24), r = l;
            run::Multiband(mb, l, r, [&](int block) {
                if(switch_mid && block == 200)
                {
                    for(auto& b : s.band)
                        b.character = to;
                    mb.SetTarget(s);
                }
            });
            return Db(measure::Peak(l, l.size() - 4800));
        };
        const double switched = run(true), direct = run(false);
        METRIC("VCA -> %s: settled peak %.3f dBFS, started as %s %.3f dBFS", to == CompCharacter::kFet ? "FET " : "OPTO",
               switched, to == CompCharacter::kFet ? "FET " : "OPTO", direct);
        CHECK(std::fabs(switched - direct) < 0.05);
    }
}

TEST(comp_opto_tube_stage_adds_second_harmonic)
{
    // 500 Hz at -6 and -18 dBFS through a band set to OPTO (3:1, threshold -20): the tube
    // stage's signature is the second harmonic, above the third, falling with level.
    auto run = [](CompCharacter ch, double amp, double* h2, double* h3) {
        Multiband mb;
        mb.Init();
        MultibandSettings s;
        s.xover_lo_hz = 60;
        s.xover_hi_hz = 10000;
        for(auto& b : s.band)
        {
            b.comp      = Comp(-20, 3, 6, 10, 150);
            b.character = ch;
        }
        mb.SetTarget(s);
        mb.Snap();
        std::vector<float> l = measure::Sine(500, amp, 48000 + 32768), r = l;
        run::Multiband(mb, l, r);
        const auto   m = measure::Spectrum(l, 48000, 32768);
        const double f = measure::ToneAmp(m, 500, 32768);
        *h2            = Db(measure::ToneAmp(m, 1000, 32768) / f);
        *h3            = Db(measure::ToneAmp(m, 1500, 32768) / f);
    };
    double o2, o3, q2, q3, v2, v3;
    run(CompCharacter::kOpto, 0.5, &o2, &o3);
    run(CompCharacter::kOpto, 0.125, &q2, &q3);
    run(CompCharacter::kVca, 0.5, &v2, &v3);
    METRIC("OPTO at -6 dBFS: H2 %.1f dB, H3 %.1f dB; at -18 dBFS: H2 %.1f dB. VCA at -6 dBFS: H2 %.1f, H3 %.1f dB", o2,
           o3, q2, v2, v3);
    CHECK(o2 > -45 && o2 < -25);
    CHECK(o2 > o3 + 10);
    CHECK(q2 < o2 - 6);
    CHECK(o2 > v2 + 15);
}

// After a setting moves, each detector's smoothed settings reach their targets exactly
// (a float one-pole stops short; the snap closes the gap) and it matches one set there
// from the start.
TEST(detector_settings_settle_exactly_after_a_move)
{
    CompSettings from, to;
    from.threshold_db = -20.0f;
    from.ratio        = 2.0f;
    from.knee_db      = 3.0f;
    to.threshold_db   = -44.0f;
    to.ratio          = 20.0f;
    to.knee_db        = 12.0f;
    double worst      = 0;
    auto check        = [&](auto moved, auto fresh, const char* name) {
        moved.Init();
        moved.Set(from);
        moved.SnapParams();
        moved.Reset();
        fresh.Init();
        fresh.Set(to);
        fresh.SetOffset(6.0f);
        fresh.SnapParams();
        fresh.Reset();
        std::vector<float> lv(48), a(48), b(48);
        moved.Set(to);
        moved.SetOffset(6.0f);
        for(int blk = 0; blk < 1000; ++blk) // 1 s: the move, then the snap
        {
            for(int i = 0; i < 48; ++i)
                lv[size_t(i)] = -30.0f + 10.0f * std::sin(0.002f * float(blk * 48 + i));
            moved.Process(lv.data(), a.data(), 48);
            fresh.Process(lv.data(), b.data(), 48);
        }
        // the gain state differs by the history of the move; reset both to compare curves
        moved.Reset(0.0f);
        fresh.Reset(0.0f);
        double d = 0;
        for(int blk = 0; blk < 100; ++blk)
        {
            for(int i = 0; i < 48; ++i)
                lv[size_t(i)] = -60.0f + 0.01f * float(blk * 48 + i);
            moved.Process(lv.data(), a.data(), 48);
            fresh.Process(lv.data(), b.data(), 48);
            for(int i = 0; i < 48; ++i)
                d = std::fmax(d, std::fabs(double(a[size_t(i)]) - b[size_t(i)]));
        }
        METRIC("%s: after a 1 s move, |gr - gr of a detector set there| = %.2e dB", name, d);
        worst = std::fmax(worst, d);
    };
    check(CompVca{}, CompVca{}, "VCA");
    check(CompFet{}, CompFet{}, "FET");
    check(CompOpto{}, CompOpto{}, "OPTO");
    CHECK(worst == 0.0);
}

TEST(multiband_makeup_auto_follows_each_bands_gain_reduction)
{
    // MAKEUP AUTO (TARGETS.md, P6): a 500 Hz tone compressed in the mid band comes back to
    // its own level over ~3 s, whatever the threshold; a step in drive moves it without a
    // click; a band left alone gets no makeup.
    for(float threshold : {-12.0f, -24.0f})
    {
        Multiband mb;
        mb.Init();
        MultibandSettings s;
        s.xover_lo_hz = 60;
        s.xover_hi_hz = 10000;
        for(auto& b : s.band)
        {
            b.comp        = Comp(threshold, 4, 0, 5, 100);
            b.makeup_auto = true;
        }
        mb.SetTarget(s);
        mb.Snap();
        const int          n = 48000 * 24;
        std::vector<float> l = measure::Sine(500, 0.5, n), r = l;
        run::Multiband(mb, l, r, [&](int block) {
            if(block == 12 * 48000 / 48) // 12 s in: 6 dB more drive
            {
                s.drive_db = 6.0f;
                mb.SetTarget(s);
            }
        });
        auto level = [&](double t0) {
            double e = 0;
            const int a = static_cast<int>(t0 * 48000);
            for(int i = a; i < a + 4800; ++i)
                e += double(l[i]) * l[i];
            return Db(std::sqrt(e / 4800) / (0.5 / std::sqrt(2.0)));
        };
        const double early = level(0.2), settled = level(11.5), after = level(23.5);
        const double click = Db(measure::Peak(run::ClickResidual(l), 4800) / 0.5);
        METRIC("MAKEUP AUTO (3 s), threshold %.0f dB: tone at %.1f dB 0.2 s in, %.2f dB at 11.5 s (makeup %.1f dB), %.2f "
               "dB 11.5 s after 6 dB more drive; low band's makeup %.2f dB; residual above 6 kHz %.1f dB",
               double(threshold), early, settled, double(mb.AutoMakeupDb(1)), after, double(mb.AutoMakeupDb(0)), click);
        CHECK(early < -2.0);
        CHECK(std::fabs(settled) < 1.0 && std::fabs(after) < 1.0);
        CHECK(mb.AutoMakeupDb(0) < 0.1f);
        CHECK(click < -80.0);
    }
}
