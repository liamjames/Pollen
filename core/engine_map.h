// Pollen core: parameter values -> the engine's settings. Platform-free.
//
// The one place where raw parameter steps become EngineParams. Knob parameters take
// their BASE plus the knob's contribution (ARCHITECTURE.md, Parameters):
//   value = clamp(BASE + knob x knob_range)
// with knob 0..1 unpatched (KnobInputs; all zero = the stored BASE values, which is what
// a host render of a preset hears).
#pragma once
#include "core/meters.h"
#include "core/params.h"
#include "dsp/engine.h"

namespace pollen::core
{
// The panel's knobs in panel order: Meters::knob, KnobInputs, the touch view and the
// KNOBS page all use it (docs/plans/TARGETS.md, the knob map, the user 2026-12-12).
enum Knob : int
{
    kK1,
    kK2,
    kK3,
    kK4,
    kK5,
    kK6,
    kK7,
    kK8,
    kMiniL,
    kMiniR,
    kNumKnobs
};

// IN on mini L (TARGETS.md, P9): silent under 2% of the travel, then -48 dB to unity at
// 80% (about two o'clock) and on to +12 dB fully clockwise, even dB steps along it. IN
// TRIM's BASE (SYSTEM, DETAIL) adds to it.
constexpr float kInSilentBelow = 0.02f, kInUnityAt = 0.8f;
constexpr float kInSilentDb    = -200.0f; // what InTaperDb gives for silence
inline float InTaperDb(float pos)
{
    if(pos < kInSilentBelow)
        return kInSilentDb;
    if(pos < kInUnityAt)
        return -48.0f * (kInUnityAt - pos) / (kInUnityAt - kInSilentBelow);
    return 12.0f * (pos > 1.0f ? 1.0f : pos - kInUnityAt) / (1.0f - kInUnityAt);
}
// Where mini L gives `db` (the target tick): 0 for anything under -48 dB.
inline float InTaperPos(float db)
{
    if(db <= -48.0f)
        return db <= -100.0f ? 0.0f : kInSilentBelow;
    if(db <= 0.0f)
        return kInUnityAt + db / 48.0f * (kInUnityAt - kInSilentBelow);
    return db >= 12.0f ? 1.0f : kInUnityAt + db / 12.0f * (1.0f - kInUnityAt);
}

// Knob positions 0..1 in panel order. Default: where each knob gives its BASE (the
// centred EQ and WIDTH at 0.5, mini L at unity), which is what a host render of a preset
// hears.
inline constexpr float kNeutral[kNumKnobs] = {0.0f, 0.0f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f, 0.5f, kInUnityAt, 0.0f};
struct KnobInputs
{
    float pos[kNumKnobs];
    KnobInputs()
    {
        for(int k = 0; k < kNumKnobs; ++k)
            pos[k] = kNeutral[k];
    }
    float operator[](int k) const { return pos[k]; }
    float& operator[](int k) { return pos[k]; }
};

// BASE plus a knob's contribution, in raw steps.
inline int32_t KnobRaw(ParamId id, int32_t base, float knob)
{
    const float k = static_cast<float>(Def(id).knob_range) * knob;
    return Clamp(id, base + static_cast<int32_t>(std::lround(k)));
}
inline int32_t WithKnob(const ParamSet& p, ParamId id, float knob) { return KnobRaw(id, p.Get(id), knob); }

// What each knob moves, and what it moves with SHIFT held (the left encoder down). The
// primary is BASE + (position + offset) x knob_range: the EQ gains and WIDTH are centred
// on their BASE (-0.5). A shift parameter moves its BASE by the knob's travel, relative,
// so nothing jumps (core/shift.h). IN is mini L's taper (InTaperDb) on IN TRIM's BASE.
struct KnobSlot
{
    const char* tag;   // the touch view's header tag
    const char* label; // and its name
    ParamId     id;
    float       offset;
    ParamId     shift;       // ParamId::kCount: none
    const char* shift_label; // the touch view's name with SHIFT held
};
inline constexpr KnobSlot kKnobSlots[] = {
    {"K1", "TYPE", ParamId::kGlitchType, 0.0f, ParamId::kGlitchGrid, "GRID"},
    {"K2", "VARIATION", ParamId::kGlitchVariation, 0.0f, ParamId::kGlitchDecay, "DECAY"},
    {"K3", "LOW", ParamId::kLowGain, -0.5f, ParamId::kHpf, "HPF"},
    {"K4", "MID", ParamId::kBellGain, -0.5f, ParamId::kBellFreq, "MID FREQ"},
    {"K5", "HIGH", ParamId::kHighGain, -0.5f, ParamId::kTilt, "TILT"},
    {"K6", "COMP", ParamId::kCompDrive, 0.0f, ParamId::kCompBalance, "BALANCE"},
    {"K7", "SAT DRIVE", ParamId::kSatDrive, 0.0f, ParamId::kSatMix, "SAT MIX"},
    {"K8", "WIDTH", ParamId::kWidth, -0.5f, ParamId::kGlitchTone, "GLT FILTER"},
    {"ML", "IN", ParamId::kInTrim, 0.0f, ParamId::kCount, ""},
    {"MR", "LIMIT", ParamId::kLimDrive, 0.0f, ParamId::kCount, ""},
};
constexpr int kNumKnobSlots = static_cast<int>(sizeof(kKnobSlots) / sizeof(kKnobSlots[0]));
static_assert(kNumKnobSlots == kNumKnobs && kNumKnobSlots == Meters::kKnobs, "one Meters::knob per knob");
inline constexpr int kKnobPanel[kNumKnobSlots] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9}; // the panel's order (the KNOBS page)

