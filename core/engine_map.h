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
struct KnobInputs
{
    float trim  = 0.0f; // K1
    float comp  = 0.0f; // K6
    float sat   = 0.0f; // K7
    float limit = 0.0f; // K8
    float tilt  = 0.0f; // mini L, -0.5..0.5 around the BASE
    float output = 0.0f; // mini R, -1..0 below the BASE (fully clockwise is the BASE)
    float chance    = 0.0f; // K2
    float type      = 0.0f; // K3: scans the types from the BASE, wrapping
    float variation = 0.0f; // K4
    float decay     = 0.0f; // K5: DECAY from the BASE to 100% over the first half, then PITCH to -12 st
};

// BASE plus a knob's contribution, in raw steps.
inline int32_t KnobRaw(ParamId id, int32_t base, float knob)
{
    const float k = static_cast<float>(Def(id).knob_range) * knob;
    return Clamp(id, base + static_cast<int32_t>(std::lround(k)));
}
inline int32_t WithKnob(const ParamSet& p, ParamId id, float knob) { return KnobRaw(id, p.Get(id), knob); }

// The knobs that move a parameter, in Meters::knob order (the touch view, KNOB POP, the
// KNOBS page). The knob adds (position + offset) x knob_range to the BASE: TILT's mini
// is centred (-0.5), OUTPUT's cuts from the BASE (-1).
struct KnobSlot
{
    const char* tag;   // the touch view's header tag
    const char* label; // and its name
    ParamId     id;
    float       offset;
};
// K2-K5 (M6) come last, so the M3 slots keep their places; kKnobPanel gives the panel's
// order (the KNOBS page).
inline constexpr KnobSlot kKnobSlots[] = {
    {"K1", "IN TRIM", ParamId::kInTrim, 0.0f},         {"K6", "COMP", ParamId::kCompDrive, 0.0f},
    {"K7", "SAT DRIVE", ParamId::kSatDrive, 0.0f},     {"K8", "LIMIT", ParamId::kLimDrive, 0.0f},
    {"ML", "TILT", ParamId::kTilt, -0.5f},             {"MR", "OUTPUT", ParamId::kOutput, -1.0f},
    {"K2", "CHANCE", ParamId::kGlitchChance, 0.0f},    {"K3", "TYPE", ParamId::kGlitchType, 0.0f},
    {"K4", "VARIATION", ParamId::kGlitchVariation, 0.0f}, {"K5", "DECAY", ParamId::kGlitchDecay, 0.0f},
};
constexpr int kNumKnobSlots = static_cast<int>(sizeof(kKnobSlots) / sizeof(kKnobSlots[0]));
static_assert(kNumKnobSlots == Meters::kKnobs, "one Meters::knob per slot");
inline constexpr int kKnobPanel[kNumKnobSlots] = {0, 6, 7, 8, 9, 1, 2, 3, 4, 5}; // K1-K8, mini L, mini R

// What a knob gives: BASE plus the knob, in raw steps. K3 wraps through the ten types
// (core::ToGlitch); the rest clamp.
inline int32_t SlotRaw(const KnobSlot& s, int32_t base, float pos)
{
    if(s.id == ParamId::kGlitchType)
        return (base + static_cast<int32_t>(std::lround(9.0f * dsp::Clamp(pos, 0.0f, 1.0f)))) % dsp::glitch::kNumTypes;
    return KnobRaw(s.id, base, pos + s.offset);
}

