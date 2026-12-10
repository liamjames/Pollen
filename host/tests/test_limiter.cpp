// Lookahead limiter.
#include <algorithm>
#include <random>
#include <string>
#include "dsp/master/limiter.h"
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen::dsp;
using measure::Db;

namespace
{
constexpr double kPiT = pollen::dsp::kPiD;

struct Stereo
{
    std::string        name;
    std::vector<float> l, r;
};

template <typename F>
void Run(Limiter& lim, std::vector<float>& l, std::vector<float>& r, F on_block)
{
    for(size_t i = 0, b = 0; i < l.size(); i += 48, ++b)
    {
        on_block(b);
        const int n = int(std::min<size_t>(48, l.size() - i));
        lim.Process(&l[i], &r[i], n);
    }
}
void Run(Limiter& lim, std::vector<float>& l, std::vector<float>& r)
{
    Run(lim, l, r, [](size_t) {});
}

// Reference true-peak meter: 4x points from a long interpolator (Kaiser beta 8,
// 64 taps per phase, double), so it is far more accurate than the limiter's detector.
struct TpMeter
{
    static constexpr int kT = 64, kHalf = 4 * kT / 2;
    double               c[3][kT];
    TpMeter()
    {
        auto i0 = [](double x) {
            double s = 1, t = 1;
            for(int k = 1; k < 60; ++k)
            {
                t *= (x / (2 * k)) * (x / (2 * k));
                s += t;
            }
            return s;
        };
        const double beta = 8.0;
        for(int p = 1; p <= 3; ++p)
            for(int k = 0; k < kT; ++k)
            {
                const double d = 4.0 * (k - kT / 2) + p, u = d / (kHalf + 4);
                c[p - 1][k]    = std::sin(kPiT * d / 4) / (kPiT * d / 4) * i0(beta * std::sqrt(1 - u * u)) / i0(beta);
            }
    }
    // max over samples and the 3 points after each (skipping the ends)
    double Peak(const std::vector<float>& x) const
    {
        double m = 0;
        for(size_t n = kT; n + kT < x.size(); ++n)
        {
            m = std::max(m, std::fabs(double(x[n])));
            for(int p = 0; p < 3; ++p)
            {
                double acc = 0;
                // point p+1 quarters after x[n]: uses x[n + kT/2 - k]
                for(int k = 0; k < kT; ++k)
                    acc += c[p][k] * x[n + kT / 2 - k];
                m = std::max(m, std::fabs(acc));
            }
        }
        return m;
    }
};
const TpMeter& Meter()
{
    static TpMeter m;
    return m;
}

// Linear-phase low-pass, windowed sinc (255 taps, Kaiser beta 8), in place: flat to
// 20 kHz, below -80 dB from about 21 kHz. Stands in for the codec's ADC filter and the
// saturator's downsampler, which band-limit everything that reaches the limiter.
void BandLimit(std::vector<float>& x, double fc = 20500.0)
{
    const int           T = 255, h = T / 2;
    std::vector<double> k(T);
    auto                i0 = [](double v) {
        double s = 1, t = 1;
        for(int j = 1; j < 60; ++j)
        {
            t *= (v / (2 * j)) * (v / (2 * j));
            s += t;
        }
        return s;
    };
    for(int i = 0; i < T; ++i)
    {
        const double d = i - h, u = d / (h + 1), wc = 2 * fc / 48000.0;
        k[i] = (d == 0 ? wc : std::sin(kPiT * wc * d) / (kPiT * d)) * i0(8 * std::sqrt(1 - u * u)) / i0(8);
    }
    std::vector<float> y(x.size());
    for(size_t n = 0; n < x.size(); ++n)
    {
        double acc = 0;
        for(int i = 0; i < T; ++i)
        {
            const long m = long(n) + h - i;
            if(m >= 0 && m < long(x.size()))
                acc += k[i] * x[m];
        }
        y[n] = float(acc);
    }
    x = y;
}

// Test material, 1.5 s each, peaks near 0 dBFS before drive. full_band = false
// band-limits every signal at 20.5 kHz.
std::vector<Stereo> Corpus(bool full_band = false)
{
    const int           n = 72000;
    std::vector<Stereo> c;
    std::mt19937        rng(1234);
    std::normal_distribution<float> g(0.0f, 1.0f);
    auto add = [&](const char* name, auto fl, auto fr) {
        Stereo s{name, std::vector<float>(n), std::vector<float>(n)};
        for(int i = 0; i < n; ++i)
        {
            s.l[i] = float(fl(i));
            s.r[i] = float(fr(i));
        }
        c.push_back(std::move(s));
    };
    // drum-like: kick (decaying 55 Hz with a pitch drop) + snare noise bursts + hats
    std::vector<float> noise(n), noise2(n);
    for(int i = 0; i < n; ++i)
    {
        noise[i]  = g(rng);
        noise2[i] = g(rng);
    }
    auto drums = [&](int i, const std::vector<float>& nz) {
        const int    beat = i % 12000, half = (i + 6000) % 12000, hat = i % 3000;
        const double tk = beat / 48000.0, ts = half / 48000.0, th = hat / 48000.0;
        const double kick  = 0.9 * std::exp(-tk * 18) * std::sin(2 * kPiT * (55 * tk + 60 * (1 - std::exp(-tk * 30)) / 30));
        const double snare = (half < 12000 && (i / 6000) % 2 == 1 ? 0.5 : 0.0) * std::exp(-ts * 25) * nz[i];
        const double hats  = 0.15 * std::exp(-th * 80) * nz[(i * 7) % n];
        return kick + snare + hats;
    };
    add("drums", [&](int i) { return drums(i, noise); }, [&](int i) { return drums(i, noise2); });
    // "full mix": drums + bass + chords + noise bed
    add("mix",
        [&](int i) {
            const double t = i / 48000.0;
            return 0.55 * drums(i, noise) + 0.3 * std::sin(2 * kPiT * 82.4 * t) + 0.12 * std::sin(2 * kPiT * 329.6 * t)
                   + 0.1 * std::sin(2 * kPiT * 415.3 * t + 1) + 0.05 * noise2[i];
        },
        [&](int i) {
            const double t = i / 48000.0;
            return 0.55 * drums(i, noise2) + 0.3 * std::sin(2 * kPiT * 82.4 * t) + 0.12 * std::sin(2 * kPiT * 493.9 * t)
                   + 0.1 * std::sin(2 * kPiT * 415.3 * t + 2) + 0.05 * noise[i];
        });
    // full-scale log sweep 20 Hz - 20 kHz
    add("sweep",
        [&](int i) {
            const double t = i / 48000.0, T = n / 48000.0, k = std::log(1000.0);
            return 0.99 * std::sin(2 * kPiT * 20 * T / k * (std::exp(t / T * k) - 1));
        },
        [&](int i) { return 0.99 * std::cos(2 * kPiT * 20 * (n / 48000.0) / std::log(1000.0) * (std::exp(i / double(n) * std::log(1000.0)) - 1)); });
    // fs/4 at 45 degrees: sample peak 0.707, true peak 1.0, the classic inter-sample over
    add("fs/4 45deg", [&](int i) { return std::sin(kPiT / 2 * i + kPiT / 4); }, [&](int i) { return std::sin(kPiT / 2 * i + kPiT / 4); });
    // hard-clipped square wave at 1 kHz: big inter-sample overs at the edges
    add("square 1k", [&](int i) { return (i / 24) % 2 ? 0.99 : -0.99; }, [&](int i) { return (i / 24) % 2 ? -0.99 : 0.99; });
    // two tones high up
    add("12k+13k",
        [&](int i) { return 0.5 * std::sin(2 * kPiT * 12000 * i / 48000.0) + 0.5 * std::sin(2 * kPiT * 13000 * i / 48000.0); },
        [&](int i) { return 0.5 * std::sin(2 * kPiT * 12500 * i / 48000.0 + 1) + 0.5 * std::sin(2 * kPiT * 17000 * i / 48000.0); });
    // full-scale white noise with gaps, and isolated impulses
    add("noise bursts", [&](int i) { return ((i / 4800) % 3 == 0 ? 0.0 : 0.33 * noise[i]); },
        [&](int i) { return ((i / 4800) % 3 == 1 ? 0.0 : 0.33 * noise2[i]); });
    add("impulses", [&](int i) { return i % 997 == 0 ? 1.0 : (i % 1531 == 0 ? -1.0 : 0.0); },
        [&](int i) { return i % 1201 == 0 ? 1.0 : 0.0; });
    // silence to full scale in one sample, at a random-looking 100 Hz square
    add("step", [&](int i) { return i < 24000 ? 0.0 : ((i / 240) % 2 ? 1.0 : -1.0); }, [&](int i) { return i < 24000 ? 0.0 : 0.5; });
    if(!full_band)
        for(auto& st : c)
        {
            BandLimit(st.l);
            BandLimit(st.r);
        }
    return c;
}

double TpDb(const std::vector<float>& l, const std::vector<float>& r)
{
    return Db(std::max(Meter().Peak(l), Meter().Peak(r)));
}

// Seconds from sample a to the first sample at or after it where x >= level.
double TimeTo(const std::vector<double>& x, size_t a, double level)
{
    for(size_t i = a; i < x.size(); ++i)
        if(x[i] >= level)
            return double(i - a) / 48000.0;
    return -1;
}
} // namespace

