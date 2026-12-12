// Glitch engine, first step (ROADMAP M6, docs/plans/M6.md order of work 1-3): the
// recorder, the two spliced voices playing REPEAT, MOMENT and ONE SHOT, QUANTISE, CHANCE.
//
// Done when (ROADMAP M6, host): every type finite and bounded; repeat lengths
// sample-accurate against the synthetic clock; splices click-free above SMOOTH 1 ms (no
// burst above 4 kHz); CHANCE statistics match the setting over 10,000 steps.
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

#include "dsp/glitch/glitch.h"
#include "run.h"
#include "test.h"

using namespace pollen::dsp::glitch;

namespace
{
constexpr int      kBlock  = 48;
constexpr uint32_t kFrames = 1u << 21; // as on the module: 43.7 s
std::vector<float> ring(2 * kFrames);

struct Press
{
    double on, off; // seconds; off < 0: no release
};

// A steady clock from t = 0 (beat 0 at sample 0), the input through the engine in
// blocks, FREEZE's edges at sample resolution (as the EXTI stamps give them).
struct Rig
{
    Glitch             g;
    GlitchSettings     s;
    double             bpm = 128.0;
    std::vector<float> l, r;

    void Run(const std::vector<Press>& presses, uint32_t seed = 1u)
    {
        g.Init(48000.0f, ring.data(), kFrames, seed);
        g.Set(s);
        const double spb = 60.0 * 48000.0 / bpm;
        const int    n   = static_cast<int>(l.size());
        for(int b = 0; b + kBlock <= n; b += kBlock)
        {
            GridIn grid;
            grid.beat = b / spb;
            grid.spb  = spb;
            GateIn gate;
            for(const Press& p : presses)
            {
                const int on  = static_cast<int>(std::lround(p.on * 48000.0));
                const int off = p.off >= 0 ? static_cast<int>(std::lround(p.off * 48000.0)) : -1;
                if(on >= b && on < b + kBlock)
                    gate.press = on - b;
                if(off >= b && off < b + kBlock)
                    gate.release = off - b;
            }
            g.Process(l.data() + b, r.data() + b, kBlock, grid, gate);
        }
    }
};

// Every sample different and exact in float: where each output sample came from.
std::vector<float> Ramp(int n)
{
    std::vector<float> x(n);
    for(int i = 0; i < n; ++i)
        x[i] = static_cast<float>(i % 65536) / 65536.0f;
    return x;
}
int Source(float v) { return static_cast<int>(std::lround(v * 65536.0f)); }

int64_t Round(double x) { return static_cast<int64_t>(std::floor(x + 0.5)); }
} // namespace

TEST(glitch_repeat_lengths_are_sample_accurate)
{
    // ONE SHOT, 1/16 repeats over a LENGTH of one beat, QUANTISE GRID. Outside the
    // splices every output sample must be the slice's sample it should be, and repeat k
    // must start round(k * GRID) samples after the glitch's line.
    for(double bpm : {128.0, 123.0, 91.7})
    {
        Rig rig;
        rig.bpm                     = bpm;
        rig.s.schedule.trigger      = Trigger::kOneShot;
        rig.s.schedule.grid_beats   = 0.25;
        rig.s.schedule.length_beats = 1.0;
        rig.s.smooth_ms             = 2.0f;
        const int n                 = 48000 * 4;
        rig.l = rig.r = Ramp(n);
        const double press = 1.0103; // s
        rig.Run({{press, -1}});
        const double spb   = 60.0 * 48000.0 / bpm;
        const double rep   = 0.25 * spb;
        const double line  = std::ceil(press * 48000.0 / rep - 1e-9) * rep; // the next 1/16 line
        const int64_t S    = static_cast<int64_t>(std::ceil(line - 1e-6));
        const int64_t E    = S + Round(spb);
        const int     fade = 96;
        int           wrong = 0, checked = 0, repeats = 0;
        for(int64_t t = 0; t < n; ++t)
        {
            int expect = static_cast<int>(t % 65536);
            bool skip  = false;
            if(t >= S && t < E)
            {
                int64_t k = 0;
                while(S + Round(rep * static_cast<double>(k + 1)) <= t)
                    ++k;
                const int64_t ks = S + Round(rep * static_cast<double>(k));
                expect           = static_cast<int>((S + (t - ks)) % 65536);
                skip             = k > 0 && t - ks < fade;
                repeats          = static_cast<int>(k);
            }
            else if(t >= E && t < E + fade)
                skip = true;
            if(skip)
                continue;
            ++checked;
            wrong += Source(rig.l[t]) != expect || rig.l[t] != rig.r[t];
        }
        METRIC("glitch REPEAT 1/16 at %.1f BPM: glitch on the line at sample %lld (pressed at %lld), %d repeats in a "
               "beat; %d of %d samples outside the splices not where they should be",
               bpm, static_cast<long long>(S), static_cast<long long>(std::lround(press * 48000.0)), repeats, wrong,
               checked);
        CHECK(wrong == 0);
        CHECK(repeats == 3);
        CHECK(rig.g.Repeats() == 3);
    }
}

