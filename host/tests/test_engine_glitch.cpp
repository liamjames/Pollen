// The glitch in the engine (M6 step 6): before the EQ, its block bypass, the grid and
// FREEZE's edges across calls, the chain under the ceiling, and the GLITCH parameters'
// mapping (core::ToGlitch).
#include <vector>
#include "core/engine_map.h"
#include "dsp/engine.h"
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen;
using measure::Db;
namespace glt = pollen::dsp::glitch;

namespace
{
constexpr uint32_t kRing = 1u << 18; // 5.5 s: plenty for a test

// A drum-ish loop at 120 BPM: a decaying noise hit on each beat, a lighter one on the
// off-beats, a 55 Hz bass under it.
std::vector<float> Loop(int n, double amp, unsigned seed)
{
    std::vector<float> x(n);
    unsigned           s = seed;
    for(int i = 0; i < n; ++i)
    {
        s               = s * 1664525u + 1013904223u;
        const double nz = double(s >> 8) / double(1u << 24) * 2.0 - 1.0;
        const int    ph = i % 24000, hp = i % 12000;
        const double hit = std::exp(-ph / 1500.0) + 0.5 * std::exp(-hp / 600.0) * (ph >= 12000);
        x[i] = float(amp * (0.6 * nz * hit + 0.4 * std::sin(2.0 * 3.14159265358979 * 55.0 * i / 48000.0)));
    }
    return x;
}

struct Rig
{
    Engine             e;
    std::vector<float> buf = std::vector<float>(2 * kRing);
    bool               glitch;
    explicit Rig(bool with_glitch, const EngineParams& p) : glitch(with_glitch)
    {
        e.Init();
        if(glitch)
            e.InitGlitch(buf.data(), kRing, 2026u);
        e.Set(p);
        e.Snap();
    }
};

// Runs in blocks of `block` on a steady 120 BPM grid from sample 0; presses and releases
// (absolute samples) go to the call they fall in. on_block(index, first sample) may change
// settings.
template <class F>
void Run(Engine& e, std::vector<float>& l, std::vector<float>& r, int block, const std::vector<int>& presses,
         const std::vector<int>& releases, F on_block, EngineMeters* last = nullptr)
{
    std::vector<float> ol(l.size()), orr(r.size());
    EngineMeters       m;
    for(size_t i = 0; i < l.size(); i += size_t(block))
    {
        const int n = int(std::min<size_t>(size_t(block), l.size() - i));
        on_block(int(i / size_t(block)), int(i));
        glt::GateIn g;
        for(int p : presses)
            if(p >= int(i) && p < int(i) + n)
                g.press = p - int(i);
        for(int p : releases)
            if(p >= int(i) && p < int(i) + n)
                g.release = p - int(i);
        glt::GridIn grid;
        grid.beat = double(i) / 24000.0;
        grid.spb  = 24000.0;
        grid.bar  = 4;
        e.SetTiming(grid, g);
        const float* in[2]  = {&l[i], &r[i]};
        float*       out[2] = {&ol[i], &orr[i]};
        e.Process(in, out, n, m);
        if(last)
            last[i / size_t(block)] = m;
    }
    l = ol;
    r = orr;
}
template <class F>
void Run(Engine& e, std::vector<float>& l, std::vector<float>& r, const std::vector<int>& presses, F on_block)
{
    Run(e, l, r, 48, presses, {}, on_block);
}

EngineParams Busy()
{
    EngineParams p;
    p.eq.bell_db = 4;
    p.eq.bell_hz = 900;
    for(auto& b : p.comp.band)
    {
        b.comp.threshold_db = -24;
        b.comp.ratio        = 3;
    }
    p.sat.drive_db       = 12;
    p.limiter.drive_db   = 6;
    p.limiter.ceiling_db = -1;
    p.limiter.makeup     = true;
    return p;
}
} // namespace

TEST(engine_glitch_idle_is_bit_identical)
{
    // CHANCE 0 and no FREEZE: the glitch only records, so the chain's output is the same,
    // bit for bit, as an engine without one; and it costs no latency.
    const EngineParams p = Busy();
    std::vector<float> l[2], r[2];
    for(int with = 0; with < 2; ++with)
    {
        Rig rig(with == 1, p);
        l[with] = Loop(96000, 0.5, 1);
        r[with] = Loop(96000, 0.45, 2);
        Run(rig.e, l[with], r[with], {}, [](int, int) {});
    }
    size_t diff = 0;
    for(size_t i = 0; i < l[0].size(); ++i)
        diff += (l[0][i] != l[1][i]) + (r[0][i] != r[1][i]);
    METRIC("engine glitch idle: %zu samples differ from the engine without it (2 s, busy settings)", diff);
    CHECK(diff == 0);
}