TEST(limiter_meter_reads_true_peak)
{
    // the reference meter itself: fs/4 at 45 degrees and sines up to 20 kHz
    std::vector<float> x(4800);
    for(int i = 0; i < 4800; ++i)
        x[i] = float(0.5 * std::sin(kPiT / 2 * i + kPiT / 4));
    const double fs4 = Db(Meter().Peak(x) / 0.5);
    double       worst = 0;
    for(double f = 1000; f <= 20000; f += 997)
    {
        for(int i = 0; i < 4800; ++i)
            x[i] = float(0.5 * std::sin(2 * kPiT * f * i / 48000.0 + 0.3));
        // a 4x grid can sit up to an eighth of a sample from the crest
        const double floor_db = Db(std::cos(kPiT * f / (4 * 48000.0)));
        const double e        = Db(Meter().Peak(x) / 0.5);
        CHECK_MSG(e <= 0.005 && e >= floor_db - 0.005, "%.0f Hz: %.4f dB", f, e);
        worst = std::max(worst, std::fabs(e));
    }
    METRIC("reference TP meter: fs/4 45deg reads %+.4f dB; 1-20 kHz sines within %.3f dB (4x grid)", fs4, worst);
    CHECK(std::fabs(fs4) < 0.005);
}

TEST(limiter_never_exceeds_ceiling)
{
    // ROADMAP M2: output never exceeds the ceiling on the test corpus; true peak (4x)
    // never above ceiling + 0.1 dB with TRUE PEAK on.
    const auto corpus = Corpus();
    double     worst_over = -1e9, worst_tp[3] = {-1e9, -1e9, -1e9};
    std::string worst_tp_name[3];
    int        runs = 0;
    for(const auto& s : corpus)
        for(float drive : {0.0f, 9.0f, 18.0f})
            for(float ceil : {-12.0f, -1.0f, 0.0f})
                for(float la : {1.0f, 5.0f})
                    for(int tp = 0; tp < 3; ++tp)
                        for(bool au : {true, false})
                        {
                            if(ceil == -12.0f && (tp == 1 || !au))
                                continue; // keep the run count down
                            Limiter lim;
                            lim.Init();
                            LimiterSettings st;
                            st.drive_db     = drive;
                            st.ceiling_db   = ceil;
                            st.lookahead_ms = la;
                            st.release_ms   = au ? 50.0f : 10.0f;
                            st.auto_release = au;
                            st.true_peak    = TruePeak(tp);
                            lim.Set(st);
                            lim.Snap();
                            auto l = s.l, r = s.r;
                            Run(lim, l, r);
                            const double over = Db(lim.TakeOverRatio()); // before the safety clip
                            worst_over        = std::max(worst_over, over);
                            CHECK_MSG(over <= 1e-5, "%s drive %.0f ceil %.0f la %.0f tp %d auto %d: %.6f dB over",
                                      s.name.c_str(), drive, ceil, la, tp, au, over);
                            const double tpo = TpDb(l, r) - ceil;
                            if(tpo > worst_tp[tp])
                            {
                                worst_tp[tp]      = tpo;
                                worst_tp_name[tp] = s.name;
                            }
                            if(tp == 2)
                                CHECK_MSG(tpo <= 0.1, "%s drive %.0f ceil %.0f la %.0f auto %d: TP %+.3f dB",
                                          s.name.c_str(), drive, ceil, la, au, tpo);
                            ++runs;
                        }
    METRIC("limiter, %d runs (9 signals x drive 0/9/18 dB x ceiling -12/-1/0 x lookahead 1/5 ms x TP x release)", runs);
    METRIC("  sample peak before the safety clip: worst %+.6f dB re ceiling (the clip never had real work)", worst_over);
    METRIC("  true peak (4x) re ceiling: TP off %+.2f dB (%s), 2x %+.2f dB (%s), 4x %+.3f dB (%s)", worst_tp[0],
           worst_tp_name[0].c_str(), worst_tp[1], worst_tp_name[1].c_str(), worst_tp[2], worst_tp_name[2].c_str());

    // The same signals without the band limit (content up to 24 kHz), TP 4x, for the record:
    // no short interpolator reads content near Nyquist, so these can overshoot.
    double      fb = -1e9;
    std::string fb_name;
    for(const auto& s : Corpus(true))
    {
        Limiter lim;
        lim.Init();
        LimiterSettings st;
        st.drive_db   = 9.0f;
        st.ceiling_db = -1.0f;
        st.true_peak  = TruePeak::k4x;
        lim.Set(st);
        lim.Snap();
        auto l = s.l, r = s.r;
        Run(lim, l, r);
        CHECK(Db(lim.TakeOverRatio()) <= 1e-5);
        const double tpo = TpDb(l, r) + 1.0;
        if(tpo > fb)
        {
            fb      = tpo;
            fb_name = s.name;
        }
    }
    METRIC("  full band (not band-limited), TP 4x, drive 9 dB: true peak %+.2f dB re ceiling (%s); sample peak held", fb,
           fb_name.c_str());
}

