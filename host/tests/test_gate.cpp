// Input gate (fix list F3): the chain's gain must not lift the input's noise floor.
#include <random>
#include <vector>
#include "core/engine_map.h"
#include "dsp/engine.h"
#include "dsp/master/gate.h"
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen;
using namespace pollen::dsp;
using measure::Db;

namespace
{
std::vector<float> Noise(double db, int n, unsigned seed)
{
    std::mt19937                    rng(seed);
    std::normal_distribution<float> nd(0.0f, 1.0f);
    const float                     a = DbToGain(float(db));
    std::vector<float>              x(static_cast<size_t>(n));
    for(float& v : x)
        v = a * nd(rng);
    return x;
}

// Gate in place, keyed from a copy of the input (as the engine does with trim at 0 dB).
void RunGate(Gate& g, std::vector<float>& l, std::vector<float>& r)
{
    const std::vector<float> kl = l, kr = r;
    for(size_t i = 0; i < l.size(); i += 48)
    {
        const int n = int(std::min<size_t>(48, l.size() - i));
        g.Process(&kl[i], &kr[i], &l[i], &r[i], n);
    }
}

double Rms(const std::vector<float>& x, size_t from)
{
    double p = 0;
    for(size_t i = from; i < x.size(); ++i)
        p += double(x[i]) * x[i];
    return std::sqrt(p / double(x.size() - from));
}

// The engine at every block on and every gain knob full, -90 dBFS noise in.
double EngineFloorDb(bool gate_on)
{
    core::ParamSet ps;
    ps.Defaults();
    for(core::ParamId id : {core::ParamId::kEqOn, core::ParamId::kCompOn, core::ParamId::kSatOn, core::ParamId::kLimOn})
        ps.Set(id, 1);
    if(!gate_on)
        ps.Set(core::ParamId::kGate, core::Def(core::ParamId::kGate).min);
    core::KnobInputs k;
    k[core::kMiniL] = k[core::kK6] = k[core::kK7] = k[core::kMiniR] = 1.0f;
    k[core::kK5] = 1.0f; // HIGH +12 dB
    static Engine e;
    e.Init();
    e.Set(core::ToEngine(ps, k));
    e.Snap();
    e.Reset();
    const int                n = 48000 * 3;
    const std::vector<float> l = Noise(-90, n, 1), r = Noise(-90, n, 2);
    std::vector<float>       ol(static_cast<size_t>(n)), orr(static_cast<size_t>(n));
    for(int i = 0; i < n; i += 48)
    {
        const float* in[2]  = {&l[size_t(i)], &r[size_t(i)]};
        float*       out[2] = {&ol[size_t(i)], &orr[size_t(i)]};
        EngineMeters m;
        e.Process(in, out, 48, m);
    }
    return Db(Rms(ol, 48000));
}
} // namespace

TEST(gate_silences_the_floor_the_knobs_would_lift)
{
    const double open = EngineFloorDb(false), gated = EngineFloorDb(true);
    METRIC("gate: -90 dBFS noise, every block on, every knob full: %.1f dBFS out ungated, %s gated", open,
           gated < -1000.0 ? "exactly 0" : "not silent");
    CHECK(open > -30.0);   // the problem: the floor is lifted to an audible level
    CHECK(gated < -140.0); // the fix: silence
}

TEST(gate_passes_signal_above_threshold_exactly)
{
    Gate g;
    g.Init(48000.0f);
    g.Set({true, -70.0f});
    g.Reset();
    std::vector<float> l = run::SoftTone(200, DbToGain(-40.0f), 48000), r = l;
    const std::vector<float> ref = l;
    RunGate(g, l, r);
    double worst = 0;
    for(size_t i = 4800; i < l.size(); ++i)
        worst = std::fmax(worst, std::fabs(double(l[i]) - ref[i]));
    METRIC("gate: open on a -40 dBFS tone, largest difference after 100 ms %.3g", worst);
    CHECK(worst == 0.0);
}