TEST(engine_glitch_grid_and_edges_survive_any_call_size)
{
    // The engine splits calls into chunks of 64 and moves the grid and FREEZE's edges with
    // them: calls of 48, 128 and 200 samples give the same output, sample for sample.
    EngineParams p = Busy();
    p.glitch.schedule.trigger  = glt::Trigger::kOneShot;
    p.glitch.schedule.quantise = glt::Quantise::kOff;
    p.glitch.schedule.grid_beats   = 0.125;
    p.glitch.schedule.length_beats = 1.0;
    p.glitch.schedule.chance       = 0.5f;
    p.glitch.type                  = glt::Type::kRoll;
    const std::vector<int> presses = {30000, 48070, 77777};
    std::vector<float>     ref_l;
    size_t                 worst = 0;
    for(int block : {48, 128, 200})
    {
        Rig                rig(true, p);
        std::vector<float> l = Loop(144000, 0.5, 3), r = Loop(144000, 0.5, 4);
        Run(rig.e, l, r, block, presses, {}, [](int, int) {});
        if(ref_l.empty())
            ref_l = l;
        size_t diff = 0;
        for(size_t i = 0; i < l.size(); ++i)
            diff += l[i] != ref_l[i];
        worst = std::max(worst, diff);
        METRIC("engine glitch, calls of %3d samples: %zu samples differ from calls of 48 (%u glitches)", block, diff,
               rig.e.GlitchState().Schedule().Starts());
    }
    CHECK(worst == 0);
}

TEST(engine_glitch_bypass_stops_glitches_click_free)
{
    // A held MOMENT ROLL; at 1.5 s the block goes off: the output crossfades to the
    // chain without the glitch (no click), the held glitch is let go, and presses and
    // CHANCE start nothing while off. Back on, a press plays again.
    EngineParams p = Busy();
    p.sat.drive_db              = 3;
    p.glitch.schedule.grid_beats = 0.25;
    p.glitch.type                = glt::Type::kRepeat;
    p.glitch.schedule.quantise   = glt::Quantise::kOff;
    double                    res[2] = {0.0, 0.0};
    std::vector<EngineMeters> m(4000);
    uint32_t                  starts_off = 0, starts_end = 0;
    bool                      playing_at_off_end = true, playing_after_on = false;
    for(int moved = 0; moved < 2; ++moved)
    {
        Rig                rig(true, p);
        std::vector<float> l = run::SoftTone(300, 0.3, 192000), r = run::SoftTone(300, 0.25, 192000);
        // held from 0.5 s; while off, presses at 2.0 s and CHANCE 100%; back on at 3.0 s, a press at 3.2 s
        EngineParams q = p;
        Run(rig.e, l, r, 48, {24000, 96000, 153600}, {}, [&](int b, int at) {
            if(!moved)
                return;
            if(at == 72000)
            {
                q.glitch_bypass          = true;
                q.glitch.schedule.chance = 1.0f;
                rig.e.Set(q);
            }
            if(at == 144000)
            {
                starts_off         = rig.e.GlitchState().Schedule().Starts();
                playing_at_off_end = rig.e.GlitchState().Playing();
                q                  = p;
                rig.e.Set(q);
            }
            (void)b;
        }, m.data());
        if(moved)
        {
            starts_end       = rig.e.GlitchState().Schedule().Starts();
            playing_after_on = m[3400].glitch_playing; // 3.4 s
            // the switch only: the residual around 1.5 s against the steady run's
            std::vector<float> seg(l.begin() + 60000, l.begin() + 90000);
            res[1] = Db(measure::Peak(run::ClickResidual(seg), 2400) / 0.3);
        }
        else
        {
            std::vector<float> seg(l.begin() + 60000, l.begin() + 90000);
            res[0] = Db(measure::Peak(run::ClickResidual(seg), 2400) / 0.3);
        }
    }
    METRIC("engine glitch bypass: switch residual %.1f dB (glitch playing, no switch: %.1f dB); starts while off %u -> "
           "%u at the end; held glitch %s; a press after it comes back %s",
           res[1], res[0], starts_off, starts_end, playing_at_off_end ? "still playing" : "let go",
           playing_after_on ? "plays" : "does nothing");
    CHECK(res[1] < std::fmax(res[0], -80.0) + 0.5);
    CHECK(starts_off == 1 && !playing_at_off_end);
    CHECK(starts_end == 2 && playing_after_on);
}