TEST(limiter_latency_and_transparency)
{
    // Below the ceiling the limiter is a pure delay of exactly Latency() samples.
    for(float la : {1.0f, 2.0f, 3.3f, 5.0f})
        for(int tp = 0; tp < 3; ++tp)
        {
            Limiter lim;
            lim.Init();
            LimiterSettings st;
            st.lookahead_ms = la;
            st.ceiling_db   = 0.0f;
            st.true_peak    = TruePeak(tp);
            lim.Set(st);
            lim.Snap();
            auto l = run::Impulse(2400), r = std::vector<float>(2400, 0.0f);
            for(auto& v : l)
                v *= 0.5f;
            Run(lim, l, r);
            int at = -1;
            for(int i = 0; i < 2400; ++i)
                if(l[i] != 0.0f)
                {
                    at = i;
                    break;
                }
            CHECK_MSG(at == lim.Latency() && l[at] == 0.5f, "la %.1f tp %d: impulse at %d (%g), Latency() %d", la, tp, at,
                      at >= 0 ? l[at] : 0.0f, lim.Latency());
            if(tp == 0 && (la == 1.0f || la == 5.0f))
                METRIC("lookahead %.0f ms: impulse out at sample %d = Latency() %d, gain exactly %.1f", la, at, lim.Latency(),
                       l[at] / 0.5f);
        }
    // a mix at -3 dBFS peak against a 0 dB ceiling, TRUE PEAK 4x: bit-exact delayed copy
    auto       c = Corpus()[1];
    const auto pk = std::max(measure::Peak(c.l), measure::Peak(c.r));
    Limiter    lim;
    lim.Init();
    LimiterSettings st;
    st.ceiling_db = 0.0f;
    st.true_peak  = TruePeak::k4x;
    lim.Set(st);
    lim.Snap();
    for(auto* ch : {&c.l, &c.r})
        for(auto& v : *ch)
            v = float(v * 0.7071 / pk);
    auto l = c.l, r = c.r;
    Run(lim, l, r);
    double err = 0;
    for(size_t i = lim.Latency(); i < l.size(); ++i)
        err = std::max({err, std::fabs(double(l[i]) - c.l[i - lim.Latency()]), std::fabs(double(r[i]) - c.r[i - lim.Latency()])});
    METRIC("below the ceiling (mix at -3 dBFS, TP 4x): largest difference from the delayed input %g", err);
    CHECK(err == 0.0);
}

