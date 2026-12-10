// The engine: the whole chain, its latency, and bypass.
#include "dsp/engine.h"
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen;
using measure::Db;

namespace
{
constexpr int kBlock = 48;

// Runs the engine over a stereo signal in 48-sample blocks; on_block may change settings.
template <class F>
void Run(Engine& e, std::vector<float>& l, std::vector<float>& r, F on_block, EngineMeters* last = nullptr)
{
    std::vector<float> ol(l.size()), orr(r.size());
    EngineMeters       m;
    for(size_t i = 0; i < l.size(); i += kBlock)
    {
        on_block(int(i / kBlock));
        const int    n      = int(std::min<size_t>(kBlock, l.size() - i));
        const float* in[2]  = {&l[i], &r[i]};
        float*       out[2] = {&ol[i], &orr[i]};
        e.Process(in, out, n, m);
    }
    l = ol;
    r = orr;
    if(last)
        *last = m;
}
void Run(Engine& e, std::vector<float>& l, std::vector<float>& r)
{
    Run(e, l, r, [](int) {});
}

// Working settings: every block doing something.
EngineParams Busy()
{
    EngineParams p;
    p.eq.bell_db = 4;
    p.eq.bell_hz      = 900;
    for(auto& b : p.comp.band)
    {
        b.comp.threshold_db = -24;
        b.comp.ratio        = 3;
    }
    p.comp.band[0].character = dsp::CompCharacter::kOpto;
    p.comp.band[1].character = dsp::CompCharacter::kFet;
    p.sat.drive_db           = 12;
    p.limiter.drive_db       = 6;
    p.limiter.ceiling_db     = -1;
    return p;
}

// Neutral settings: nothing above any threshold for a quiet signal.
EngineParams Neutral()
{
    EngineParams p;
    for(auto& b : p.comp.band)
        b.comp.threshold_db = 0;
    p.sat.mix = 0;
    return p;
}

std::vector<float> Noise(int n, double amp, unsigned seed)
{
    std::vector<float> x(n);
    unsigned           s = seed;
    for(float& v : x)
    {
        s = s * 1664525u + 1013904223u;
        v = float(amp * (double(s >> 8) / double(1u << 24) * 2.0 - 1.0));
    }
    return x;
}

// Lag (0..max) at which y best matches x.
int BestLag(const std::vector<float>& x, const std::vector<float>& y, int max)
{
    int    best = 0;
    double top  = -1e300;
    for(int lag = 0; lag <= max; ++lag)
    {
        double c = 0;
        for(size_t i = 4800; i + lag < y.size(); ++i)
            c += double(x[i]) * y[i + lag];
        if(c > top)
        {
            top  = c;
            best = lag;
        }
    }
    return best;
}

// Largest |y[i] - x[i - d]| over [from, end).
double NullAgainst(const std::vector<float>& x, const std::vector<float>& y, int d, size_t from)
{
    double worst = 0;
    for(size_t i = from; i < y.size(); ++i)
        worst = std::fmax(worst, std::fabs(double(y[i]) - (i >= size_t(d) ? x[i - d] : 0.0)));
    return worst;
}
} // namespace

TEST(engine_latency_matches_measured_delay)
{
    // Saturator and limiter are the delays; EQ and the compressor add phase only. With
    // those two bypassed, an impulse comes out at exactly Latency(); with everything
    // running, noise lines up best at Latency() too.
    for(float la : {1.0f, 2.0f, 3.3f, 5.0f})
    {
        Engine e;
        e.Init();
        EngineParams p = Neutral();
        p.sat.mix              = 1;
        p.limiter.lookahead_ms = la;
        p.eq_bypass = p.comp_bypass = true;
        e.Set(p);
        e.Snap();
        std::vector<float> l = run::Impulse(4096), r = l;
        for(float& v : l)
            v *= 0.01f;
        r = l;
        Run(e, l, r);
        int at = 0;
        for(int i = 0; i < int(l.size()); ++i)
            if(std::fabs(l[i]) > std::fabs(l[at]))
                at = i;

        Engine e2;
        e2.Init();
        p.eq_bypass = p.comp_bypass = false;
        p.eq.bell_db           = 3;
        e2.Set(p);
        e2.Snap();
        const std::vector<float> x = Noise(48000, 0.05, 7);
        std::vector<float>       nl = x, nr = x;
        Run(e2, nl, nr);
        const int lag = BestLag(x, nl, 400);
        METRIC("lookahead %.1f ms: Latency() %d, impulse peak at %d (%.4f), noise best aligned at %d", la, e.Latency(), at,
               l[at] / 0.01, lag);
        CHECK(at == e.Latency());
        CHECK(lag == e.Latency());
    }
}