// A shift parameter's raw steps per full turn of its knob: the knob's travel covers the
// parameter's whole range.
inline int32_t ShiftRange(ParamId id) { return Def(id).max - Def(id).min; }

// TYPE's positions: the ten types, then RANDOM.
constexpr int32_t kTypePositions = dsp::glitch::kNumTypes + 1;
constexpr int32_t kTypeRandom    = dsp::glitch::kNumTypes;
inline int32_t    TypeSteps(float pos)
{
    return static_cast<int32_t>(std::lround(static_cast<float>(kTypePositions - 1) * dsp::Clamp(pos, 0.0f, 1.0f)));
}

// What a knob gives: BASE plus the knob, in raw steps. K1 wraps through the ten types and
// RANDOM (core::ToGlitch); IN is in dB (InDb); the rest clamp.
inline int32_t SlotRaw(const KnobSlot& s, int32_t base, float pos)
{
    if(s.id == ParamId::kGlitchType)
        return (base + TypeSteps(pos)) % kTypePositions;
    if(s.id == ParamId::kInTrim)
    {
        const float db = InTaperDb(pos);
        return db <= kInSilentDb ? Def(s.id).min : Clamp(s.id, base + static_cast<int32_t>(std::lround(db * 10.0f)));
    }
    return KnobRaw(s.id, base, pos + s.offset);
}
// IN's gain in dB (BASE plus mini L), kInSilentDb when silent.
inline float InDb(int32_t base, float pos)
{
    const float db = InTaperDb(pos);
    return db <= kInSilentDb ? kInSilentDb : ToPhysical(ParamId::kInTrim, base) + db;
}

// Knob positions (0..1, as Meters::knob holds them) from the knob readings.
inline void KnobPositions(const KnobInputs& k, float (&pos)[Meters::kKnobs])
{
    for(int i = 0; i < kNumKnobs; ++i)
        pos[i] = k.pos[i];
}
inline KnobInputs FromPositions(const float (&pos)[Meters::kKnobs])
{
    KnobInputs k;
    for(int i = 0; i < kNumKnobs; ++i)
        k.pos[i] = pos[i];
    return k;
}

// GRID and LENGTH in beats; BAR is BAR LEN's beats.
inline double GridBeats(int32_t raw, int bar)
{
    // 1/64 ... 1/2D in whole notes x 4, then the bar
    static constexpr double kBeats[] = {1.0 / 16, 1.0 / 12, 3.0 / 32, 1.0 / 8, 1.0 / 6, 3.0 / 16,
                                        1.0 / 4,  1.0 / 3,  3.0 / 8,  1.0 / 2, 2.0 / 3, 3.0 / 4,
                                        1.0,      4.0 / 3,  3.0 / 2,  2.0,     3.0};
    constexpr int32_t       kNotes   = static_cast<int32_t>(sizeof(kBeats) / sizeof(kBeats[0]));
    raw = Clamp(ParamId::kGlitchGrid, raw);
    return raw < kNotes ? kBeats[raw] : static_cast<double>(bar);
}
inline double LengthBeats(int32_t raw, int bar)
{
    switch(Clamp(ParamId::kGlitchLength, raw))
    {
        case 0: return 0.25;
        case 1: return 0.5;
        case 2: return 1.0;
        case 3: return 2.0;
        case 4: return static_cast<double>(bar);
        case 5: return 2.0 * bar;
        default: break;
    }
    return 4.0 * bar;
}