TEST(limiter_hits_the_target_exactly)
{
    // One impulse 12 dB over a 0 dB ceiling comes out at the ceiling, not below it,
    // and a steady 300 Hz sine settles with its peaks at the ceiling.
    double worst = 0;
    for(float la : {1.0f, 5.0f})
    {
        Limiter lim;
        lim.Init();
        LimiterSettings st;
        st.lookahead_ms = la;
        st.ceiling_db   = 0.0f;
        st.auto_release = false;
        lim.Set(st);
        lim.Snap();
        auto l = run::Impulse(4800), r = std::vector<float>(4800, 0.0f);
        l[0]   = 0.0f;
        l[100] = 3.98f;
        Run(lim, l, r);
        const double e = Db(measure::Peak(l));
        worst          = std::max(worst, std::fabs(e));
        CHECK_MSG(std::fabs(e) < 1e-4, "la %.0f: impulse peak %+.6f dB", la, e);
    }
    Limiter lim;
    lim.Init();
    LimiterSettings st;
    st.lookahead_ms = 5.0f;
    st.ceiling_db   = -6.0f;
    st.release_ms   = 1000.0f;
    st.auto_release = false;
    lim.Set(st);
    lim.Snap();
    auto l = measure::Sine(300, 1.0, 96000), r = l;
    Run(lim, l, r);
    const double sine = Db(measure::Peak(l, 72000)) + 6.0;
    METRIC("impulse 12 dB over: output peak at the ceiling to %.6f dB; 300 Hz sine 6 dB over: peaks %+.4f dB re ceiling",
           worst, sine);
    CHECK(sine <= 1e-5 && sine > -0.05);
}

