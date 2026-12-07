// VCA compressor and the 3-band wrapper.
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen::dsp;
using measure::Db;

namespace
{
// Gain reduction from a VCA detector after n samples of constant level.
float RunVca(CompVca& c, float level_db, int n, std::vector<float>* trace = nullptr)
{
    std::vector<float> lv(n, level_db), gr(n);
    c.Process(lv.data(), gr.data(), n);
    if(trace)
        trace->insert(trace->end(), gr.begin(), gr.end());
    return gr.back();
}

// Seconds for gr to cover 63.2% of the way from its start to its end.
double TimeConstant(const std::vector<float>& gr)
{
    const double a = gr.front(), b = gr.back(), target = a + (b - a) * (1.0 - std::exp(-1.0));
    for(size_t i = 1; i < gr.size(); ++i)
        if((b > a && gr[i] >= target) || (b < a && gr[i] <= target))
        {
            // linear interpolation between samples
            // gr[0] is the state before the step, gr[i] after i samples.
            const double f = (target - gr[i - 1]) / (double(gr[i]) - gr[i - 1]);
            return (double(i - 1) + f) / 48000.0;
        }
    return -1;
}

double Rms(const std::vector<float>& x, size_t from)
{
    double s = 0;
    for(size_t i = from; i < x.size(); ++i)
        s += double(x[i]) * x[i];
    return std::sqrt(s / double(x.size() - from));
}
} // namespace

TEST(comp_vca_static_curve_matches_spec)
{
    double worst = 0;
    int    cases = 0;
    for(float t : {-40.0f, -20.0f, -6.0f})
        for(float ratio : {1.5f, 2.0f, 4.0f, 10.0f, 50.0f})
            for(float knee : {0.0f, 6.0f, 12.0f})
            {
                CompVca c;
                c.Init();
                c.SetRms(0); // the gain computer alone (the RMS detector has its own test)
                CompSettings s;
                s.threshold_db = t;
                s.ratio        = ratio;
                s.knee_db      = knee;
                s.attack_ms    = 1;
                s.release_ms   = 10;
                c.Set(s);
                c.SnapParams();
                for(float level = -60.0f; level <= 6.0f; level += 0.5f)
                {
                    const double got  = RunVca(c, level, 4800);
                    const double want = comp::StaticGr(level, t, ratio, knee);
                    worst             = std::fmax(worst, std::fabs(got - want));
                    ++cases;
                }
            }
    METRIC("static curve: worst |gr - spec| = %.4f dB over %d points (45 settings)", worst, cases);
    CHECK(worst < 0.5);
}

TEST(comp_vca_attack_and_release_time_constants)
{
    double worst = 0;
    for(float attack : {0.5f, 2.0f, 10.0f, 50.0f, 100.0f})
        for(float release : {20.0f, 150.0f, 1000.0f, 3000.0f})
        {
            CompVca c;
            c.Init();
            c.SetRms(0); // the smoothing alone (the RMS detector has its own test)
            CompSettings s;
            s.threshold_db = -30;
            s.ratio        = 4;
            s.knee_db      = 0;
            s.attack_ms    = attack;
            s.release_ms   = release;
            c.Set(s);
            c.SnapParams();
            RunVca(c, -40, 4800); // settled, no reduction
            std::vector<float> up{c.State()}, down;
            RunVca(c, 0, int(48 * attack * 12), &up); // 12 time constants
            down.push_back(c.State());
            RunVca(c, -40, int(48 * release * 12), &down);
            const double ta = TimeConstant(up) * 1000, tr = TimeConstant(down) * 1000;
            worst = std::fmax(worst, std::fmax(std::fabs(ta / attack - 1), std::fabs(tr / release - 1)));
        }
    METRIC("attack and release: worst deviation from the set time constant = %.2f%% (20 settings)", worst * 100);
    CHECK(worst < 0.10); // ROADMAP: within 10%
}