TEST(engine_bypass_nulls_against_the_latency_matched_input)
{
    // ROADMAP: below -90 dB. Busy settings, loud noise: the processed path is nothing
    // like the input, bypass is the input exactly.
    double worst = 0;
    for(float la : {1.0f, 5.0f})
    {
        Engine e;
        e.Init();
        EngineParams p         = Busy();
        p.limiter.lookahead_ms = la;
        p.bypass               = true;
        e.Set(p);
        e.Snap();
        const std::vector<float> xl = Noise(48000, 0.7, 1), xr = Noise(48000, 0.7, 2);
        std::vector<float>       l = xl, r = xr;
        Run(e, l, r);
        const double d = std::fmax(NullAgainst(xl, l, e.Latency(), 0), NullAgainst(xr, r, e.Latency(), 0));
        METRIC("lookahead %.0f ms: bypass vs input delayed %d samples: %s", la, e.Latency(),
               d == 0 ? "identical" : "differs");
        worst = std::fmax(worst, d);
    }
    {
        // Every block bypassed on its own: also the input exactly (TRIM 0 dB).
        Engine e;
        e.Init();
        EngineParams p = Busy();
        p.eq_bypass = p.comp_bypass = p.sat_bypass = p.limiter_bypass = true;
        e.Set(p);
        e.Snap();
        const std::vector<float> xl = Noise(48000, 0.7, 3), xr = Noise(48000, 0.7, 4);
        std::vector<float>       l = xl, r = xr;
        Run(e, l, r);
        const double d = std::fmax(NullAgainst(xl, l, e.Latency(), 0), NullAgainst(xr, r, e.Latency(), 0));
        METRIC("all four blocks bypassed vs input delayed %d samples: %s", e.Latency(), d == 0 ? "identical" : "differs");
        worst = std::fmax(worst, d);
    }
    if(worst == 0)
        METRIC("worst bypass null: exact (difference 0)");
    else
        METRIC("worst bypass null = %.1f dB", Db(worst));
    CHECK(Db(worst) < -90.0);
}

TEST(engine_bypass_switches_are_click_free)
{
    // A 300 Hz tone through busy settings; each switch at 200 ms, against the same run
    // without it: no residual above 6 kHz beyond the larger of the steady one and -80 dB.
    struct Move
    {
        const char* name;
        void (*change)(EngineParams&);
    };
    const Move moves[] = {
        {"BYPASS on", [](EngineParams& p) { p.bypass = true; }},
        {"EQ bypass", [](EngineParams& p) { p.eq_bypass = true; }},
        {"COMP bypass", [](EngineParams& p) { p.comp_bypass = true; }},
        {"SAT bypass", [](EngineParams& p) { p.sat_bypass = true; }},
        {"LIMIT bypass", [](EngineParams& p) { p.limiter_bypass = true; }},
        {"TRIM 0 -> +6 dB", [](EngineParams& p) { p.trim_db = 6; }},
        {"OUTPUT 0 -> -20 dB", [](EngineParams& p) { p.out_db = -20; }},
        {"OUTPUT 0 -> OFF", [](EngineParams& p) { p.out_db = -60; }},
    };
    auto start = [] {
        EngineParams p = Busy();
        p.sat.drive_db = 3; // so the curve's own harmonics stay under the click test
        return p;
    };
    double worst = -300;
    for(const Move& mv : moves)
    {
        double res[2];
        for(int moved = 0; moved < 2; ++moved)
        {
            Engine e;
            e.Init();
            EngineParams p = start();
            e.Set(p);
            e.Snap();
            std::vector<float> l = run::SoftTone(300, 0.3, 48000), r = run::SoftTone(300, 0.25, 48000);
            Run(e, l, r, [&](int block) {
                if(block == 200 && moved)
                {
                    mv.change(p);
                    e.Set(p);
                }
            });
            res[moved] = Db(measure::Peak(run::ClickResidual(l), 4800) / 0.3);
        }
        METRIC("%-18s residual %6.1f dB (still %6.1f)", mv.name, res[1], res[0]);
        worst = std::fmax(worst, res[1] - std::fmax(res[0], -80.0));
        CHECK_MSG(res[1] < std::fmax(res[0], -80.0) + 0.5, "%s: %.1f dB", mv.name, res[1]);
    }
    METRIC("worst switch residual over max(steady, -80 dB) = %+.1f dB", worst);
}

