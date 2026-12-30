// Pollen host: the firmware's MATCH loop, offline (app/match.cpp, app/scope.cpp, ui ApplyMatch).
//
//   match_sim IN.wav TARGET [--preset N] [--from S] [--len S] [--match S,S,...] [--out OUT.wav]
//             [--knob K3=0.5 ...] [--nofit] [--eqonly] [--nocorrect]
//
//   --preset N   factory preset F1-F8 (default 1, CLEAN); TARGET is a built-in target's name
//   --match      when MATCH is pressed, in seconds (default 20,35,50)
//   --knob       a knob's position, by its tag (K3, ML, MR ...); the EQ knobs default to the middle
//   --nofit      no band fit (the frequencies stay where the preset has them)
//   --eqonly     COMP, SAT and LIMIT off
//   --nocorrect  the targets on the analyser's average as it is (no EqAverage)
//
// Runs IN through the engine in 48-sample blocks as the callback does, feeds the analyser
// (mono OUT, 8 s average) and the rolling targets, solves every 250 ms, picks TARGET at
// t = 0 (a built-in reference target by name; the EQ frequencies drift to fit it), and
// presses MATCH at the given times. Prints the tone targets and the EQ as it goes, and how
// far the output's spectrum is from the target's at each MATCH. Found the 2026-12-16 MATCH
// faults (docs/notes/M7.md): 48 kHz WAV (ffmpeg -i x.flac -ar 48000 -c:a pcm_f32le x.wav).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/engine_map.h"
#include "core/match.h"
#include "core/presets.h"
#include "core/target.h"
#include "dsp/analysis/spectrum.h"
#include "dsp/engine.h"
#include "host/wav.h"