TEST(multiband_is_transparent_below_threshold)
{
    // All thresholds at 0 dBFS, signal at -40 dB: the output is the crossover's allpass.
    Multiband mb;
    mb.Init();
    MultibandSettings s;
    for(auto& b : s.band)
        b.comp.threshold_db = 0;
    mb.SetTarget(s);
    mb.Snap();
    std::vector<float> l = run::Impulse(1 << 15), r = run::Impulse(1 << 15);
    for(size_t i = 0; i < l.size(); ++i)
        l[i] = r[i] = l[i] * 0.01f;
    run::Multiband(mb, l, r);
    double worst = 0;
    for(double f : measure::LogFreqs(20, 20000, 200))
        worst = std::fmax(worst, std::fabs(Db(measure::DftAt(l, f)) + 40.0));
    METRIC("uncompressed: worst deviation from flat = %.4f dB", worst);
    CHECK(worst < 0.1);
}

TEST(multiband_compresses_a_band_to_the_static_curve)
{
    // A 775 Hz tone (mid band, 60 Hz / 10 kHz splits) at -6 dBFS peak, threshold -20, 4:1, hard knee.
    for(StereoMode mode : {StereoMode::kLink, StereoMode::kMidSide})
    {
        Multiband mb;
        mb.Init();
        MultibandSettings s;
        s.xover_lo_hz = 60;
        s.xover_hi_hz = 10000;
        s.stereo      = mode;
        for(auto& b : s.band)
        {
            b.comp.threshold_db = -20;
            b.comp.ratio        = 4;
            b.comp.knee_db      = 0;
            b.comp.attack_ms    = 5;
            b.comp.release_ms   = 300;
        }
        mb.SetTarget(s);
        mb.Snap();
        std::vector<float> l = measure::Sine(775, 0.5, 48000), r = l;
        run::Multiband(mb, l, r);
        const double out  = Db(Rms(l, 24000) * std::sqrt(2.0));
        const double want = -6.02 - comp::StaticGr(-6.02, -20, 4, 0);
        METRIC("%s: output %.2f dBFS peak, static curve says %.2f (GR meter %.2f dB)",
               mode == StereoMode::kLink ? "LINK" : "M/S ", out, want, mb.GainReductionDb(1));
        CHECK(std::fabs(out - want) < 0.5);
        CHECK(std::fabs(mb.GainReductionDb(1) - comp::StaticGr(-6.02, -20, 4, 0)) < 0.5);
        CHECK(mb.GainReductionDb(0) < 0.5 && mb.GainReductionDb(2) < 0.5);
    }
}

TEST(multiband_peak_detector_on_a_sine)
{
    // The detector follows instantaneous level, which falls to nothing at every zero
    // crossing; between peaks it releases. On a steady sine it settles below the
    // static curve's value at the peak, by an amount set by attack against release.
    for(float attack : {1.0f, 10.0f, 30.0f})
        for(float release : {50.0f, 150.0f, 500.0f})
        {
            Multiband mb;
            mb.Init();
            MultibandSettings s;
            s.xover_lo_hz = 60;
            s.xover_hi_hz = 10000;
            for(auto& b : s.band)
            {
                b.comp.threshold_db = -20;
                b.comp.ratio        = 4;
                b.comp.knee_db      = 0;
                b.comp.attack_ms    = attack;
                b.comp.release_ms   = release;
            }
            mb.SetTarget(s);
            mb.Snap();
            std::vector<float> l = measure::Sine(775, 0.5, 48000), r = l;
            run::Multiband(mb, l, r);
            const double under = comp::StaticGr(-6.02, -20, 4, 0) - (-6.02 - Db(Rms(l, 24000) * std::sqrt(2.0)));
            METRIC("attack %4.0f ms, release %4.0f ms: %.2f dB less reduction than the static curve at the peak", attack,
                   release, under);
            CHECK(under > -0.1 && under < 3.0);
        }
}