TEST(glitch_splices_are_click_free)
{
    // A 220 Hz tone through REPEAT at 1/16 (splices at every repeat, at the start of the
    // glitch's end and back), then the 4 kHz high-passed output: a splice's crossfade
    // should leave nothing there above SMOOTH 1 ms. Measured against the same tone's
    // splices cut with no crossfade.
    const int n = 48000 * 6;
    double    res[5]   = {};
    const float smooths[5] = {0.5f, 1.0f, 2.0f, 5.0f, 10.0f};
    for(int k = 0; k < 5; ++k)
    {
        Rig rig;
        rig.s.schedule.trigger      = Trigger::kOneShot;
        rig.s.schedule.grid_beats   = 0.25;
        rig.s.schedule.length_beats = 2.0;
        rig.s.smooth_ms             = smooths[k];
        rig.l = rig.r = run::SoftTone(220.0, 0.5, n);
        rig.Run({{1.0, -1}, {2.6, -1}, {4.1, -1}});
        const std::vector<float> hp = run::ClickResidual(rig.l, 4000.0);
        double                   m  = 0;
        for(int i = 4800; i < n; ++i)
            m = std::max(m, static_cast<double>(std::fabs(hp[i])));
        res[k] = m;
    }
    // a hard cut at the same places: the tone jumping between phases
    std::vector<float> cut = run::SoftTone(220.0, 0.5, n);
    {
        // splice the tone at its 1/16 repeat points after 1 s, as REPEAT does
        const int64_t      S   = static_cast<int64_t>(std::ceil(48000.0 / 5625.0) * 5625.0);
        std::vector<float> src = cut;
        for(int64_t t = S; t < S + 2 * 22500; ++t)
            cut[t] = src[S + (t - S) % 5625];
    }
    const std::vector<float> hpc = run::ClickResidual(cut, 4000.0);
    double                   mc  = 0;
    for(int i = 4800; i < n; ++i)
        mc = std::max(mc, static_cast<double>(std::fabs(hpc[i])));
    METRIC("glitch splices, 220 Hz at 0.5, above 4 kHz (peak): SMOOTH 0.5 ms %.5f, 1 ms %.5f, 2 ms %.5f, 5 ms %.5f, "
           "10 ms %.5f; hard cuts %.4f",
           res[0], res[1], res[2], res[3], res[4], mc);
    CHECK(res[1] < 0.01 * mc); // SMOOTH 1 ms: 40 dB under a cut
    CHECK(res[2] <= res[1] && res[4] <= res[2]);
}

