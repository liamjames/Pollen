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
inline constexpr KnobSlot kKnobSlots[] = {
    {"K1", "IN TRIM", ParamId::kInTrim, 0.0f},     {"K6", "COMP", ParamId::kCompDrive, 0.0f},
    {"K7", "SAT DRIVE", ParamId::kSatDrive, 0.0f}, {"K8", "LIMIT", ParamId::kLimDrive, 0.0f},
    {"ML", "TILT", ParamId::kTilt, -0.5f},         {"MR", "OUTPUT", ParamId::kOutput, -1.0f},
};
constexpr int kNumKnobSlots = static_cast<int>(sizeof(kKnobSlots) / sizeof(kKnobSlots[0]));
static_assert(kNumKnobSlots == Meters::kKnobs, "one Meters::knob per slot");

// Knob positions (0..1, as Meters::knob holds them) from the knob readings.
inline void KnobPositions(const KnobInputs& k, float (&pos)[Meters::kKnobs])
{
    pos[0] = k.trim;
    pos[1] = k.comp;
    pos[2] = k.sat;
    pos[3] = k.limit;
    pos[4] = k.tilt + 0.5f;
    pos[5] = k.output + 1.0f;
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