TEST(multiband_makeup_drive_and_ratio_one)
{
    // Makeup lifts its band; DRIVE behaves as a lower threshold.
    auto run = [](float makeup, float drive, float threshold) {
        Multiband mb;
        mb.Init();
        MultibandSettings s;
        s.xover_lo_hz = 60;
        s.xover_hi_hz = 10000;
        s.drive_db    = drive;
        for(auto& b : s.band)
        {
            b.comp.threshold_db = threshold;
            b.comp.knee_db      = 0;
            b.comp.makeup_db    = makeup;
        }
        mb.SetTarget(s);
        mb.Snap();
        std::vector<float> l = measure::Sine(775, 0.5, 48000), r = l;
        run::Multiband(mb, l, r);
        return Db(Rms(l, 24000) * std::sqrt(2.0));
    };
    const double plain = run(0, 0, 0), lifted = run(6, 0, 0);
    const double driven = run(0, 10, -10), lowered = run(0, 0, -20);
    METRIC("makeup +6 dB: %+.2f dB; drive 10 dB at -10 dB threshold %.2f vs threshold -20 %.2f dBFS",
           lifted - plain, driven, lowered);
    CHECK(std::fabs(lifted - plain - 6.0) < 0.05);
    CHECK(std::fabs(driven - lowered) < 0.05);
}

TEST(multiband_stereo_link_and_mid_side)
{
    // Loud left, quiet right, same tone (mid band).
    auto run = [](StereoMode mode, float lamp, float ramp, double* lout, double* rout) {
        Multiband mb;
        mb.Init();
        MultibandSettings s;
        s.xover_lo_hz = 60;
        s.xover_hi_hz = 10000;
        s.stereo      = mode;
        for(auto& b : s.band)
        {
            b.comp.threshold_db = -20;
            b.comp.ratio        = 4;
            b.comp.knee_db      = 0;
            b.comp.attack_ms    = 1;
            b.comp.release_ms   = 500;
        }
        mb.SetTarget(s);
        mb.Snap();
        std::vector<float> l = measure::Sine(775, lamp, 48000), r = measure::Sine(775, ramp, 48000);
        run::Multiband(mb, l, r);
        *lout = Db(Rms(l, 24000) * std::sqrt(2.0));
        *rout = Db(Rms(r, 24000) * std::sqrt(2.0));
    };
    double l, r;
    run(StereoMode::kLink, 0.5f, 0.05f, &l, &r);
    METRIC("LINK, L -6 / R -26 dBFS in: L %.2f, R %.2f out (both down %.2f / %.2f dB)", l, r, -6.02 - l, -26.02 - r);
    CHECK(std::fabs((-6.02 - l) - (-26.02 - r)) < 0.1); // same reduction on both

    // Mono in M/S: S is zero, so L and R stay identical and only M is compressed.
    run(StereoMode::kMidSide, 0.5f, 0.5f, &l, &r);
    METRIC("M/S, mono in: L %.2f, R %.2f dBFS out", l, r);
    CHECK(std::fabs(l - r) < 1e-3);
    CHECK(std::fabs(l - (-6.02 - comp::StaticGr(-6.02, -20, 4, 0))) < 0.5);

    // Pure side (L = -R) in M/S: compressed by the side detector alike.
    run(StereoMode::kMidSide, 0.5f, -0.5f, &l, &r);
    METRIC("M/S, side-only in: L %.2f, R %.2f dBFS out", l, r);
    CHECK(std::fabs(l - (-6.02 - comp::StaticGr(-6.02, -20, 4, 0))) < 0.5);
}

TEST(multiband_sc_hpf_keeps_the_low_band_from_pumping)
{
    auto gr = [](float sc_hz) {
        Multiband mb;
        mb.Init();
        MultibandSettings s;
        s.sc_hpf_hz = sc_hz;
        for(auto& b : s.band)
        {
            b.comp.threshold_db = -20;
            b.comp.knee_db      = 0;
        }
        mb.SetTarget(s);
        mb.Snap();
        std::vector<float> l = measure::Sine(40, 0.5, 48000), r = l;
        run::Multiband(mb, l, r);
        return mb.GainReductionDb(0);
    };
    const double off = gr(0), on = gr(150);
    METRIC("40 Hz at -6 dBFS: low-band GR %.2f dB with SC HPF off, %.2f dB at 150 Hz", off, on);
    CHECK(off > 8.0);
    CHECK(on < 2.0);
}