TEST(engine_lookahead_change_moves_bypass_with_it)
{
    // With BYPASS on, LOOKAHEAD 1 -> 5 ms: the dry path fades through the change and
    // then nulls at the new latency.
    Engine e;
    e.Init();
    EngineParams p         = Busy();
    p.bypass               = true;
    p.limiter.lookahead_ms = 1;
    e.Set(p);
    e.Snap();
    const int                before = e.Latency();
    const std::vector<float> x      = run::SoftTone(300, 0.3, 48000);
    std::vector<float>       l = x, r = x;
    Run(e, l, r, [&](int block) {
        if(block == 300)
        {
            p.limiter.lookahead_ms = 5;
            e.Set(p);
        }
    });
    const int    after = e.Latency();
    const double d     = NullAgainst(x, l, after, 300 * kBlock + 4800);
    // how long the output stays under half the tone's level around the change
    int quiet = 0;
    for(size_t i = 300 * kBlock; i < 300 * kBlock + 9600; i += 80) // one 300 Hz period: 160 samples
    {
        const double pk = measure::Peak(std::vector<float>(l.begin() + i, l.begin() + i + 160));
        quiet += pk < 0.15 ? 80 : 0;
    }
    const double res = Db(measure::Peak(run::ClickResidual(l), 4800) / 0.3);
    METRIC("Latency %d -> %d: under half level for %.1f ms, residual above 6 kHz %.1f dB, then null %s", before, after,
           quiet / 48.0, res, d == 0 ? "exact" : "not exact");
    CHECK(before != after && d == 0);
    CHECK(quiet < 48 * 30);
    CHECK(res < -80);
}

TEST(engine_meters_and_trim)
{
    Engine e;
    e.Init();
    EngineParams p = Neutral();
    p.trim_db      = 6;
    e.Set(p);
    e.Snap();
    std::vector<float> l = measure::Sine(1000, 0.1, 24000), r = measure::Sine(1000, 0.05, 24000);
    EngineMeters       m;
    Run(e, l, r, [](int) {}, &m);
    const double gain = Db(measure::Peak(l, 12000) / 0.1);
    METRIC("TRIM +6 dB: %+.3f dB through the neutral chain; meters in %.3f / %.3f, after trim %.3f / %.3f, out %.3f / %.3f",
           gain, m.in_peak[0], m.in_peak[1], m.trim_peak[0], m.trim_peak[1], m.out_peak[0], m.out_peak[1]);
    CHECK(std::fabs(gain - 6.02) < 0.1);
    CHECK(std::fabs(m.in_peak[0] - 0.1) < 1e-3 && std::fabs(m.in_peak[1] - 0.05) < 1e-3);
    CHECK(std::fabs(m.trim_peak[0] - 0.2) < 1e-3 && std::fabs(m.trim_peak[1] - 0.1) < 1e-3);
    CHECK(std::fabs(m.out_peak[0] - 0.2) < 0.01);

    Engine e2;
    e2.Init();
    EngineParams busy      = Busy();
    busy.limiter.drive_db  = 15;
    e2.Set(busy);
    e2.Snap();
    l = measure::Sine(1000, 0.7, 24000);
    r = l;
    Run(e2, l, r, [](int) {}, &m);
    METRIC("busy, 1 kHz at -3 dBFS: band GR %.1f / %.1f / %.1f dB, limiter GR %.1f dB, out peak %.3f (ceiling 0.891)",
           m.band_gr_db[0], m.band_gr_db[1], m.band_gr_db[2], m.limiter_gr_db, m.out_peak[0]);
    CHECK(m.band_gr_db[1] > 3 && m.limiter_gr_db > 0.5);
    CHECK(m.out_peak[0] <= 0.8913 + 1e-4);
}

