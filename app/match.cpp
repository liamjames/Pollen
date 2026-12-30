// Pollen firmware: the rolling targets (docs/plans/TARGETS.md, Rolling targets; core/match.h).
//
// The callback sums its blocks into 5 ms windows (core::match::WindowSum) and pushes them
// into match_ring. The main loop's RunMatch keeps the last 8 s of programme
// (core::match::Rolling), solves the targets four times a second (LIMIT, the dearest, once
// a second) and hands them to the UI. The target is a preset's, or one of the built-in
// reference targets (MATCH -> TARGET, core/ref_targets.h), which keeps the preset's gain
// reduction for COMP (ChooseRefTarget).
//
// Memory: the ring and the rolling state are in the D2 SRAM (POLLEN_D2_BSS): DTCM is full.
// NOLOAD sections aren't zeroed at power-up: InitMatch clears them.
#include <cmath>
#include <cstring>
#include "app/app.h"
#include "core/engine_map.h"
#include "core/match.h"
#include "core/target.h"
#include "ui/ui.h"

namespace pollen::app
{
POLLEN_D2_BSS MatchRing match_ring;
volatile float          cv_diff_db[3] = {};

namespace
{
    using core::ParamId;
    namespace mt = core::match;

    POLLEN_D2_BSS mt::Rolling       rolling;
    POLLEN_D2_BSS core::Target      target;
    POLLEN_D2_BSS core::Target      preset_target; // the last preset's: COMP's gain reduction
    POLLEN_D2_BSS core::ParamSet    set; // the store, for the solvers' "now"
    POLLEN_D2_BSS mt::Targets       targets;
    POLLEN_D2_BSS float             knob_seen[core::kNumKnobs];
    POLLEN_D2_BSS int32_t           raw_seen[mt::kNumTargets];
    uint32_t                        solved_ms = 0, limit_ms = 0;
    POLLEN_D2_BSS mt::ToneBands     solved_bands; // the EQ as the last solve saw it
    POLLEN_D2_BSS mt::ToneGains     solved_gains;
    // What the analyser's average holds of the EQ, and the average as if it held the EQ as
    // set now (mt::EqAverage): the tone targets and the band fit work on that.
    POLLEN_D2_BSS mt::EqAverage     eq_avg;
    POLLEN_D2_BSS float             corrected[core::ScopeData::kColumns];
    uint32_t                        eq_avg_ms = 0;