TEST(multiband_solo_and_mute)
{
    // Tones at 30 Hz, 548 Hz and 10 kHz: one per band with 120 Hz / 2.5 kHz splits.
    auto levels = [](void (*setup)(MultibandSettings&), double* out) {
        Multiband mb;
        mb.Init();
        MultibandSettings s;
        for(auto& b : s.band)
            b.comp.threshold_db = 0;
        setup(s);
        mb.SetTarget(s);
        mb.Snap();
        std::vector<float> l(1 << 15);
        for(size_t i = 0; i < l.size(); ++i)
            l[i] = float(0.05 * (std::sin(2 * measure::kPi * 30 * i / 48000) + std::sin(2 * measure::kPi * 548 * i / 48000)
                                 + std::sin(2 * measure::kPi * 10000 * i / 48000)));
        std::vector<float> r = l;
        run::Multiband(mb, l, r);
        const std::vector<float> tail(l.begin() + 16384, l.end());
        const double             hz[3] = {30, 548, 10000};
        for(int b = 0; b < 3; ++b)
            out[b] = Db(std::abs(measure::DftAt(tail, hz[b])) * 2 / double(tail.size()) / 0.05);
    };
    double all[3], solo_mid[3], mute_low[3];
    levels([](MultibandSettings&) {}, all);
    levels([](MultibandSettings& s) { s.band[1].solo = true; }, solo_mid);
    levels([](MultibandSettings& s) { s.band[0].mute = true; }, mute_low);
    METRIC("tone levels (30 Hz / 548 Hz / 10 kHz), dB: all %.1f %.1f %.1f | solo mid %.1f %.1f %.1f | mute low %.1f %.1f %.1f",
           all[0], all[1], all[2], solo_mid[0], solo_mid[1], solo_mid[2], mute_low[0], mute_low[1], mute_low[2]);
    for(double v : all)
        CHECK(std::fabs(v) < 0.2);
    CHECK(std::fabs(solo_mid[1]) < 0.2 && solo_mid[0] < -40 && solo_mid[2] < -40);
    CHECK(mute_low[0] < -40 && std::fabs(mute_low[1]) < 0.2 && std::fabs(mute_low[2]) < 0.2);
}

TEST(multiband_parameter_moves_are_click_free)
{
    // A 300 Hz tone (mid band) at -6 dBFS; every move happens at 200 ms.
    struct Move
    {
        const char* name;
        void (*change)(MultibandSettings&);
    };
    const Move moves[] = {
        {"threshold 0 -> -30 dB", [](MultibandSettings& s) { s.band[1].comp.threshold_db = -30; }},
        {"ratio 1.5 -> 50", [](MultibandSettings& s) { s.band[1].comp.ratio = 50; }},
        {"makeup 0 -> +12 dB", [](MultibandSettings& s) { s.band[1].comp.makeup_db = 12; }},
        {"drive 0 -> 24 dB", [](MultibandSettings& s) { s.drive_db = 24; }},
        {"solo low band (mid fades out)", [](MultibandSettings& s) { s.band[0].solo = true; }},
        {"mute mid band", [](MultibandSettings& s) { s.band[1].mute = true; }},
        {"LINK -> M/S", [](MultibandSettings& s) { s.stereo = StereoMode::kMidSide; }},
        {"crossover 120/2500 -> 500/1000 Hz", [](MultibandSettings& s) { s.xover_lo_hz = 500; s.xover_hi_hz = 1000; }},
    };
    auto start = [] {
        MultibandSettings s;
        for(auto& b : s.band)
        {
            b.comp.threshold_db = -12;
            b.comp.ratio        = 1.5f;
            b.comp.attack_ms    = 10;
            b.comp.release_ms   = 200;
        }
        return s;
    };
    double worst = -300;
    for(const Move& m : moves)
    {
        double res[2];
        for(int moved = 0; moved < 2; ++moved)
        {
            Multiband mb;
            mb.Init();
            MultibandSettings s = start();
            mb.SetTarget(s);
            mb.Snap();
            std::vector<float> l = run::SoftTone(300, 0.5, 48000);
            std::vector<float> r = run::SoftTone(300, 0.4, 48000); // not mono, so M/S has a side
            run::Multiband(mb, l, r, [&](int block) {
                if(block == 200 && moved)
                {
                    m.change(s);
                    mb.SetTarget(s);
                }
            });
            res[moved] = Db(measure::Peak(run::ClickResidual(l), 4800) / 0.5);
        }
        METRIC("%-36s residual %6.1f dB (still %6.1f)", m.name, res[1], res[0]);
        worst = std::fmax(worst, res[1]);
        CHECK_MSG(res[1] < -80.0, "%s: %.1f dB", m.name, res[1]);
    }
    METRIC("worst click residual = %.1f dB re tone", worst);
}