TEST(limiter_release_time_constants)
{
    // Fixed release: after 0.5 s 6 dB over, the gain recovers as a one-pole with the set
    // time constant (measured on the output / delayed input, from 30% to 90% of the way).
    double worst = 0;
    for(float rel : {10.0f, 100.0f, 1000.0f})
        for(float la : {1.0f, 5.0f})
        {
            Limiter lim;
            lim.Init();
            LimiterSettings st;
            st.lookahead_ms = la;
            st.ceiling_db   = 0.0f;
            st.release_ms   = rel;
            st.auto_release = false;
            lim.Set(st);
            lim.Snap();
            const int          n = 24000 + int(rel * 48 * 8);
            std::vector<float> l(n), r(n, 0.0f);
            for(int i = 0; i < n; ++i)
                l[i] = i < 24000 ? 2.0f : 0.01f;
            const auto in = l;
            Run(lim, l, r);
            std::vector<double> g(n, 0.0);
            for(int i = lim.Latency(); i < n; ++i)
                g[i] = l[i] / in[i - lim.Latency()];
            const size_t start = 24000 + lim.Latency();
            const double t30 = TimeTo(g, start, 0.5 + 0.5 * 0.3), t90 = TimeTo(g, start, 0.5 + 0.5 * 0.9);
            const double tau = (t90 - t30) / std::log(0.7 / 0.1) * 1000.0;
            const double e   = std::fabs(tau / rel - 1.0);
            worst            = std::max(worst, e);
            CHECK_MSG(e < 0.1, "release %.0f la %.0f: tau %.2f ms", rel, la, tau);
        }
    METRIC("fixed release 10 / 100 / 1000 ms (lookahead 1 and 5 ms): time constants within %.2f%%", worst * 100);
}