// Knob positions (0..1, as Meters::knob holds them) from the knob readings.
inline void KnobPositions(const KnobInputs& k, float (&pos)[Meters::kKnobs])
{
    pos[0] = k.trim;
    pos[1] = k.comp;
    pos[2] = k.sat;
    pos[3] = k.limit;
    pos[4] = k.tilt + 0.5f;
    pos[5] = k.output + 1.0f;
    pos[6] = k.chance;
    pos[7] = k.type;
    pos[8] = k.variation;
    pos[9] = k.decay;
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

// The glitch's settings: the GLITCH page with K2-K5.
inline dsp::glitch::GlitchSettings ToGlitch(const ParamSet& p, const KnobInputs& knobs = {})
{
    auto pct = [&](ParamId id, float k) { return ToPhysical(id, WithKnob(p, id, k)); };
    const int bar = static_cast<int>(p.Get(ParamId::kBarLen));

    dsp::glitch::GlitchSettings g;
    g.schedule.grid_beats   = GridBeats(p.Get(ParamId::kGlitchGrid), bar);
    g.schedule.length_beats = LengthBeats(p.Get(ParamId::kGlitchLength), bar);
    g.schedule.trigger  = p.Get(ParamId::kGlitchTrigger) == 1 ? dsp::glitch::Trigger::kOneShot : dsp::glitch::Trigger::kMoment;
    g.schedule.quantise = static_cast<dsp::glitch::Quantise>(Clamp(ParamId::kGlitchQuantise, p.Get(ParamId::kGlitchQuantise)));
    g.schedule.chance   = pct(ParamId::kGlitchChance, knobs.chance);

    // K3 scans the ten types from the BASE, wrapping (enum values wrap: UX.md)
    const int32_t t = p.Get(ParamId::kGlitchType) + static_cast<int32_t>(std::lround(9.0f * dsp::Clamp(knobs.type, 0.0f, 1.0f)));
    g.type          = static_cast<dsp::glitch::Type>(t % dsp::glitch::kNumTypes);
    g.variation     = pct(ParamId::kGlitchVariation, knobs.variation);
    g.random        = p.Physical(ParamId::kGlitchRandom);
    g.smooth_ms     = p.Physical(ParamId::kGlitchSmooth);

    // K5 (G7): DECAY from its BASE to 100% over the first half; then DECAY held full and
    // PITCH from 0 down to -12 st
    const float k5   = dsp::Clamp(knobs.decay, 0.0f, 1.0f);
    const float base = p.Physical(ParamId::kGlitchDecay);
    g.decay          = k5 < 0.5f ? base + (1.0f - base) * 2.0f * k5 : 1.0f;
    g.pitch_st       = k5 > 0.5f ? -12.0f * (2.0f * k5 - 1.0f) : 0.0f;

    g.filter     = static_cast<dsp::glitch::Filter>(Clamp(ParamId::kGlitchFilter, p.Get(ParamId::kGlitchFilter)));
    g.filter_amt = p.Physical(ParamId::kGlitchFiltAmt);
    g.crush      = p.Physical(ParamId::kGlitchCrush);
    g.mix        = static_cast<dsp::glitch::MixMode>(Clamp(ParamId::kGlitchMix, p.Get(ParamId::kGlitchMix)));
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
    e.trim_db = knb(ParamId::kInTrim, knobs.trim);
    e.out_db  = knb(ParamId::kOutput, knobs.output);
    e.gate.on           = !IsOff(ParamId::kGate, p.Get(ParamId::kGate));
    e.gate.threshold_db = e.gate.on ? ph(ParamId::kGate) : -70.0f;
    e.bypass  = on(ParamId::kBypass);

    e.glitch_bypass = !on(ParamId::kGlitchOn);
    e.glitch        = ToGlitch(p, knobs);

    e.eq_bypass  = !on(ParamId::kEqOn);
    e.eq.hpf_on  = !IsOff(ParamId::kHpf, p.Get(ParamId::kHpf));
    e.eq.hpf_hz  = e.eq.hpf_on ? ph(ParamId::kHpf) : ToPhysical(ParamId::kHpf, Def(ParamId::kHpf).min + 1);
    e.eq.hpf_24db = p.Get(ParamId::kHpfSlope) == 1;
    e.eq.low_db   = ph(ParamId::kLowGain);
    e.eq.low_hz   = ph(ParamId::kLowFreq);
    e.eq.bell_db  = ph(ParamId::kBellGain);
    e.eq.bell_hz  = ph(ParamId::kBellFreq);
    e.eq.bell_q   = ph(ParamId::kBellQ);
    e.eq.high_db  = ph(ParamId::kHighGain);
    e.eq.high_hz  = ph(ParamId::kHighFreq);
    e.eq.tilt_db  = knb(ParamId::kTilt, knobs.tilt);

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
        band.comp.makeup_db    = ph(id(ParamId::kCompMakeup));
        band.solo              = on(id(ParamId::kCompSolo));
        band.mute              = on(id(ParamId::kCompMute));
    }
    e.comp.xover_lo_hz = ph(ParamId::kXoverLo);
    e.comp.xover_hi_hz = ph(ParamId::kXoverHi);
    e.comp.stereo      = p.Get(ParamId::kStereo) == 1 ? dsp::StereoMode::kMidSide : dsp::StereoMode::kLink;
    e.comp.sc_hpf_hz   = ph(ParamId::kScHpf); // 0 = off
    e.comp.drive_db    = knb(ParamId::kCompDrive, knobs.comp);

    e.sat_bypass   = !on(ParamId::kSatOn);
    e.sat.type     = static_cast<dsp::SatType>(p.Get(ParamId::kSatType));
    e.sat.drive_db = knb(ParamId::kSatDrive, knobs.sat);
    e.sat.mix      = ph(ParamId::kSatMix);
    e.sat.output_db = ph(ParamId::kSatOutput);

    e.limiter_bypass       = !on(ParamId::kLimOn);
    e.limiter.ceiling_db   = ph(ParamId::kCeiling);
    e.limiter.makeup       = true; // the ceiling lands on 0 dBFS: mini R's OUTPUT sets the level
    e.limiter.drive_db     = knb(ParamId::kLimDrive, knobs.limit);
    e.limiter.lookahead_ms = ph(ParamId::kLookahead);
    e.limiter.release_ms   = ph(ParamId::kLimRelease);
    e.limiter.auto_release = p.Get(ParamId::kLimRelMode) == 1;
    e.limiter.true_peak    = static_cast<dsp::TruePeak>(p.Get(ParamId::kTruePeak));
    return e;
}

} // namespace pollen::core