namespace
{
using namespace pollen;
using core::ParamId;
namespace mt = core::match;
constexpr int kCols = core::ScopeData::kColumns;

core::ParamStore store;
core::ParamSet   set;
Engine           eng;
dsp::Spectrum<>  spectrum;
mt::Rolling      rolling;
mt::WindowSum    wsum;
mt::Targets      targets;
mt::BandFit      band_fit;
core::Target     target;
float            avg[kCols];
bool             have_avg = false;
float            knob[core::kNumKnobs];
float            knob_seen[core::kNumKnobs];
int32_t          raw_seen[mt::kNumTargets];
mt::ToneBands    solved_bands;
mt::ToneGains    solved_gains;
uint32_t         limit_ms = 0;
mt::EqAverage    eq_avg;
float            corrected[kCols];
bool             correct = true;

constexpr ParamId kTargetParam[mt::kNumTargets] = {ParamId::kLowGain,  ParamId::kBellGain,  ParamId::kHighGain,
                                                   ParamId::kTilt,     ParamId::kCompDrive, ParamId::kCompBalance,
                                                   ParamId::kLimDrive, ParamId::kWidth,     ParamId::kInTrim};
constexpr int     kTargetKnob[mt::kNumTargets]  = {core::kK3, core::kK4, core::kK5,    core::kK5,   core::kK6,
                                                   core::kK6, core::kMiniR, core::kK8, core::kMiniL};

// ---- the band fit (app/match.cpp RunFit)
enum class Fit { kIdle, kWaiting, kSearching, kGliding };
Fit                fit = Fit::kIdle;
constexpr uint32_t kGlideMs = 3000, kGlideTickMs = 40;
constexpr ParamId  kFreqParam[3] = {ParamId::kLowFreq, ParamId::kBellFreq, ParamId::kHighFreq};
uint32_t           glide_start = 0, glide_tick = 0;
int32_t            glide_from[3], glide_to[3], glide_last[3];
bool               glide_on[3];
bool               fit_enabled = true;
bool               eq_only     = false;

mt::BandRanges Ranges()
{
    auto hz = [](ParamId id, bool hi) {
        const core::ParamDef& d = core::Def(id);
        return static_cast<double>(core::ToPhysical(id, hi ? d.max : d.min));
    };
    mt::BandRanges r;
    r.low_lo  = hz(ParamId::kLowFreq, false);
    r.low_hi  = hz(ParamId::kLowFreq, true);
    r.mid_lo  = hz(ParamId::kBellFreq, false);
    r.mid_hi  = hz(ParamId::kBellFreq, true);
    r.high_lo = hz(ParamId::kHighFreq, false);
    r.high_hi = hz(ParamId::kHighFreq, true);
    return r;
}

void RunFit(uint32_t now, const float* live)
{
    switch(fit)
    {
        case Fit::kIdle: return;
        case Fit::kWaiting:
        {
            const mt::KnobTarget& low = targets.t[mt::kTargetLow];
            if(live == nullptr || !target.valid || !low.has || low.measuring)
                return;
            float diff[kCols];
            bool  valid[kCols];
            if(!mt::Rolling::ToneDiff(target, live, diff, valid))
                return;
            band_fit.Start(diff, valid, solved_bands, solved_gains, Ranges(), mt::Rolling::kToneRange);
            fit = Fit::kSearching;
            return;
        }
        case Fit::kSearching:
        {
            if(!band_fit.Step())
                return;
            const mt::ToneBands b     = band_fit.Result();
            const double        hz[3] = {b.low_hz, b.mid_hz, b.high_hz};
            std::printf("%6.1fs  band fit: residual %.2f -> %.2f dB: LOW %.0f MID %.0f HIGH %.0f Hz\n", now / 1000.0,
                        band_fit.StartRms(), band_fit.ResultRms(), hz[0], hz[1], hz[2]);
            for(int k = 0; k < 3; ++k)
            {
                glide_from[k] = glide_last[k] = store.Get(kFreqParam[k]);
                glide_to[k] = core::Clamp(kFreqParam[k], core::ToRaw(kFreqParam[k], static_cast<float>(hz[k])));
                glide_on[k] = glide_to[k] != glide_from[k];
            }
            glide_start = glide_tick = now;
            fit                      = Fit::kGliding;
            return;
        }
        case Fit::kGliding:
        {
            if(now - glide_tick < kGlideTickMs)
                return;
            glide_tick    = now;
            const float x = static_cast<float>(now - glide_start) / static_cast<float>(kGlideMs);
            const float t = x >= 1.0f ? 1.0f : x * x * (3.0f - 2.0f * x);
            bool        any = false;
            for(int k = 0; k < 3; ++k)
            {
                if(!glide_on[k])
                    continue;
                const int32_t raw =
                    glide_from[k] + static_cast<int32_t>(std::lround(t * static_cast<float>(glide_to[k] - glide_from[k])));
                if(raw != glide_last[k])
                    store.Edit(kFreqParam[k], raw);
                glide_last[k] = raw;
                any           = any || raw != glide_to[k];
            }
            if(!any || x >= 1.0f)
                fit = Fit::kIdle;
            return;
        }
    }
}

void Solve(uint32_t now, const float* live)
{
    store.Snapshot(set);
    const EngineParams e = core::ToEngine(set, core::FromPositions(knob));
    mt::SolveIn        in;
    in.now_ms         = now;
    in.target         = &target;
    in.live           = live;
    in.bands.low_hz   = e.eq.low_hz;
    in.bands.mid_hz   = e.eq.bell_hz;
    in.bands.mid_q    = e.eq.bell_q;
    in.bands.high_hz  = e.eq.high_hz;
    in.gains.low      = e.eq.low_db;
    in.gains.mid      = e.eq.bell_db;
    in.gains.high     = e.eq.high_db;
    in.gains.tilt     = e.eq.tilt_db;
    solved_bands      = in.bands;
    solved_gains      = in.gains;
    if(correct)
    {
        eq_avg.Update(in.bands, in.gains, 0.25f, 8.0f);
        if(live != nullptr)
        {
            eq_avg.Correct(live, in.bands, in.gains, corrected);
            in.live = corrected;
        }
    }
    in.lim_drive      = e.limiter.drive_db;
    in.ceiling_db     = e.limiter.ceiling_db;
    in.lim_release_ms = e.limiter.release_ms;
    in.comp_drive     = core::ToPhysical(ParamId::kCompDrive, core::SlotRaw(core::kKnobSlots[core::kK6],
                                                                            set.Get(ParamId::kCompDrive), knob[core::kK6]));
    in.balance        = set.Physical(ParamId::kCompBalance);
    in.ratio          = set.Physical(core::BandId(ParamId::kCompRatio, 1));
    in.width          = e.width;
    in.in_db          = core::InDb(set.Get(ParamId::kInTrim), knob[core::kMiniL]);
    for(int i = 0; i < mt::kNumTargets; ++i)
    {
        const int     k = kTargetKnob[i];
        const int32_t r = set.Get(kTargetParam[i]);
        const float   d = knob[k] - knob_seen[k];
        in.moving[i]    = d > 0.01f || d < -0.01f || r != raw_seen[i];
        raw_seen[i]     = r;
    }
    for(int i = 0; i < mt::kNumTargets; ++i)
        knob_seen[kTargetKnob[i]] = knob[kTargetKnob[i]];
    in.limit = now - limit_ms >= 1000;
    if(in.limit)
        limit_ms = now;
    rolling.Solve(in, targets);
}

// ui.h ApplyMatch
int ApplyMatch()
{
    struct M
    {
        int  target, knob;
        bool shift;
    };
    static constexpr M kM[] = {{mt::kTargetLow, core::kK3, false},   {mt::kTargetMid, core::kK4, false},
                               {mt::kTargetHigh, core::kK5, false},  {mt::kTargetTilt, core::kK5, true},
                               {mt::kTargetComp, core::kK6, false},  {mt::kTargetBalance, core::kK6, true},
                               {mt::kTargetWidth, core::kK8, false}, {mt::kTargetLimit, core::kMiniR, false}};
    int n = 0;
    for(const M& x : kM)
    {
        const mt::KnobTarget& k = targets.t[x.target];
        if(!k.has || k.measuring)
            continue;
        const core::KnobSlot& s  = core::kKnobSlots[x.knob];
        const ParamId         id = x.shift ? s.shift : s.id;
        const core::ParamDef& d  = core::Def(id);
        int32_t               b  = static_cast<int32_t>(std::lround(k.value / d.a));
        if(!x.shift)
            b -= static_cast<int32_t>(std::lround(static_cast<float>(d.knob_range) * (knob[x.knob] + s.offset)));
        store.Edit(id, core::Clamp(id, b));
        ++n;
    }
    return n;
}

void PrintState(double t)
{
    auto tg = [](int i) {
        static char buf[8][24];
        static int  r = 0;
        char*       b = buf[r++ & 7];
        const auto& k = targets.t[i];
        if(!k.has)
            std::snprintf(b, 24, "  --  ");
        else
            std::snprintf(b, 24, "%+5.1f%s", double(k.value), k.measuring ? "m" : (k.reachable ? " " : "!"));
        return b;
    };
    store.Snapshot(set);
    const EngineParams e = core::ToEngine(set, core::FromPositions(knob));
    std::printf("%6.1fs  tgt TILT %s LOW %s MID %s HIGH %s LIM %s | EQ tilt %+5.1f low %+5.1f@%3.0f mid %+5.1f@%4.0f "
                "high %+5.1f@%5.0f lim %4.1f\n",
                t, tg(mt::kTargetTilt), tg(mt::kTargetLow), tg(mt::kTargetMid), tg(mt::kTargetHigh),
                tg(mt::kTargetLimit), double(e.eq.tilt_db), double(e.eq.low_db), double(e.eq.low_hz),
                double(e.eq.bell_db), double(e.eq.bell_hz), double(e.eq.high_db), double(e.eq.high_hz),
                double(e.limiter.drive_db));
}

// The residual between the target and the live average (as ToneDiff), over 40 Hz-12 kHz and
// over everything; and the difference at octave points.
void PrintResidual(const char* what)
{
    if(!have_avg)
        return;
    float diff[kCols];
    bool  valid[kCols];
    if(!mt::Rolling::ToneDiff(target, avg, diff, valid))
        return;
    double s = 0, sa = 0;
    int    n = 0, na = 0;
    for(int c = 0; c < kCols; ++c)
    {
        if(!valid[c])
            continue;
        const double hz = core::ScopeColumnHz(c);
        sa += double(diff[c]) * diff[c], ++na;
        if(hz >= 40 && hz <= 12000)
            s += double(diff[c]) * diff[c], ++n;
    }
    std::printf("        %s: target minus OUT rms %.2f dB (40 Hz-12 kHz), %.2f dB (all valid columns)\n         at",
                what, std::sqrt(s / std::max(n, 1)), std::sqrt(sa / std::max(na, 1)));
    for(double hz : {20.0, 31.5, 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 12000.0, 16000.0, 18000.0,
                     20000.0})
    {
        const int c = std::min(kCols - 1, std::max(0, int(std::lround(127.0 * std::log10(hz / 20.0) / 3.0))));
        std::printf(" %g:%+.0f%s", hz, double(diff[c]), valid[c] ? "" : "x");
    }
    std::printf("\n");
}

int FindTarget(const std::string& name)
{
    for(int k = 0; k < core::kNumRefTargets; ++k)
        if(name == core::kRefTargets[k].name)
            return k;
    return -1;
}
} // namespace