TEST(engine_glitch_chain_holds_the_ceiling)
{
    // Glitches lift the level (MIX adds the repeats to the input; PITCH and Hermite
    // overshoot); the mastering chain after them holds the ceiling: no sample over 0 dBFS
    // (CEILING made up to 0 dBFS) for every type and mix mode, IN TRIM +12 dB.
    double worst = -1e9;
    int    glitches = 0;
    for(int type = 0; type < glt::kNumTypes; ++type)
        for(int mix = 0; mix < 3; ++mix)
        {
            EngineParams p = Busy();
            p.trim_db                      = 12;
            p.limiter.true_peak            = dsp::TruePeak::k4x;
            p.glitch.type                  = glt::Type(type);
            p.glitch.mix                   = glt::MixMode(mix);
            p.glitch.variation             = 0.5f;
            p.glitch.crush                 = type == 0 ? 0.5f : 0.0f;
            p.glitch.filter                = type == 1 ? glt::Filter::kHp : glt::Filter::kOff;
            p.glitch.schedule.chance       = 0.7f;
            p.glitch.schedule.length_beats = 1.0;
            p.glitch.schedule.grid_beats   = 0.125;
            Rig                rig(true, p);
            std::vector<float> l = Loop(240000, 0.9, 5 + type), r = Loop(240000, 0.9, 50 + mix);
            Run(rig.e, l, r, {}, [](int, int) {});
            worst = std::max(worst, Db(std::max(measure::Peak(l), measure::Peak(r))));
            glitches += int(rig.e.GlitchState().Schedule().Starts());
        }
    METRIC("engine glitch through the chain: %d glitches over 10 types x 3 mix modes (5 s each, TRIM +12 dB, "
           "CHANCE 70%%): peak %.4f dBFS (ceiling made up to 0 dBFS)",
           glitches, worst);
    CHECK(worst <= 1e-5 && glitches > 100);
}

TEST(engine_glitch_meters_follow_the_glitch)
{
    // Clock R and CV 5/6 read the meters: playing while a glitch is on, the envelope
    // falling with DECAY, a new random value each glitch, waiting while QUANTISE holds a press.
    EngineParams p;
    p.glitch.schedule.trigger      = glt::Trigger::kOneShot;
    p.glitch.schedule.quantise     = glt::Quantise::kBar;
    p.glitch.schedule.length_beats = 2.0;
    p.glitch.schedule.grid_beats   = 0.5;
    p.glitch.decay                 = 0.5f;
    Rig                       rig(true, p);
    std::vector<float>        l = Loop(240000, 0.5, 9), r = Loop(240000, 0.5, 10);
    std::vector<EngineMeters> m(240000 / 48);
    // a press at 0.3 s waits for the bar at 2.0 s and plays two beats; another at 3.1 s waits for 4.0 s
    Run(rig.e, l, r, 48, {14400, 148800}, {}, [](int, int) {}, m.data());
    auto at        = [&](double s) { return m[size_t(s * 1000.0)]; };
    const bool ok1 = at(1.0).glitch_waiting && !at(1.0).glitch_playing;
    const bool ok2 = at(2.1).glitch_playing && !at(2.1).glitch_waiting && !at(3.05).glitch_playing;
    const float e1 = at(2.3).glitch_env, e2 = at(2.8).glitch_env;
    const float r1 = at(2.5).glitch_random, r2 = at(4.5).glitch_random;
    METRIC("engine glitch meters: waiting %s at 1.0 s, playing at 2.1 s %s, over by 3.05 s %s; envelope %.3f at "
           "2.3 s, %.3f at 2.8 s (DECAY 50%%); random %.3f then %.3f",
           at(1.0).glitch_waiting ? "yes" : "no", at(2.1).glitch_playing ? "yes" : "no",
           !at(3.05).glitch_playing ? "yes" : "no", double(e1), double(e2), double(r1), double(r2));
    CHECK(ok1 && ok2);
    CHECK(e1 > e2 && e2 > 0.0f);
    CHECK(r1 != r2);
}