TEST(glitch_moment_quantise_and_release)
{
    const double spb = 22500.0; // 128 BPM
    Rig          rig;
    rig.s.schedule.trigger    = Trigger::kMoment;
    rig.s.schedule.grid_beats = 0.25;
    const int n               = 48000 * 8;

    // QUANTISE BEAT: pressed at beat 2.3, plays from beat 3; let go at beat 5.6: stops
    // there at once (G8), through the splice, then the input exactly
    rig.s.schedule.quantise = Quantise::kBeat;
    rig.l = rig.r = Ramp(n);
    rig.Run({{2.3 * spb / 48000.0, 5.6 * spb / 48000.0}});
    int64_t first = -1, last = -1;
    for(int64_t t = 0; t < n; ++t)
        if(Source(rig.l[t]) != static_cast<int>(t % 65536))
        {
            if(first < 0)
                first = t;
            last = t;
        }
    // the first repeat starts a GRID after the glitch's line; the glitch's own line is beat 3
    const int64_t line3   = static_cast<int64_t>(3.0 * spb);
    const int64_t release = std::lround(5.6 * spb);
    METRIC("glitch MOMENT, QUANTISE BEAT: pressed at beat 2.3, first repeat at sample line 3 + %lld (1/16 = 5625), last "
           "changed sample %.1f ms after the release (SMOOTH 2 ms)",
           static_cast<long long>(first - line3), (last - release) / 48.0);
    CHECK(first >= line3 + 5625 && first <= line3 + 5625 + 2); // the splice's first samples barely move it
    CHECK(last >= release && last < release + 96);

    // QUANTISE OFF: from the press's own sample. A tap (let go before the first repeat)
    // still plays one repeat.
    rig.s.schedule.quantise = Quantise::kOff;
    rig.l = rig.r = Ramp(n);
    const double tap_on = 1.00021, tap_off = 1.05;
    rig.Run({{tap_on, tap_off}});
    first = last = -1;
    for(int64_t t = 0; t < n; ++t)
        if(Source(rig.l[t]) != static_cast<int>(t % 65536))
        {
            if(first < 0)
                first = t;
            last = t;
        }
    const int64_t on = std::lround(tap_on * 48000.0);
    METRIC("glitch MOMENT, QUANTISE OFF: a %.0f ms tap plays from its own sample: first repeat %lld samples after "
           "it, last change %lld after (two repeats of 5625, then the splice)",
           (tap_off - tap_on) * 1000.0, static_cast<long long>(first - on), static_cast<long long>(last - on));
    CHECK(first >= on + 5625 && first <= on + 5625 + 2);
    CHECK(last >= on + 2 * 5625 && last < on + 2 * 5625 + 96);

    // QUANTISE BAR: pressed at beat 4.1, plays from beat 8
    rig.s.schedule.quantise = Quantise::kBar;
    rig.l = rig.r = Ramp(n);
    rig.Run({{4.1 * spb / 48000.0, 9.0 * spb / 48000.0}});
    first = -1;
    for(int64_t t = 0; t < n && first < 0; ++t)
        if(Source(rig.l[t]) != static_cast<int>(t % 65536))
            first = t;
    CHECK(first >= static_cast<int64_t>(8.0 * spb) + 5625 && first <= static_cast<int64_t>(8.0 * spb) + 5627);
}

TEST(glitch_chance_matches_the_setting)
{
    // CHANCE rolled once per LENGTH line (G5): 10,000 lines at each setting.
    for(float chance : {0.1f, 0.5f, 0.9f})
    {
        Rig rig;
        rig.bpm                     = 300.0; // short beats: 10,000 lines in 2000 s
        rig.s.schedule.chance       = chance;
        rig.s.schedule.length_beats = 1.0;
        rig.s.schedule.grid_beats   = 0.25;
        rig.l.assign(48, 0.0f);
        rig.r.assign(48, 0.0f);
        rig.g.Init(48000.0f, ring.data(), kFrames, 12345u);
        rig.g.Set(rig.s);
        const double spb = 60.0 * 48000.0 / rig.bpm;
        for(int64_t b = 0; rig.g.Schedule().Rolls() < 10000; b += kBlock)
        {
            GridIn grid;
            grid.beat = static_cast<double>(b) / spb;
            grid.spb  = spb;
            rig.g.Process(rig.l.data(), rig.r.data(), kBlock, grid, GateIn{});
        }
        const double rate  = static_cast<double>(rig.g.Schedule().Hits()) / rig.g.Schedule().Rolls();
        const double sigma = std::sqrt(chance * (1.0 - chance) / 10000.0);
        METRIC("glitch CHANCE %.0f%%: %u glitches in %u LENGTH lines = %.2f%% (3 sigma %.2f%%)", chance * 100.0,
               rig.g.Schedule().Hits(), rig.g.Schedule().Rolls(), rate * 100.0, 3.0 * sigma * 100.0);
        CHECK(std::fabs(rate - chance) < 3.0 * sigma);
    }
}