TEST(gate_hysteresis_and_hold)
{
    Gate g;
    g.Init(48000.0f);
    g.Set({true, -70.0f});
    g.Reset();
    // -72 dBFS: under the threshold but over the 4 dB hysteresis. It doesn't open the gate
    // from closed, and it keeps it open once a louder signal has.
    std::vector<float> l = run::SoftTone(200, DbToGain(-72.0f), 24000), r = l;
    RunGate(g, l, r);
    const bool opened_by_quiet = g.Open();
    std::vector<float> loud = run::SoftTone(200, DbToGain(-60.0f), 4800), lr = loud;
    RunGate(g, loud, lr);
    std::vector<float> l2(48000), r2;
    for(size_t i = 0; i < l2.size(); ++i)
        l2[i] = float(DbToGain(-72.0f) * std::sin(2 * kPiD * 200 * double(i + 4800) / 48000));
    r2 = l2;
    RunGate(g, l2, r2);
    const bool held = g.Open();
    // Under the hysteresis: closed 150 ms later, then silent.
    std::vector<float> l3(48000), r3;
    for(size_t i = 0; i < l3.size(); ++i)
        l3[i] = float(DbToGain(-80.0f) * std::sin(2 * kPiD * 200 * double(i) / 48000));
    r3 = l3;
    RunGate(g, l3, r3);
    METRIC("gate: -72 dBFS opens it %s, keeps it open %s; -80 dBFS after 1 s: %.1f dBFS", opened_by_quiet ? "yes" : "no",
           held ? "yes" : "no", Db(Rms(l3, 24000)));
    CHECK(!opened_by_quiet && held && !g.Open());
    CHECK(Db(Rms(l3, 24000)) < -140.0); // 66 dB under the tone, 0.35 s after the hold
}

TEST(gate_opens_and_closes_without_clicks)
{
    // A 200 Hz tone fading from -40 to -100 dBFS over 3 s and back: the gate closes and
    // opens on it. The residual above 6 kHz, against the same signal ungated.
    const int          n = 48000 * 6;
    std::vector<float> x(static_cast<size_t>(n));
    for(int i = 0; i < n; ++i)
    {
        const double t  = double(i) / 48000;
        const double db = t < 3 ? -40 - 20 * t : -100 + 20 * (t - 3);
        x[size_t(i)]    = float(DbToGain(float(db)) * std::sin(2 * kPiD * 200 * t));
    }
    Gate g;
    g.Init(48000.0f);
    g.Set({true, -70.0f});
    g.Reset();
    std::vector<float> l = x, r = x;
    RunGate(g, l, r);
    const double gated = measure::Peak(run::ClickResidual(l), 4800), plain = measure::Peak(run::ClickResidual(x), 4800);
    METRIC("gate: closing and opening on a fade, residual above 6 kHz %.1f dBFS (ungated %.1f)", Db(gated), Db(plain));
    CHECK(Db(gated) < -110.0);
}

TEST(gate_off_and_on_are_click_free)
{
    // Switching the gate off and on with a -50 dBFS tone playing changes nothing.
    Gate g;
    g.Init(48000.0f);
    g.Set({true, -70.0f});
    g.Reset();
    std::vector<float>       l = run::SoftTone(200, DbToGain(-50.0f), 48000 * 2), r = l;
    const std::vector<float> ref = l, kl = l, kr = r;
    for(size_t i = 0; i < l.size(); i += 48)
    {
        if(i == 48000 / 2 || i == 48000 * 3 / 2)
            g.Set({false, -70.0f});
        if(i == 48000)
            g.Set({true, -70.0f});
        g.Process(&kl[i], &kr[i], &l[i], &r[i], 48);
    }
    double worst = 0;
    for(size_t i = 4800; i < l.size(); ++i)
        worst = std::fmax(worst, std::fabs(double(l[i]) - ref[i]));
    METRIC("gate: OFF / ON with a tone over the threshold, largest difference %.3g", worst);
    CHECK(worst == 0.0);
}

TEST(gate_defaults_on_at_minus_70)
{
    core::ParamSet ps;
    ps.Defaults();
    const EngineParams e = core::ToEngine(ps);
    CHECK(e.gate.on && e.gate.threshold_db == -70.0f);
    ps.Set(core::ParamId::kGate, core::Def(core::ParamId::kGate).min);
    CHECK(!core::ToEngine(ps).gate.on);
}