// The glitch's settings (TARGETS.md, The glitch, held): FREEZE held plays it, so always
// MOMENT, no CHANCE; K1 TYPE (RANDOM its last position), K2 VARIATION; SHIFT + K2 DECAY
// then PITCH, SHIFT + K8 the GLITCH FILTER; GRID and QUANTISE from their BASEs. The
// type's recipe fixes the rest (MIX MODE, CRUSH). M6's page settings that went (TRIGGER,
// LENGTH, CHANCE, RANDOM, MIX MODE, SMOOTH, FILTER, FILTER AMT, CRUSH) keep their
// ParamIds as storage keys and are ignored.
inline dsp::glitch::GlitchSettings ToGlitch(const ParamSet& p, const KnobInputs& knobs = {})
{
    const int bar = static_cast<int>(p.Get(ParamId::kBarLen));

    dsp::glitch::GlitchSettings g;
    g.schedule.grid_beats   = GridBeats(p.Get(ParamId::kGlitchGrid), bar);
    g.schedule.length_beats = GridBeats(p.Get(ParamId::kGlitchGrid), bar); // a tap: one repeat
    g.schedule.trigger      = dsp::glitch::Trigger::kMoment;
    g.schedule.quantise = static_cast<dsp::glitch::Quantise>(Clamp(ParamId::kGlitchQuantise, p.Get(ParamId::kGlitchQuantise)));
    g.schedule.chance   = 0.0f;

    const int32_t t = SlotRaw(kKnobSlots[kK1], p.Get(ParamId::kGlitchType), knobs[kK1]);
    g.type          = static_cast<dsp::glitch::Type>(t == kTypeRandom ? 0 : t);
    g.random        = t == kTypeRandom ? 1.0f : 0.0f;
    g.variation     = ToPhysical(ParamId::kGlitchVariation, WithKnob(p, ParamId::kGlitchVariation, knobs[kK2]));
    g.smooth_ms     = 2.0f;

    // DECAY to 100%, then DECAY full and PITCH down to -12 st at 200%
    const float d = p.Physical(ParamId::kGlitchDecay);
    g.decay       = d < 1.0f ? d : 1.0f;
    g.pitch_st    = d > 1.0f ? -12.0f * (d - 1.0f) : 0.0f;

    // the GLITCH FILTER: centred off, left a low-pass closing each repeat, right a high-pass opening
    const float tone = p.Physical(ParamId::kGlitchTone);
    g.filter         = tone < 0.0f ? dsp::glitch::Filter::kLp : tone > 0.0f ? dsp::glitch::Filter::kHp : dsp::glitch::Filter::kOff;
    g.filter_amt     = std::fabs(tone);
    g.crush          = 0.0f;
    g.mix            = dsp::glitch::MixMode::kInsert;
    return g;
}

inline dsp::CompCharacter ToCharacter(int32_t raw)
{
    switch(static_cast<CharRaw>(raw))
    {
        case CharRaw::kFet: return dsp::CompCharacter::kFet;
        case CharRaw::kOpto: return dsp::CompCharacter::kOpto;
        case CharRaw::kVca: break;
    }
    return dsp::CompCharacter::kVca;
}