    // The band fit (the user, 2026-12-13): a new target sends LOW FREQ, MID FREQ and HIGH
    // FREQ drifting to where the bands best fit it, over kGlideMs. Waits for the tone
    // targets (3 s of programme), searches a candidate per main-loop pass (mt::BandFit,
    // about a second in all), then glides each frequency's raw value along a smoothstep.
    // A frequency the hand moves meanwhile is left to the hand.
    enum class Fit : uint8_t
    {
        kIdle,
        kWaiting,
        kSearching,
        kGliding,
    };
    constexpr uint32_t kGlideMs = 3000, kGlideTickMs = 40;
    constexpr ParamId  kFreqParam[3] = {ParamId::kLowFreq, ParamId::kBellFreq, ParamId::kHighFreq};
    POLLEN_D2_BSS mt::BandFit band_fit;
    Fit                       fit = Fit::kIdle;
    uint32_t                  glide_start = 0, glide_tick = 0;
    int32_t                   glide_from[3], glide_to[3], glide_last[3];
    bool                      glide_on[3];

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
                float diff[core::ScopeData::kColumns];
                bool  valid[core::ScopeData::kColumns];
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
                const mt::ToneBands b    = band_fit.Result();
                const double        hz[3] = {b.low_hz, b.mid_hz, b.high_hz};
                for(int k = 0; k < 3; ++k)
                {
                    glide_from[k] = glide_last[k] = store.Get(kFreqParam[k]);
                    glide_to[k]   = core::Clamp(kFreqParam[k], core::ToRaw(kFreqParam[k], static_cast<float>(hz[k])));
                    glide_on[k]   = glide_to[k] != glide_from[k];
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
                    if(store.Get(kFreqParam[k]) != glide_last[k]) // the hand took it
                    {
                        glide_on[k] = false;
                        continue;
                    }
                    const int32_t raw = glide_from[k]
                                        + static_cast<int32_t>(std::lround(t * static_cast<float>(glide_to[k] - glide_from[k])));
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

    // The parameter each target moves, for "the control moved" (its BASE, or the knob).
    constexpr ParamId kTargetParam[mt::kNumTargets] = {ParamId::kLowGain,   ParamId::kBellGain,    ParamId::kHighGain,
                                                       ParamId::kTilt,      ParamId::kCompDrive,   ParamId::kCompBalance,
                                                       ParamId::kLimDrive,  ParamId::kWidth,       ParamId::kInTrim};
    constexpr int kTargetKnob[mt::kNumTargets] = {core::kK3, core::kK4, core::kK5,    core::kK5,   core::kK6,
                                                  core::kK6, core::kMiniR, core::kK8, core::kMiniL};

    void Solve(uint32_t now, const core::Meters& m, const float* live)
    {
        store.Snapshot(set);
        const EngineParams e = core::ToEngine(set, core::FromPositions(m.knob));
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
        eq_avg.Update(in.bands, in.gains, eq_avg_ms != 0 ? 0.001f * static_cast<float>(now - eq_avg_ms) : 0.0f,
                      mt::Rolling::kSeconds);
        eq_avg_ms = now != 0 ? now : 1;
        if(live != nullptr)
        {
            eq_avg.Correct(live, in.bands, in.gains, corrected);
            in.live = corrected;
        }
        in.lim_drive      = e.limiter.drive_db;
        in.ceiling_db     = e.limiter.ceiling_db;
        in.lim_release_ms = e.limiter.release_ms;
        in.comp_drive     = core::ToPhysical(ParamId::kCompDrive,
                                             core::SlotRaw(core::kKnobSlots[core::kK6], set.Get(ParamId::kCompDrive), m.knob[core::kK6]));
        in.balance        = set.Physical(ParamId::kCompBalance);
        in.ratio          = set.Physical(core::BandId(ParamId::kCompRatio, 1));
        in.width          = e.width;
        in.in_db          = core::InDb(set.Get(ParamId::kInTrim), m.knob[core::kMiniL]);
        for(int i = 0; i < mt::kNumTargets; ++i)
        {
            const int     k = kTargetKnob[i];
            const int32_t r = set.Get(kTargetParam[i]);
            const float   d = m.knob[k] - knob_seen[k];
            in.moving[i]    = d > 0.01f || d < -0.01f || r != raw_seen[i];
            raw_seen[i]     = r;
        }
        for(int i = 0; i < mt::kNumTargets; ++i)
            knob_seen[kTargetKnob[i]] = m.knob[kTargetKnob[i]];
        in.limit = now - limit_ms >= 1000;
        if(in.limit)
            limit_ms = now;
        rolling.Solve(in, targets);
    }

} // namespace

void InitMatch()
{
    match_ring.Clear();
    rolling.Clear();
    target        = core::Target();
    preset_target = core::Target();
    for(float& k : knob_seen)
        k = 0.0f;
    for(int32_t& r : raw_seen)
        r = 0;
    fit = Fit::kIdle;
    eq_avg.Reset();
    eq_avg_ms = 0;
}

void FitBands() { fit = Fit::kWaiting; }

core::Target& CurrentTarget() { return target; }

void SetTarget(const core::Target& t, int32_t from)
{
    target = t;
    if(from >= 1 && from <= core::kFactoryPresets + core::kUserSlots)
        preset_target = t;
    if(!store.Edit(ParamId::kUiTarget, t.valid ? from : 0))
        store.Touch(); // the same source again: still a new target to save
    SetScopeReference(0, t.valid, t.trace);
}

void BootTarget()
{
    const int32_t from = store.Get(ParamId::kUiTarget);
    if(!target.valid)
        store.Set(ParamId::kUiTarget, 0);
    else if((from >= 1 && from <= core::kFactoryPresets + core::kUserSlots) || from >= core::kTargetRef0)
        preset_target = target; // a reference track's carries the preset's gain reduction it was picked over
    SetScopeReference(0, target.valid, target.trace);
}

bool ChooseRefTarget(int k)
{
    if(k < 0) // NONE
    {
        SetTarget(core::Target(), 0);
        store.Edit(ParamId::kUiEdited, 1);
        fit = Fit::kIdle;
        return true;
    }
    if(k >= core::kNumRefTargets)
        return false;
    SetTarget(core::RefTarget(k, preset_target), core::kTargetRef0 + k);
    store.Edit(ParamId::kUiEdited, 1);
    FitBands(); // the EQ's frequencies drift to fit it
    return true;
}

void RunMatch(ui::Ui& ui, uint32_t now, const core::Meters& m, const float* live)
{
    mt::Window w;
    while(match_ring.Pop(w))
        rolling.Push(w);
    if(now - solved_ms >= 250)
    {
        solved_ms = now;
        Solve(now, m, live);
        ui.Targets(targets);
        float d[3] = {};
        if(target.valid)
            mt::Rolling::ToneBandDiffs(target, live, store.Physical(ParamId::kXoverLo),
                                       store.Physical(ParamId::kXoverHi), d);
        for(int b = 0; b < 3; ++b)
            cv_diff_db[b] = d[b];
    }
    RunFit(now, live != nullptr ? corrected : nullptr); // corrected by the last Solve (the first comes before any fit)
}

} // namespace pollen::app