TEST(limiter_auto_release_follows_programme)
{
    // AUTO (fast release 50 ms): after a 30 ms burst 12 dB over, the gain is back within
    // 1 dB quickly; after 3 s of the same, it comes back slowly.
    double t_short = 0, t_long = 0;
    for(int sustained = 0; sustained < 2; ++sustained)
    {
        Limiter lim;
        lim.Init();
        LimiterSettings st;
        st.ceiling_db   = 0.0f;
        st.release_ms   = 50.0f;
        st.auto_release = true;
        lim.Set(st);
        lim.Snap();
        const int          burst = sustained ? 144000 : 1440, n = burst + 6 * 48000;
        std::vector<float> l(n), r(n, 0.0f);
        for(int i = 0; i < n; ++i)
            l[i] = float((i < burst ? 4.0 : 0.01) * std::sin(2 * kPiT * 300 * i / 48000.0));
        const auto in = l;
        Run(lim, l, r);
        // gain from the envelope: output / input over each 300 Hz cycle's peak
        std::vector<double> g(n, 0.0);
        const int           L = lim.Latency();
        for(int i = L + 160; i < n; i += 160)
        {
            double po = 0, pi = 0;
            for(int k = i - 160; k < i; ++k)
            {
                po = std::max(po, std::fabs(double(l[k])));
                pi = std::max(pi, std::fabs(double(in[k - L])));
            }
            for(int k = i - 160; k < i; ++k)
                g[k] = po / pi;
        }
        const double t = TimeTo(g, burst + L, std::pow(10.0, -1.0 / 20));
        (sustained ? t_long : t_short) = t;
    }
    METRIC("AUTO release (fast 50 ms): back within 1 dB %.0f ms after a 30 ms burst, %.0f ms after 3 s (12 dB over)",
           t_short * 1000, t_long * 1000);
    CHECK(t_short > 0 && t_short < 0.25);
    CHECK(t_long > 4 * t_short);
}

TEST(limiter_moves_are_click_free)
{
    // 300 Hz at -6 dBFS (one period inside the 5 ms hold, release 1 s, so the gain is
    // steady): jumps of every setting while limiting, checked above 6 kHz.
    struct Move
    {
        const char*     name;
        LimiterSettings a, b;
    };
    LimiterSettings base;
    base.lookahead_ms = 5.0f;
    base.release_ms   = 1000.0f;
    base.auto_release = false;
    base.ceiling_db   = -9.0f;
    std::vector<Move> moves;
    auto              mk = [&](const char* name, auto fa, auto fb) {
        LimiterSettings a = base, b = base;
        fa(a);
        fb(b);
        moves.push_back({name, a, b});
    };
    mk("drive 0 -> 12 dB", [](auto&) {}, [](auto& s) { s.drive_db = 12.0f; });
    mk("drive 12 -> 0 dB", [](auto& s) { s.drive_db = 12.0f; }, [](auto&) {});
    mk("ceiling -9 -> -3", [](auto&) {}, [](auto& s) { s.ceiling_db = -3.0f; });
    mk("ceiling -3 -> -12", [](auto& s) { s.ceiling_db = -3.0f; }, [](auto& s) { s.ceiling_db = -12.0f; });
    mk("release 1000 -> 300", [](auto&) {}, [](auto& s) { s.release_ms = 300.0f; });
    mk("AUTO off -> on", [](auto&) {}, [](auto& s) { s.auto_release = true; });
    mk("TRUE PEAK off -> 4x", [](auto&) {}, [](auto& s) { s.true_peak = TruePeak::k4x; });
    mk("lookahead 5 -> 2 ms", [](auto&) {}, [](auto& s) { s.lookahead_ms = 2.0f; });
    double worst = -1e9;
    for(const auto& m : moves)
    {
        Limiter lim;
        lim.Init();
        lim.Set(m.a);
        lim.Snap();
        auto l = run::SoftTone(300, 0.5, 96000), r = l;
        Run(lim, l, r, [&](size_t b) {
            if(b == 1000)
                lim.Set(m.b);
        });
        const auto   res = run::ClickResidual(l);
        const double db  = Db(measure::Peak(res, 24000) / 0.5);
        worst            = std::max(worst, db);
        CHECK_MSG(db <= -80.0, "%s: %.1f dB", m.name, db);
        METRIC("  %-22s residual above 6 kHz %.1f dB re tone", m.name, db);
    }
    METRIC("limiter setting moves while limiting: worst %.1f dB (target <= -80)", worst);
}