TEST(multiband_stereo_switch_settles_to_the_new_mode)
{
    // LINK -> M/S mid-signal ends where a compressor started in M/S would.
    auto run = [](bool switch_mid) {
        Multiband mb;
        mb.Init();
        MultibandSettings s;
        s.stereo = switch_mid ? StereoMode::kLink : StereoMode::kMidSide;
        for(auto& b : s.band)
        {
            b.comp.threshold_db = -30;
            b.comp.attack_ms    = 1;
            b.comp.release_ms   = 50;
        }
        mb.SetTarget(s);
        mb.Snap();
        std::vector<float> l = measure::Sine(300, 0.5, 48000), r = measure::Sine(300, 0.1, 48000);
        run::Multiband(mb, l, r, [&](int block) {
            if(switch_mid && block == 200)
            {
                s.stereo = StereoMode::kMidSide;
                mb.SetTarget(s);
            }
        });
        return std::vector<float>(r.end() - 4800, r.end());
    };
    const std::vector<float> switched = run(true), direct = run(false);
    double                   diff = 0;
    for(size_t i = 0; i < switched.size(); ++i)
        diff = std::fmax(diff, std::fabs(double(switched[i]) - direct[i]));
    METRIC("after LINK -> M/S: max difference from a fresh M/S run = %.2e", diff);
    CHECK(diff < 1e-4);
}

// The VCA's RMS detector: a steady sine reads its peak level (so THRESHOLD means the same
// as on the peak-reading FET and OPTO), and a short burst reads low, so less of it is
// caught before the gain moves.
TEST(comp_vca_rms_detector)
{
    auto run = [](bool rms, double burst_ms, double* settled) {
        CompVca c;
        c.Init();
        if(!rms)
            c.SetRms(0);
        CompSettings s;
        s.threshold_db = -30;
        s.ratio        = 4;
        s.knee_db      = 0;
        s.attack_ms    = 0.5f;
        s.release_ms   = 100;
        c.Set(s);
        c.SnapParams();
        const int          n = 48000, on = int(48 * burst_ms);
        std::vector<float> lv(static_cast<size_t>(n)), gr(static_cast<size_t>(n));
        for(int i = 0; i < n; ++i)
        {
            const double x = i >= 4800 && i < 4800 + on ? 0.5 * std::sin(2 * M_PI * 1000.0 * i / 48000.0) : 1e-5;
            lv[size_t(i)]  = float(20 * std::log10(std::fabs(x) + 1e-12));
        }
        c.Process(lv.data(), gr.data(), n);
        double peak = 0, mean = 0;
        for(int i = 4800; i < 4800 + on; ++i)
            peak = std::fmax(peak, gr[size_t(i)]);
        // mean over the last 10 ms of the burst
        for(int i = 4800 + on - 480; i < 4800 + on; ++i)
            mean += gr[size_t(i)] / 480.0;
        if(settled)
            *settled = mean;
        return peak;
    };
    double rms_steady = 0, peak_steady = 0;
    run(true, 500, &rms_steady);
    run(false, 500, &peak_steady);
    const double want = comp::StaticGr(-6.02, -30, 4, 0);
    METRIC("VCA, 1 kHz sine at -6 dBFS held: RMS detector %.2f dB, peak detector %.2f dB, static curve %.2f dB",
           rms_steady, peak_steady, want);
    CHECK(std::fabs(rms_steady - want) < 0.3);
    const double rms_burst = run(true, 2, nullptr), peak_burst = run(false, 2, nullptr);
    METRIC("VCA, 2 ms burst at -6 dBFS: most reduction %.2f dB with the RMS detector, %.2f dB reading peaks", rms_burst,
           peak_burst);
    CHECK(rms_burst < peak_burst - 3);
}
