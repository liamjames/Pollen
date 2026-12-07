// Pollen core: the factory presets, F1-F8. Platform-free.
//
// Whole-mix starting points, read-only, in the firmware. Written in physical units and
// converted to raw steps when loaded (ToRaw), through the same path as a user preset:
// every value a preset holds starts at its default, then the preset's own values.
//
// These are first drafts, playable now (`render --preset punch`), tuned by ear at the very
// end (ROADMAP M9), after the hardware optimisations. LIVE's auto-glitch (CHANCE) joins in M6.
#pragma once
#include "core/params.h"
#include "core/settings.h"

namespace pollen::core
{
constexpr int kFactoryPresets = 8;

struct PresetValue
{
    ParamId id;
    float   value; // physical units; the index for switches
};

struct BandValues
{
    CharRaw character;
    float   threshold_db, ratio, knee_db, attack_ms, release_ms, makeup_db;
};

struct FactoryPreset
{
    const char*        name; // <= 7 characters (the PRESETS focus value)
    BandValues         band[kNumBands];
    const PresetValue* values;
    int                count;
};

namespace factory
{
    using P = ParamId;
    constexpr CharRaw V = CharRaw::kVca, F = CharRaw::kFet, O = CharRaw::kOpto;

    // Every factory preset starts here: a gentle chain with a true-peak limiter at -1 dBFS.
    inline constexpr PresetValue kBase[] = {
        {P::kHpf, 25.0f},      {P::kSatType, 0},    {P::kSatDrive, 3.0f}, {P::kCeiling, -1.0f},
        {P::kLimDrive, 3.0f},  {P::kLookahead, 2.0f}, {P::kLimRelMode, 1}, {P::kTruePeak, 2},
    };

    inline constexpr PresetValue kClean[] = {{P::kSatOn, 0}, {P::kLimDrive, 1.0f}};
    inline constexpr PresetValue kGlue[]  = {{P::kLowGain, 0.5f}, {P::kLowFreq, 80.0f}};
    inline constexpr PresetValue kPunch[] = {
        {P::kLowGain, 1.5f}, {P::kLowFreq, 80.0f}, {P::kSatDrive, 4.0f}, {P::kLimDrive, 4.0f}};
    inline constexpr PresetValue kWarm[] = {
        {P::kLowGain, 1.0f},  {P::kLowFreq, 120.0f}, {P::kHighGain, -1.0f}, {P::kHighFreq, 10000.0f},
        {P::kSatType, 2},     {P::kSatDrive, 6.0f},  {P::kSatMix, 0.7f}};
    inline constexpr PresetValue kBright[] = {
        {P::kHighGain, 2.5f}, {P::kHighFreq, 10000.0f}, {P::kBellGain, -1.0f}, {P::kBellFreq, 300.0f},
        {P::kBellQ, 0.7f}};
    inline constexpr PresetValue kLoud[] = {
        {P::kSatDrive, 6.0f}, {P::kLimDrive, 8.0f}, {P::kCeiling, -0.5f}};
    inline constexpr PresetValue kSplit[] = {{P::kSatDrive, 4.0f}, {P::kLimDrive, 4.0f}};
    inline constexpr PresetValue kLive[]  = {{P::kScHpf, 100.0f}, {P::kLimDrive, 5.0f}};

    template <int N>
    constexpr int Count(const PresetValue (&)[N])
    {
        return N;
    }
} // namespace factory

inline constexpr FactoryPreset kFactory[kFactoryPresets] = {
    {"CLEAN",
     {{factory::V, -18, 1.5f, 12, 30, 200, 1}, {factory::V, -18, 1.5f, 12, 30, 200, 1},
      {factory::V, -18, 1.5f, 12, 30, 200, 1}},
     factory::kClean, factory::Count(factory::kClean)},
    {"GLUE",
     {{factory::V, -22, 2, 9, 30, 300, 3}, {factory::V, -22, 2, 9, 30, 200, 3}, {factory::V, -22, 2, 9, 30, 150, 3}},
     factory::kGlue, factory::Count(factory::kGlue)},
    {"PUNCH",
     {{factory::F, -20, 4, 6, 30, 100, 3}, {factory::F, -20, 4, 6, 20, 80, 3}, {factory::F, -20, 4, 6, 20, 80, 3}},
     factory::kPunch, factory::Count(factory::kPunch)},
    {"WARM",
     {{factory::O, -24, 3, 9, 10, 300, 4}, {factory::O, -24, 3, 9, 10, 250, 4}, {factory::O, -24, 3, 9, 10, 250, 4}},
     factory::kWarm, factory::Count(factory::kWarm)},
    {"BRIGHT",
     {{factory::V, -22, 3, 6, 20, 200, 3}, {factory::V, -22, 3, 6, 15, 150, 3}, {factory::F, -22, 3, 6, 5, 60, 3}},
     factory::kBright, factory::Count(factory::kBright)},
    {"LOUD",
     {{factory::V, -26, 4, 6, 10, 150, 5}, {factory::F, -26, 4, 6, 10, 100, 5}, {factory::F, -26, 4, 6, 5, 80, 5}},
     factory::kLoud, factory::Count(factory::kLoud)},
    {"SPLIT",
     {{factory::O, -22, 3, 9, 20, 300, 3}, {factory::V, -22, 2.5f, 6, 15, 150, 3}, {factory::F, -22, 4, 6, 3, 60, 3}},
     factory::kSplit, factory::Count(factory::kSplit)},
    {"LIVE",
     {{factory::V, -20, 2, 9, 15, 150, 3}, {factory::V, -20, 2, 9, 15, 150, 3}, {factory::V, -20, 2, 9, 15, 150, 3}},
     factory::kLive, factory::Count(factory::kLive)},
};

// Loads factory preset `index` (0-7, F1-F8) over `p`: the sound only; the rest of `p`
// (SYSTEM, UI state) is untouched.
inline void LoadFactory(int index, ParamSet& p)
{
    const FactoryPreset& f = kFactory[index];
    PresetDefaults(p);
    for(const PresetValue& v : factory::kBase)
        p.SetPhysical(v.id, v.value);
    for(int b = 0; b < kNumBands; ++b)
    {
        const BandValues& bv = f.band[b];
        p.Set(BandId(ParamId::kCompChar, b), static_cast<int32_t>(bv.character));
        p.SetPhysical(BandId(ParamId::kCompThresh, b), bv.threshold_db);
        p.SetPhysical(BandId(ParamId::kCompRatio, b), bv.ratio);
        p.SetPhysical(BandId(ParamId::kCompKnee, b), bv.knee_db);
        p.SetPhysical(BandId(ParamId::kCompAttack, b), bv.attack_ms);
        p.SetPhysical(BandId(ParamId::kCompRelease, b), bv.release_ms);
        p.SetPhysical(BandId(ParamId::kCompMakeup, b), bv.makeup_db);
    }
    for(int i = 0; i < f.count; ++i)
        p.SetPhysical(f.values[i].id, f.values[i].value);
}

} // namespace pollen::core