inline EngineParams ToEngine(const ParamSet& p, const KnobInputs& knobs = {})
{
    auto ph  = [&](ParamId id) { return p.Physical(id); };
    auto on  = [&](ParamId id) { return p.Get(id) != 0; };
    auto knb = [&](ParamId id, float k) { return ToPhysical(id, WithKnob(p, id, k)); };

    EngineParams e;
    e.trim_db = InDb(p.Get(ParamId::kInTrim), knobs[kMiniL]);
    e.out_db  = ph(ParamId::kOutput);
    e.gate.on           = !IsOff(ParamId::kGate, p.Get(ParamId::kGate));
    e.gate.threshold_db = e.gate.on ? ph(ParamId::kGate) : -70.0f;
    e.bypass  = on(ParamId::kBypass);

    e.glitch_bypass = false; // FREEZE held is the glitch: nothing to switch (TARGETS.md)
    e.glitch        = ToGlitch(p, knobs);

    e.eq_bypass  = !on(ParamId::kEqOn);
    e.eq.hpf_on  = !IsOff(ParamId::kHpf, p.Get(ParamId::kHpf));
    e.eq.hpf_hz  = e.eq.hpf_on ? ph(ParamId::kHpf) : ToPhysical(ParamId::kHpf, Def(ParamId::kHpf).min + 1);
    e.eq.hpf_24db = p.Get(ParamId::kHpfSlope) == 1;
    e.eq.low_db   = knb(ParamId::kLowGain, knobs[kK3] - 0.5f);
    e.eq.low_hz   = ph(ParamId::kLowFreq);
    e.eq.bell_db  = knb(ParamId::kBellGain, knobs[kK4] - 0.5f);
    e.eq.bell_hz  = ph(ParamId::kBellFreq);
    e.eq.bell_q   = ph(ParamId::kBellQ);
    e.eq.high_db  = knb(ParamId::kHighGain, knobs[kK5] - 0.5f);
    e.eq.high_hz  = ph(ParamId::kHighFreq);
    e.eq.tilt_db  = ph(ParamId::kTilt);

    e.comp_bypass = !on(ParamId::kCompOn);
    for(int b = 0; b < kNumBands; ++b)
    {
        auto  id     = [&](ParamId first) { return BandId(first, b); };
        auto& band   = e.comp.band[b];
        band.character       = ToCharacter(p.Get(id(ParamId::kCompChar)));
        band.comp.threshold_db = ph(id(ParamId::kCompThresh));
        band.comp.ratio        = ph(id(ParamId::kCompRatio));
        band.comp.knee_db      = ph(id(ParamId::kCompKnee));
        band.comp.attack_ms    = ph(id(ParamId::kCompAttack));
        band.comp.release_ms   = ph(id(ParamId::kCompRelease));
        band.makeup_auto       = IsAuto(id(ParamId::kCompMakeup), p.Get(id(ParamId::kCompMakeup)));
        band.comp.makeup_db    = band.makeup_auto ? 0.0f : ph(id(ParamId::kCompMakeup));
        band.solo              = on(id(ParamId::kCompSolo));
        band.mute              = on(id(ParamId::kCompMute));
    }
    e.comp.xover_lo_hz = ph(ParamId::kXoverLo);
    e.comp.xover_hi_hz = ph(ParamId::kXoverHi);
    e.comp.stereo      = p.Get(ParamId::kStereo) == 1 ? dsp::StereoMode::kMidSide : dsp::StereoMode::kLink;
    e.comp.sc_hpf_hz   = ph(ParamId::kScHpf); // 0 = off
    e.comp.drive_db    = knb(ParamId::kCompDrive, knobs[kK6]);
    e.comp.balance_db  = ph(ParamId::kCompBalance);

    e.sat_bypass   = !on(ParamId::kSatOn);
    e.sat.type     = static_cast<dsp::SatType>(p.Get(ParamId::kSatType));
    e.sat.drive_db = knb(ParamId::kSatDrive, knobs[kK7]);
    e.sat.mix      = ph(ParamId::kSatMix);
    e.sat.output_db = ph(ParamId::kSatOutput);

    e.limiter_bypass       = !on(ParamId::kLimOn);
    e.limiter.ceiling_db   = ph(ParamId::kCeiling);
    e.limiter.makeup       = true; // the ceiling lands on 0 dBFS: nothing after it needs to cut (TARGETS.md)
    e.limiter.drive_db     = knb(ParamId::kLimDrive, knobs[kMiniR]);
    e.width                = knb(ParamId::kWidth, knobs[kK8] - 0.5f);
    e.limiter.lookahead_ms = ph(ParamId::kLookahead);
    e.limiter.release_ms   = ph(ParamId::kLimRelease);
    e.limiter.auto_release = p.Get(ParamId::kLimRelMode) == 1;
    e.limiter.true_peak    = static_cast<dsp::TruePeak>(p.Get(ParamId::kTruePeak));
    return e;
}

} // namespace pollen::core