TEST(engine_glitch_parameters_map)
{
    // core::ToGlitch (TARGETS.md, The glitch, held): always MOMENT on FREEZE, a tap one
    // GRID, no CHANCE; K1 through TYPE's eleven positions (RANDOM the last), K2 VARIATION,
    // SHIFT + K2 DECAY then PITCH, SHIFT + K8 the GLITCH FILTER; the block never bypassed.
    using namespace pollen::core;
    ParamSet ps;
    ps.Defaults();
    const glt::GlitchSettings d = ToGlitch(ps);
    METRIC("glitch defaults: GRID %.3f beats, a tap %.3f beats, %s, QUANTISE %d, SMOOTH %.1f ms, FILTER %d",
           d.schedule.grid_beats, d.schedule.length_beats,
           d.schedule.trigger == glt::Trigger::kMoment ? "MOMENT" : "ONE SHOT", int(d.schedule.quantise),
           double(d.smooth_ms), int(d.filter));
    CHECK(d.schedule.grid_beats == 0.25 && d.schedule.length_beats == 0.25);
    CHECK(d.schedule.trigger == glt::Trigger::kMoment && d.schedule.quantise == glt::Quantise::kGrid);
    CHECK(d.schedule.chance == 0.0f && d.type == glt::Type::kRepeat && d.mix == glt::MixMode::kInsert);
    CHECK(d.random == 0.0f && d.crush == 0.0f && d.decay == 0.0f && d.pitch_st == 0.0f);
    CHECK(std::fabs(d.smooth_ms - 2.0f) < 1e-6f && d.filter == glt::Filter::kOff);
    CHECK(!ToEngine(ps).glitch_bypass);

    ps.Set(ParamId::kBarLen, 3);
    ps.Set(ParamId::kGlitchGrid, Def(ParamId::kGlitchGrid).max); // 1 BAR
    const glt::GlitchSettings b = ToGlitch(ps);
    CHECK(b.schedule.grid_beats == 3.0 && b.schedule.length_beats == 3.0);
    ps.Set(ParamId::kGlitchGrid, 1); // 1/32T
    CHECK(std::fabs(ToGlitch(ps).schedule.grid_beats - 1.0 / 12.0) < 1e-12);

    // TYPE: eleven positions, K1 full scans ten on from the BASE (wrapping)
    ps.Set(ParamId::kGlitchType, 7); // GRAIN; + 10 = 17 % 11 = 6 (SKIP)
    KnobInputs k;
    k[kK1] = 1.0f;
    CHECK(ToGlitch(ps, k).type == glt::Type::kSkip && ToGlitch(ps, k).random == 0.0f);
    k[kK1] = 0.0f;
    CHECK(ToGlitch(ps, k).type == glt::Type::kGrain);
    k[kK1] = 0.3f; // 7 + 3 = 10: RANDOM
    CHECK(ToGlitch(ps, k).random == 1.0f);
    k[kK1] = 0.0f;

    // SHIFT + K2: DECAY to 100%, then PITCH down to -12 st at 200%
    ps.Set(ParamId::kGlitchDecay, 20);
    CHECK(std::fabs(ToGlitch(ps, k).decay - 0.2f) < 1e-6f && ToGlitch(ps, k).pitch_st == 0.0f);
    ps.Set(ParamId::kGlitchDecay, 150);
    CHECK(ToGlitch(ps, k).decay == 1.0f && std::fabs(ToGlitch(ps, k).pitch_st + 6.0f) < 1e-5f);
    k[kK2] = 0.5f;
    CHECK(std::fabs(ToGlitch(ps, k).variation - 0.5f) < 1e-6f);

    // SHIFT + K8: left a low-pass, right a high-pass, the amount from the centre
    ps.Set(ParamId::kGlitchTone, -40);
    CHECK(ToGlitch(ps).filter == glt::Filter::kLp && std::fabs(ToGlitch(ps).filter_amt - 0.4f) < 1e-6f);
    ps.Set(ParamId::kGlitchTone, 100);
    CHECK(ToGlitch(ps).filter == glt::Filter::kHp && std::fabs(ToGlitch(ps).filter_amt - 1.0f) < 1e-6f);

    // M6's page settings that went are ignored
    ps.Set(ParamId::kGlitchChance, 50);
    ps.Set(ParamId::kGlitchLength, 5);
    ps.Set(ParamId::kGlitchOn, 0);
    const glt::GlitchSettings m = ToGlitch(ps, k);
    CHECK(m.schedule.chance == 0.0f && m.schedule.length_beats == m.schedule.grid_beats);
    CHECK(!ToEngine(ps).glitch_bypass);
}