TEST(limiter_lookahead_change_fades_through)
{
    // The delay changes behind a fade: the output goes quiet for a moment and comes back
    // at the new latency, with the tone otherwise untouched.
    Limiter lim;
    lim.Init();
    LimiterSettings st;
    st.ceiling_db   = 0.0f;
    st.lookahead_ms = 2.0f;
    lim.Set(st);
    lim.Snap();
    const int before = lim.Latency();
    auto      l = run::SoftTone(300, 0.5, 48000), r = l;
    const auto in = l;
    Run(lim, l, r, [&](size_t b) {
        if(b == 500)
        {
            st.lookahead_ms = 5.0f;
            lim.Set(st);
        }
    });
    const int after = lim.Latency();
    // gap: time after the change where the output is under half its normal envelope
    // (envelope = peak over one 300 Hz period, centred, in 16-sample steps)
    int quiet = 0;
    for(int i = 24000; i < 48000 - 80; i += 16)
    {
        double e = 0;
        for(int k = i - 80; k < i + 80; ++k)
            e = std::max(e, std::fabs(double(l[k])));
        quiet += e < 0.25 ? 16 : 0;
    }
    double err = 0;
    for(int i = 40000; i < 48000; ++i)
        err = std::max(err, std::fabs(double(l[i]) - in[i - after]));
    const double db = Db(measure::Peak(run::ClickResidual(l), 24000) / 0.5);
    METRIC("lookahead 2 -> 5 ms: latency %d -> %d samples, output quiet for %.1f ms, residual above 6 kHz %.1f dB, "
           "then exact (%g)",
           before, after, quiet / 48.0, db, err);
    CHECK(after == 5 * 48 + limiter::kG && before == 2 * 48 + limiter::kG);
    CHECK(db <= -80.0);
    CHECK(err == 0.0);
    CHECK(quiet / 48.0 < 25.0);
}

TEST(limiter_makeup_puts_the_ceiling_at_0_dbfs)
{
    // MAKEUP (what Pollen runs): the output is the plain limiter's times 1 / ceiling, so
    // peaks land on 0 dBFS whatever the ceiling, with the same gain reduction; CEILING
    // moves stay click-free with the makeup following them.
    double worst_rel = 0, worst_peak = 0;
    for(float ceil : {-12.0f, -6.0f, -0.3f, 0.0f})
        for(TruePeak tp : {TruePeak::kOff, TruePeak::k4x})
        {
            LimiterSettings st;
            st.ceiling_db = ceil;
            st.drive_db   = 9.0f;
            st.true_peak  = tp;
            Limiter a, b;
            a.Init();
            b.Init();
            a.Set(st);
            a.Snap();
            st.makeup = true;
            b.Set(st);
            b.Snap();
            auto la = run::SoftTone(200, 0.6, 48000), ra = run::SoftTone(330, 0.5, 48000);
            auto lb = la, rb = ra;
            Run(a, la, ra, [](size_t) {});
            Run(b, lb, rb, [](size_t) {});
            const double inv = 1.0 / std::pow(10.0, ceil / 20.0);
            for(size_t i = 0; i < la.size(); ++i)
            {
                worst_rel  = std::max(worst_rel, std::fabs(lb[i] - la[i] * inv));
                worst_peak = std::max(worst_peak, double(std::fmax(std::fabs(lb[i]), std::fabs(rb[i]))));
            }
        }
    METRIC("MAKEUP: largest difference from plain x 1/ceiling %.2g; peak %.6f (0 dBFS = 1)", worst_rel, worst_peak);
    CHECK(worst_rel < 1e-6);
    CHECK(worst_peak <= 1.0 && worst_peak > 0.999);

    double worst = -1e9;
    for(auto [from, to] : {std::pair{-9.0f, -3.0f}, std::pair{-3.0f, -12.0f}, std::pair{-12.0f, 0.0f}})
    {
        LimiterSettings s;
        s.lookahead_ms = 5.0f;
        s.release_ms   = 1000.0f;
        s.auto_release = false;
        s.makeup       = true;
        s.ceiling_db   = from;
        Limiter lim;
        lim.Init();
        lim.Set(s);
        lim.Snap();
        s.ceiling_db = to;
        auto l = run::SoftTone(300, 0.5, 96000), r = l;
        Run(lim, l, r, [&](size_t blk) {
            if(blk == 1000)
                lim.Set(s);
        });
        const double db = Db(measure::Peak(run::ClickResidual(l), 24000) / 1.0); // re the 0 dBFS output
        worst           = std::max(worst, db);
        METRIC("  MAKEUP, ceiling %+.0f -> %+.0f dB: residual above 6 kHz %.1f dB re 0 dBFS", from, to, db);
    }
    CHECK(worst <= -80.0);
}