int main(int argc, char** argv)
{
    if(argc < 3)
    {
        std::fprintf(stderr, "usage: match_sim IN.wav TARGET [--preset N] [--from S] [--len S] [--match S,S] [--out W]\n");
        return 2;
    }
    const std::string in_path = argv[1], tname = argv[2];
    int               preset = 1;
    double            from = -1, len = 60;
    std::vector<double> presses = {20, 35, 50};
    std::string       out_path;
    for(int i = 0; i < core::kNumKnobs; ++i)
        knob[i] = 0.5f;
    knob[core::kK6] = 0.0f, knob[core::kK7] = 0.0f, knob[core::kMiniR] = 0.0f, knob[core::kK1] = 0.0f,
    knob[core::kK2] = 0.0f;
    knob[core::kMiniL] = 0.75f;
    for(int i = 3; i < argc; ++i)
    {
        const std::string a = argv[i];
        if(a == "--preset" && i + 1 < argc)
            preset = std::atoi(argv[++i]);
        else if(a == "--from" && i + 1 < argc)
            from = std::atof(argv[++i]);
        else if(a == "--len" && i + 1 < argc)
            len = std::atof(argv[++i]);
        else if(a == "--out" && i + 1 < argc)
            out_path = argv[++i];
        else if(a == "--eqonly")
            eq_only = true;
        else if(a == "--nocorrect")
            correct = false;
        else if(a == "--nofit")
            fit_enabled = false;
        else if(a == "--match" && i + 1 < argc)
        {
            presses.clear();
            std::string s = argv[++i];
            size_t      p = 0;
            while(p < s.size())
            {
                presses.push_back(std::atof(s.c_str() + p));
                const size_t q = s.find(',', p);
                if(q == std::string::npos)
                    break;
                p = q + 1;
            }
        }
        else if(a == "--knob" && i + 1 < argc)
        {
            const std::string kv = argv[++i];
            const size_t      eq = kv.find('=');
            const std::string k  = kv.substr(0, eq);
            const float       v  = float(std::atof(kv.c_str() + eq + 1));
            for(int j = 0; j < core::kNumKnobs; ++j)
                if(k == core::kKnobSlots[j].tag)
                    knob[j] = v;
        }
    }
    host::Wav   w;
    std::string err;
    if(!host::ReadWav(in_path.c_str(), w, err))
    {
        std::fprintf(stderr, "%s: %s\n", in_path.c_str(), err.c_str());
        return 1;
    }
    const int tk = FindTarget(tname);
    if(tk < 0)
    {
        std::fprintf(stderr, "no target %s\n", tname.c_str());
        return 1;
    }
    const double dur = double(w.l.size()) / 48000.0;
    if(from < 0)
        from = std::max(0.0, std::min(0.25 * dur, dur - len));
    const size_t a = size_t(from * 48000), b = std::min(w.l.size(), a + size_t(len * 48000));

    store.Defaults();
    {
        core::ParamSet ps;
        store.Snapshot(ps);
        if(preset >= 1 && preset <= core::kFactoryPresets)
            core::LoadFactory(preset - 1, ps);
        store.Apply(ps);
        if(eq_only)
        {
            store.Set(ParamId::kCompOn, 0);
            store.Set(ParamId::kSatOn, 0);
            store.Set(ParamId::kLimOn, 0);
        }
    }
    eng.Init();
    store.Snapshot(set);
    eng.Set(core::ToEngine(set, core::FromPositions(knob)));
    eng.Snap();
    spectrum.Init(48000.0f);
    spectrum.SetFall(store.Physical(ParamId::kScopeFall));
    spectrum.SetAverage(8.0f);
    rolling.Clear();
    target = core::RefTarget(tk, core::Target()); // a factory preset has no target: no GR
    if(fit_enabled)
        fit = Fit::kWaiting;
    std::printf("IN %s from %.0f s, preset F%d %s, target %s (level %.1f PLR %.1f)\n", in_path.c_str(), from, preset,
                core::kFactory[preset - 1].name, tname.c_str(), core::kRefTargets[tk].level / 10.0,
                core::kRefTargets[tk].plr / 10.0);

    uint32_t           edits_seen = store.Edits();
    std::vector<float> ol, orr;
    size_t             press = 0;
    uint32_t           solved_ms = 0;
    double             next_print = 0;
    for(size_t i = a; i + 48 <= b; i += 48)
    {
        const uint32_t now = uint32_t(std::lround(double(i - a) / 48.0));
        if(store.Edits() != edits_seen)
        {
            edits_seen = store.Edits();
            store.Snapshot(set);
            eng.Set(core::ToEngine(set, core::FromPositions(knob)));
        }
        float        l[48], r[48];
        const float* src[2] = {&w.l[i], &w.r[i]};
        float*       dst[2] = {l, r};
        EngineMeters m;
        eng.Process(src, dst, 48, m);
        mt::Window win;
        if(wsum.Add(m.sums, m.band_gr_db, m.glitch_playing, win))
            rolling.Push(win);
        float mono[48];
        for(int j = 0; j < 48; ++j)
            mono[j] = core::ScopeMix(0, l[j], r[j]);
        if(spectrum.Push(mono, 48))
        {
            for(int c = 0; c < kCols; ++c)
                avg[c] = spectrum.Average(c);
            have_avg = true;
        }
        ol.insert(ol.end(), l, l + 48);
        orr.insert(orr.end(), r, r + 48);
        const float* live = have_avg ? avg : nullptr;
        if(now - solved_ms >= 250)
        {
            solved_ms = now;
            Solve(now, live);
        }
        RunFit(now, (correct && live) ? corrected : live);
        if(press < presses.size() && now >= uint32_t(presses[press] * 1000))
        {
            PrintState(now / 1000.0);
            PrintResidual("before MATCH");
            const int n = ApplyMatch();
            std::printf("%6.1fs  MATCH (%d set)\n", now / 1000.0, n);
            ++press;
            PrintState(now / 1000.0);
        }
        if(now / 1000.0 >= next_print)
        {
            PrintState(now / 1000.0);
            next_print += 2.5;
        }
    }
    PrintResidual("end");
    if(!out_path.empty())
    {
        host::Wav o;
        o.l = ol;
        o.r = orr;
        host::WriteWav(out_path.c_str(), o, true);
    }
    return 0;
}
