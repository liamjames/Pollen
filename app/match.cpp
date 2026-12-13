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
#include <cstring>
#include "app/app.h"
#include "core/engine_map.h"
#include "core/match.h"
#include "core/target.h"
#include "ui/ui.h"

namespace pollen::app
{
POLLEN_D2_BSS MatchRing match_ring;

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
}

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
        return true;
    }
    if(k >= core::kNumRefTargets)
        return false;
    SetTarget(core::RefTarget(k, preset_target), core::kTargetRef0 + k);
    store.Edit(ParamId::kUiEdited, 1);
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
    }
}

} // namespace pollen::app