TEST(engine_output_cuts_after_the_limiter)
{
    // OUTPUT (mini R) is a cut after the limiter: -20 dB is -20 dB, -60 dB (OFF) is
    // silence, the ceiling holds at every setting, and BYPASS is the input as it was.
    const std::vector<float> x = measure::Sine(1000, 0.7, 24000);
    auto out = [&](float db, bool bypass, bool busy) {
        Engine e;
        e.Init();
        EngineParams p = busy ? Busy() : Neutral();
        p.out_db       = db;
        p.bypass       = bypass;
        e.Set(p);
        e.Snap();
        std::vector<float> l = x, r = x;
        Run(e, l, r);
        return measure::Peak(l, 12000);
    };
    const double unity = out(0, false, false), cut = Db(out(-20, false, false) / unity);
    const double off = out(-60, false, false), busy0 = out(0, false, true), busy20 = out(-20, false, true);
    const double byp0 = out(0, true, false), byp60 = out(-60, true, false);
    METRIC("OUTPUT -20 dB: %+.3f dB; OFF: peak %g; busy peak %.4f at 0 dB, %.4f at -20 dB (ceiling 0.8913)", cut,
           off, busy0, busy20);
    METRIC("BYPASS: peak %.4f with OUTPUT 0 dB, %.4f with OUTPUT OFF (input 0.7)", byp0, byp60);
    CHECK(std::fabs(cut + 20.0) < 0.01);
    CHECK(off == 0.0);
    CHECK(busy0 <= 0.8913 + 1e-4 && busy20 <= busy0 * 0.1 + 1e-4);
    CHECK(byp0 == byp60 && std::fabs(byp0 - 0.7) < 1e-3);

    // at 0 dB the stage does nothing at all: bit-identical to an engine never told about it
    Engine a, b;
    a.Init();
    b.Init();
    EngineParams p = Busy();
    a.Set(p);
    a.Snap();
    p.out_db = -20; // b goes down and back
    b.Set(p);
    b.Snap();
    std::vector<float> la = x, ra = x, lb = x, rb = x;
    Run(b, lb, rb, [&](int block) {
        if(block == 10)
        {
            p.out_db = 0;
            b.Set(p);
        }
    });
    p.out_db = 0;
    Run(a, la, ra, [&](int block) {
        if(block == 10)
            a.Set(p); // the same Set call, so only OUTPUT's glide differs
    });
    // after the glide b runs the same samples as a: compare a fresh stretch through both
    std::vector<float> l2 = x, r2 = x, l3 = x, r3 = x;
    Run(a, l2, r2);
    Run(b, l3, r3);
    CHECK(l2 == l3 && r2 == r3);
}

namespace
{
uint32_t fake_cycles = 0;
uint32_t FakeClock() { return fake_cycles += 7; }
} // namespace

TEST(engine_times_each_stage_with_a_clock)
{
    // The DEBUG page's per-stage figures: with a clock, every stage gets a share; the five
    // laps add up to the clock's whole run over the call; without one, all are 0.
    static pollen::Engine e;
    e.Init();
    float z[96] = {};
    float ol[96], orr[96];
    const float* in[2]  = {z, z};
    float*       out[2] = {ol, orr};
    pollen::EngineMeters m;
    e.Process(in, out, 48, m);
    uint32_t none = 0;
    for(uint32_t c : m.stage_cycles)
        none += c;
    e.SetClock(&FakeClock);
    e.Process(in, out, 96, m); // two chunks of 48
    uint32_t sum = 0;
    bool     each = true;
    for(uint32_t c : m.stage_cycles)
    {
        sum += c;
        each = each && c > 0;
    }
    METRIC("engine stage timing: no clock %u cycles; with a fake clock (7 a read) %u over 2 chunks, every stage %s",
           none, sum, each ? "counted" : "missing");
    CHECK(none == 0 && each && sum == 2u * 5u * 7u);
}
