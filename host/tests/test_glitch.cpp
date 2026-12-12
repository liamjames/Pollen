// Glitch engine, first step (ROADMAP M6, docs/plans/M6.md order of work 1-3): the
// recorder, the two spliced voices playing REPEAT, MOMENT and ONE SHOT, QUANTISE, CHANCE.
//
// Done when (ROADMAP M6, host): every type finite and bounded; repeat lengths
// sample-accurate against the synthetic clock; splices click-free above SMOOTH 1 ms (no
// burst above 4 kHz); CHANCE statistics match the setting over 10,000 steps.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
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

// REPEAT at VARIATION 0.3: one GRID a repeat (the scheduler's tests)
GlitchSettings GridRepeats()
{
    GlitchSettings s;
    s.variation = 0.3f;
    return s;
}

// A steady clock from t = 0 (beat 0 at sample 0), the input through the engine in
// blocks, FREEZE's edges at sample resolution (as the EXTI stamps give them).
struct Rig
{
    Glitch             g;
    GlitchSettings     s = GridRepeats();
    double             bpm = 128.0;
    uint32_t           frames = kFrames;
    std::vector<float> l, r;

    void Run(const std::vector<Press>& presses, uint32_t seed = 1u)
    {
        g.Init(48000.0f, ring.data(), frames, seed);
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

TEST(glitch_held_past_the_recorder_ends)
{
    // A FREEZE held longer than the recorder can keep the slice (a 0.68 s ring here; 43.7 s
    // on the module): the glitch ends, through the splice, before anything it reads is
    // written over; the release then does nothing, and the next press plays.
    Rig rig;
    rig.frames                = 1u << 15;
    rig.s.schedule.trigger    = Trigger::kMoment;
    rig.s.schedule.quantise   = Quantise::kOff;
    rig.s.schedule.grid_beats = 0.25;
    const int n               = 48000 * 5;
    rig.l = rig.r = Ramp(n);
    rig.Run({{0.5, 3.0}, {3.5, 3.8}});
    const int64_t on = 24000, again = 3 * 48000 + 24000;
    int64_t       last = -1, wrong = 0, first_again = -1;
    for(int64_t t = 0; t < n; ++t)
    {
        const int src = Source(rig.l[t]);
        if(t < again && src != static_cast<int>(t % 65536))
        {
            last = t;
            // while it plays, every sample outside the splices comes from the slice
            const bool    exact = std::fabs(rig.l[t] * 65536.0f - static_cast<float>(src)) < 1e-3f;
            const int64_t at    = (t / 65536) * 65536 + src - (src > t % 65536 ? 65536 : 0);
            wrong += exact && (at < on || at >= on + 5625);
        }
        if(t >= again && first_again < 0 && src != static_cast<int>(t % 65536))
            first_again = t;
    }
    METRIC("glitch held past a %u-frame recorder: ended %.3f s after the press (the slice %lld frames old, "
           "%u-frame margin), %lld samples read from outside the slice; expired %u; the next press plays %lld samples "
           "after it",
           rig.frames, (last - on) / 48000.0, static_cast<long long>(last - on), rig.frames - static_cast<uint32_t>(last - on),
           static_cast<long long>(wrong), rig.g.Expired(), static_cast<long long>(first_again - again));
    CHECK(rig.g.Expired() == 1 && wrong == 0);
    CHECK(last - on < static_cast<int64_t>(rig.frames) && last - on > static_cast<int64_t>(rig.frames) / 2);
    CHECK(first_again >= again + 5625 && first_again <= again + 5627);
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
    // modes, every QUANTISE, GRIDs from 1/64 to a bar, every type, VARIATION, PITCH,
    // FILTER, CRUSH and MIX MODE, SMOOTH and DECAY moving, tempo changes and grid jumps
    // (a re-lock). Every sample finite and bounded (under 2 on full-scale
    // noise: the splices' 1.414, then Hermite's and the filter's overshoot; MIX: the
    // input on top, under 3); every glitch ends.
    Glitch         g;
    GlitchSettings s;
    g.Init(48000.0f, ring.data(), kFrames, 777u);
    std::mt19937                          rng(5);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    std::uniform_real_distribution<double> ud(0.0, 1.0);
    const double grids[] = {1.0 / 16.0, 1.0 / 6.0, 0.25, 0.375, 0.5, 1.0, 4.0};
    float        l[kBlock], r[kBlock];
    double       beat = 0.0, spb = 22500.0, peak = 0.0, peak_mix = 0.0;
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
            s.type                  = static_cast<Type>(static_cast<int>(ud(rng) * kNumTypes) % kNumTypes);
            s.variation             = static_cast<float>(ud(rng));
            s.random                = ud(rng) < 0.3 ? 1.0f : 0.0f;
            s.pitch_st              = static_cast<float>(-12.0 * ud(rng));
            s.filter                = static_cast<Filter>(static_cast<int>(ud(rng) * 3) % 3);
            s.filter_amt            = static_cast<float>(ud(rng));
            s.crush                 = ud(rng) < 0.3 ? static_cast<float>(ud(rng)) : 0.0f;
            s.mix                   = static_cast<MixMode>(static_cast<int>(ud(rng) * 3) % 3);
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
            const double a = std::max(std::fabs(l[i]), std::fabs(r[i]));
            if(s.mix == MixMode::kMix)
                peak_mix = std::max(peak_mix, a);
            else
                peak = std::max(peak, a);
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
    METRIC("glitch 20 min of noise, CHANCE 50%%, random presses, types and settings, tempo and grid jumps: %u glitches, "
           "%u repeats, peak %.3f (splices 1.414 at most; Hermite and the HP filter overshoot on full-scale noise), MIX %.3f, finite %d; "
           "longest sounding run %.1f s; the last one ended %.1f ms after CHANCE went off",
           g.Schedule().Starts(), g.Repeats(), peak, peak_mix, finite ? 1 : 0, longest * kBlock / 48000.0,
           after * kBlock / 48.0);
    CHECK(finite);
    CHECK(peak <= 2.0);
    CHECK(peak_mix <= 3.0);
    CHECK(!g.Sounding());
    CHECK(g.Schedule().Starts() > 1000);
}

namespace
{
// One ONE SHOT glitch of `t` on the line after 0.2 s (128 BPM, GRID 1/16 unless set,
// LENGTH 2 beats), with the ramp in: where each output sample read from (fractional for
// varispeed), and the glitch's first sample.
struct OneShot
{
    std::vector<float> out;
    int64_t            S = 0;    // the glitch's first sample
    double             rep = 0;  // GRID in samples
};
OneShot PlayType(Type t, float var, GlitchSettings s = GlitchSettings{}, std::vector<float> in = {})
{
    Rig rig;
    rig.s                       = s;
    rig.s.type                  = t;
    rig.s.variation             = var;
    rig.s.schedule.trigger      = Trigger::kOneShot;
    if(rig.s.schedule.length_beats == 1.0)
        rig.s.schedule.length_beats = 2.0;
    const int n = 48000 * 2;
    rig.l = rig.r = in.empty() ? Ramp(n) : in;
    rig.Run({{0.2, -1}});
    OneShot o;
    o.out = rig.l;
    o.rep = rig.s.schedule.grid_beats * 22500.0;
    o.S   = static_cast<int64_t>(std::ceil(0.2 * 48000.0 / o.rep - 1e-9) * o.rep);
    return o;
}
double Pos(float v) { return static_cast<double>(v) * 65536.0; }
} // namespace

TEST(glitch_types_do_what_they_say)
{
    // Each type against its recipe (types.h), read off the ramp: where the output reads.
    const double spb = 22500.0;

    // REPEAT, VARIATION 1: repeats of GRID / 8; VARIATION 0: of 2 GRIDs
    {
        const OneShot o  = PlayType(Type::kRepeat, 1.0f);
        const double  r8 = o.rep / 8.0;
        const int64_t t  = o.S + static_cast<int64_t>(std::lround(5 * r8)) + 200; // repeat 5, past its splice
        CHECK(std::lround(Pos(o.out[t])) == o.S + 200);
        const OneShot w  = PlayType(Type::kRepeat, 0.0f);
        const int64_t u  = w.S + static_cast<int64_t>(std::lround(2 * w.rep)) + 200; // repeat 1
        const int64_t v  = w.S + static_cast<int64_t>(std::lround(1.5 * w.rep));    // still repeat 0
        CHECK(std::lround(Pos(w.out[u])) == w.S + 200 && std::lround(Pos(w.out[v])) == v % 65536);
    }
    // ROLL: GRID 1/4 (a beat), halving every bar: in the second bar the repeats are 1/2 beat
    {
        GlitchSettings s;
        s.schedule.grid_beats   = 1.0;
        s.schedule.length_beats = 8.0;
        Rig            rig;
        rig.s                    = s;
        rig.s.type               = Type::kRoll;
        rig.s.schedule.trigger   = Trigger::kOneShot;
        const int n              = 48000 * 6;
        std::vector<float> ramp(n);
        for(int i = 0; i < n; ++i)
            ramp[i] = static_cast<float>(i) / 524288.0f; // exact to 2^19
        rig.l = rig.r = ramp;
        rig.Run({{0.2, -1}});
        const int64_t S = static_cast<int64_t>(spb); // beat 1
        // 5 beats in (bar 2), where does the output read? within the slice's first half beat
        const int64_t t   = S + static_cast<int64_t>(5.2 * spb);
        const double  src = static_cast<double>(rig.l[t]) * 524288.0 - static_cast<double>(S);
        METRIC("glitch ROLL: 5.2 beats in (the second bar), reading %.0f samples into the slice (1/2 beat = %.0f)",
               src, spb / 2);
        CHECK(src >= 0 && src < spb / 2);
    }
    // REVERSE: the slice backwards; VARIATION 1: every other repeat forwards
    {
        const OneShot o = PlayType(Type::kReverse, 0.0f);
        const int64_t t = o.S + static_cast<int64_t>(o.rep) + 1000;
        const double  d = Pos(o.out[t + 1]) - Pos(o.out[t]);
        const OneShot f = PlayType(Type::kReverse, 1.0f);
        const double  df = Pos(f.out[t + 1]) - Pos(f.out[t]);
        METRIC("glitch REVERSE: repeat 1 steps %.0f a sample; with VARIATION 1, %.0f", d, df);
        CHECK(d == -1.0 && df == 1.0);
    }
    // STOP: one tape stop over TapeBeats (VARIATION 0: a 1/16 note), then silent while
    // held; START: one run-up, then the slice running on at speed
    for(Type t : {Type::kStop, Type::kStart})
    {
        // the level follows the rate (a tape head): a constant input shows it
        std::vector<float> one(48000 * 2, 1.0f);
        const OneShot g    = PlayType(t, 0.0f, GlitchSettings{}, one);
        const double  move = type::TapeBeats(0.0f, 4) * 22500.0;
        const double  g25  = g.out[g.S + static_cast<int64_t>(0.25 * move)];
        const double  g75  = g.out[g.S + static_cast<int64_t>(0.75 * move)];
        const double  held = g.out[g.S + static_cast<int64_t>(4.0 * move)];
        const bool    stop = t == Type::kStop;
        // (rate = (1 - x)^2 stopping, x^2 starting: the level, its square root, is 1 - x or x)
        METRIC("glitch %s at VARIATION 0: level at 1/4 and 3/4 of the %.0f-sample move %.3f, %.3f (%.2f, %.2f); held "
               "after it %.3f; the move at VARIATION 1: %.1f beats",
               stop ? "STOP" : "START", move, g25, g75, stop ? 0.75 : 0.25, stop ? 0.25 : 0.75, held,
               type::TapeBeats(1.0f, 4));
        CHECK(stop ? g25 > g75 : g25 < g75);
        CHECK(std::fabs(g25 - (stop ? 0.75 : 0.25)) < 0.03 && std::fabs(g75 - (stop ? 0.25 : 0.75)) < 0.03);
        CHECK(stop ? std::fabs(held) < 1e-3 : std::fabs(held - 1.0) < 1e-3);
    }
    // PITCH: VARIATION centred plays no step; -1 st a repeat just left of it; VARIATION 0
    // an octave down; -5 st folds back by an octave past one (-15 -> -3)
    {
        const auto rates = [](float var, int k) {
            const OneShot o = PlayType(Type::kPitch, var);
            const int64_t t = o.S + static_cast<int64_t>(std::lround(k * o.rep)) + 300;
            return (Pos(o.out[t + 1000]) - Pos(o.out[t])) / 1000.0;
        };
        const float semi = 0.5f - 1.0f / 24.0f, five = 0.5f - 5.0f / 24.0f;
        const double c1 = rates(0.5f, 1), s1 = rates(semi, 1), s2 = rates(semi, 2), o1 = rates(0.0f, 1),
                     o2 = rates(0.0f, 2), f3 = rates(five, 3);
        METRIC("glitch PITCH rates: centred %.4f; -1 st a repeat %.4f, %.4f (%.4f, %.4f); VARIATION 0 %.4f, %.4f "
               "(0.5); -5 st, repeat 3 %.4f (%.4f)",
               c1, s1, s2, std::pow(2.0, -1.0 / 12), std::pow(2.0, -2.0 / 12), o1, o2, f3, std::pow(2.0, -3.0 / 12));
        CHECK(std::fabs(c1 - 1.0) < 0.002);
        CHECK(std::fabs(s1 - std::pow(2.0, -1.0 / 12)) < 0.002 && std::fabs(s2 - std::pow(2.0, -2.0 / 12)) < 0.002);
        CHECK(std::fabs(o1 - 0.5) < 0.002 && std::fabs(o2 - 0.5) < 0.002);
        CHECK(std::fabs(f3 - std::pow(2.0, -3.0 / 12)) < 0.002);
    }
    // SKIP at VARIATION 0: on a GRID each repeat, one back every fourth: 0 1 2 3 2 3 4 5
    {
        const OneShot o = PlayType(Type::kSkip, 0.0f);
        int           order[8], wrong = 0;
        const int     expect[8] = {0, 1, 2, 3, 2, 3, 4, 5};
        for(int k = 0; k < 8; ++k)
        {
            const int64_t t = o.S + static_cast<int64_t>(std::lround(k * o.rep)) + 300;
            order[k]        = static_cast<int>(std::floor((Pos(o.out[t]) - static_cast<double>(o.S)) / o.rep));
            wrong += order[k] != expect[k];
        }
        METRIC("glitch SKIP: GRIDs played %d %d %d %d %d %d %d %d", order[0], order[1], order[2], order[3], order[4],
               order[5], order[6], order[7]);
        CHECK(wrong == 0);
    }
    // GRAIN: reads from before the glitch, under the live audio at kGrainMix. A tone that
    // stops at the glitch: after it, only the grains, at 0.7 of its level (grains of the
    // same sound crossfaded straight)
    {
        std::vector<float> tone = run::SoftTone(220.0, 0.5, 96000);
        const int64_t      S0   = 11250; // the glitch's line (PlayType: 0.2 s, GRID 1/16)
        std::fill(tone.begin() + S0, tone.end(), 0.0f);
        const OneShot o  = PlayType(Type::kGrain, 0.5f, GlitchSettings{}, tone);
        double        lo = 1e9, hi = 0;
        CHECK(o.S == S0);
        for(int w = 0; w < 8; ++w)
        {
            double e = 0;
            const int64_t a = o.S + 4800 + w * 2400;
            for(int64_t t = a; t < a + 2400; ++t)
                e += static_cast<double>(o.out[t]) * o.out[t];
            const double rms = std::sqrt(e / 2400);
            lo               = std::min(lo, rms);
            hi               = std::max(hi, rms);
        }
        METRIC("glitch GRAIN at VARIATION 0.5 (%.0f ms), a 220 Hz tone at 0.354 rms stopped at the glitch: rms in 50 "
               "ms windows %.3f-%.3f (x 0.7: 0.247)",
               double(type::GrainMs(0.5f)), lo, hi);
        CHECK(lo > 0.12 && hi < 0.32);
    }
    // CHOP: VARIATION 0 leaves 7 of 8 steps open
    {
        std::vector<float> one(96000, 1.0f);
        const OneShot      o = PlayType(Type::kChop, 0.0f, GlitchSettings{}, one);
        int                open = 0, all = 0;
        for(int64_t t = o.S; t < o.S + static_cast<int64_t>(4 * o.rep); ++t, ++all)
            open += o.out[t] > 0.5f;
        METRIC("glitch CHOP: open %.1f%% of the glitch (7 of 8 steps: 87.5%%)", 100.0 * open / all);
        CHECK(std::fabs(static_cast<double>(open) / all - 0.875) < 0.03);
    }
    // CRUSH: VARIATION 1 holds each value 32 samples on the repeats, VARIATION 0 two
    {
        int changes[2] = {0, 0};
        for(int i = 0; i < 2; ++i)
        {
            const OneShot o = PlayType(Type::kCrush, i ? 1.0f : 0.0f, GlitchSettings{}, run::SoftTone(220.0, 0.5, 96000));
            const int64_t a = o.S + static_cast<int64_t>(o.rep) + 400; // repeat 1
            for(int64_t t = a; t < a + 800; ++t)
                changes[i] += o.out[t] != o.out[t - 1];
        }
        METRIC("glitch CRUSH: value changes in 800 samples of a repeat: %d at VARIATION 0 (held 2: 400), %d at 1 "
               "(held 32: 25)",
               changes[0], changes[1]);
        CHECK(changes[1] <= 27 && changes[0] >= 380 && changes[0] <= 402);
    }
}

TEST(glitch_filter_on_the_repeats)
{
    // FILTER LP, AMT 1 (2 octaves a repeat): a 6 kHz tone falls repeat by repeat. REPEAT
    // in place of the input: the slice passing is the input as it is.
    const std::vector<float> hf = run::SoftTone(6000.0, 0.5, 96000);
    GlitchSettings           s;
    s.filter     = Filter::kLp;
    s.filter_amt = 1.0f;
    const OneShot o = PlayType(Type::kRepeat, 0.3f, s, hf);
    double        rms[4];
    for(int k = 0; k < 4; ++k)
    {
        double        e = 0;
        const int64_t a = o.S + static_cast<int64_t>(k * o.rep) + 1000;
        for(int64_t t = a; t < a + 3000; ++t)
            e += static_cast<double>(o.out[t]) * o.out[t];
        rms[k] = 20.0 * std::log10(std::sqrt(e / 3000) / (0.5 / std::sqrt(2.0)));
    }
    METRIC("glitch FILTER LP, AMT 1, a 6 kHz tone: repeats 0-3 at %.1f, %.1f, %.1f, %.1f dB", rms[0], rms[1], rms[2],
           rms[3]);
    CHECK(std::fabs(rms[0]) < 0.1 && rms[2] < -6.0 && rms[3] < rms[2] - 6.0);

    const OneShot m    = PlayType(Type::kRepeat, 0.3f);
    int           same = 0;
    for(int64_t t = m.S; t < m.S + static_cast<int64_t>(m.rep); ++t)
        same += std::lround(Pos(m.out[t])) == t % 65536;
    CHECK(same == static_cast<int>(std::lround(m.rep)));
}

TEST(glitch_every_type_splices_cleanly)
{
    // A 220 Hz tone through each type at SMOOTH 2 ms; the peak above 4 kHz against the
    // hard cuts of REPEAT's splice points (0.41). CRUSH is distortion by design: shown,
    // not held to it.
    std::string line;
    double      worst = 0;
    for(int t = 0; t < kNumTypes; ++t)
    {
        const OneShot o = PlayType(static_cast<Type>(t), 0.5f, GlitchSettings{}, run::SoftTone(220.0, 0.5, 96000));
        const std::vector<float> hp = run::ClickResidual(o.out, 4000.0);
        double                   m  = 0;
        for(size_t i = 4800; i < hp.size(); ++i)
            m = std::max(m, static_cast<double>(std::fabs(hp[i])));
        char b[48];
        std::snprintf(b, sizeof(b), " %s %.4f", kTypeNames[t], m);
        line += b;
        if(static_cast<Type>(t) != Type::kCrush)
            worst = std::max(worst, m);
    }
    METRIC("glitch peak above 4 kHz, 220 Hz tone, SMOOTH 2 ms, VARIATION 1/2:%s", line.c_str());
    CHECK(worst < 0.02); // 26 dB under a hard cut, every type but CRUSH
}