TEST(glitch_stays_bounded_and_always_ends)
{
    // 20 simulated minutes: full-scale noise, CHANCE 50%, random FREEZE presses in both
    // modes, every QUANTISE, GRIDs from 1/64 to a bar, SMOOTH and DECAY moving, and a
    // clock that stops (the grid holds) and jumps (a re-lock). Every sample finite and
    // within the splices' equal-power bound; every glitch ends.
    Glitch         g;
    GlitchSettings s;
    g.Init(48000.0f, ring.data(), kFrames, 777u);
    std::mt19937                          rng(5);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    std::uniform_real_distribution<double> ud(0.0, 1.0);
    const double grids[] = {1.0 / 16.0, 1.0 / 6.0, 0.25, 0.375, 0.5, 1.0, 4.0};
    float        l[kBlock], r[kBlock];
    double       beat = 0.0, spb = 22500.0, peak = 0.0;
    bool         finite = true, held = false;
    int64_t      longest = 0, run = 0;
    const int64_t blocks = 20LL * 60 * 1000;
    for(int64_t b = 0; b < blocks; ++b)
    {
        if(b % 2000 == 0) // every 2 s, new settings
        {
            s.schedule.grid_beats   = grids[static_cast<int>(ud(rng) * 7) % 7];
            s.schedule.length_beats = grids[static_cast<int>(ud(rng) * 7) % 7] * 2.0;
            s.schedule.trigger      = ud(rng) < 0.5 ? Trigger::kMoment : Trigger::kOneShot;
            s.schedule.quantise     = static_cast<Quantise>(static_cast<int>(ud(rng) * 4) % 4);
            s.schedule.chance       = 0.5f;
            s.smooth_ms             = static_cast<float>(0.5 + ud(rng) * 9.5);
            s.decay                 = static_cast<float>(ud(rng));
            g.Set(s);
            if(ud(rng) < 0.1)
                spb = 60.0 * 48000.0 / (40.0 + ud(rng) * 260.0); // a new tempo
            if(ud(rng) < 0.05)
                beat = std::floor(beat) - 3.0; // a re-lock: the grid jumps back
        }
        for(int i = 0; i < kBlock; ++i)
            l[i] = u(rng), r[i] = u(rng);
        GateIn gate;
        if(ud(rng) < 0.002)
        {
            const int at = static_cast<int>(ud(rng) * kBlock) % kBlock;
            if(held)
                gate.release = at;
            else
                gate.press = at;
            held = !held;
        }
        GridIn grid;
        grid.beat = beat;
        grid.spb  = spb;
        g.Process(l, r, kBlock, grid, gate);
        beat += kBlock / spb;
        for(int i = 0; i < kBlock; ++i)
        {
            finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
            peak   = std::max(peak, static_cast<double>(std::max(std::fabs(l[i]), std::fabs(r[i]))));
        }
        run     = g.Sounding() ? run + 1 : 0;
        longest = std::max(longest, run);
    }
    // let go, CHANCE off: whatever plays must end
    s.schedule.chance = 0.0f;
    g.Set(s);
    GateIn last;
    if(held)
        last.release = 0;
    int64_t after = 0;
    for(; after < 60000 && (after == 0 || g.Sounding()); ++after)
    {
        for(int i = 0; i < kBlock; ++i)
            l[i] = r[i] = 0.0f;
        GridIn grid;
        grid.beat = beat;
        grid.spb  = spb;
        g.Process(l, r, kBlock, grid, after == 0 ? last : GateIn{});
        beat += kBlock / spb;
    }
    METRIC("glitch 20 min of noise, CHANCE 50%%, random presses, tempo and grid jumps: %u glitches, %u repeats, peak "
           "%.3f (equal-power bound 1.414), finite %d; longest sounding run %.1f s; the last one ended %.1f ms after "
           "CHANCE went off",
           g.Schedule().Starts(), g.Repeats(), peak, finite ? 1 : 0, longest * kBlock / 48000.0, after * kBlock / 48.0);
    CHECK(finite);
    CHECK(peak <= 1.42);
    CHECK(!g.Sounding());
    CHECK(g.Schedule().Starts() > 1000);
}
