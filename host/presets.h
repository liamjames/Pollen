// Pollen host: named settings for renders and CPU runs, and a text form of every
// engine setting ("key=value") for the command line. Host only.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "core/engine_map.h"
#include "core/presets.h"
#include "dsp/engine.h"

namespace host
{
using pollen::EngineParams;
using pollen::dsp::CompCharacter;
using pollen::dsp::SatType;
using pollen::dsp::StereoMode;
using pollen::dsp::TruePeak;

// A mastering chain common to the character presets: gentle EQ, light tape, a limiter
// at -1 dBFS with true peak. Only the compressor's character differs between them.
inline EngineParams Base()
{
    EngineParams p;
    p.eq.hpf_on            = true;
    p.eq.hpf_hz            = 25;
    p.eq.low_db            = 1.0f;
    p.eq.low_hz            = 80;
    p.eq.high_db           = 1.0f;
    p.eq.high_hz           = 10000;
    p.sat.type             = SatType::kTape;
    p.sat.drive_db         = 4;
    p.limiter.ceiling_db   = -1.0f;
    p.limiter.drive_db     = 3;
    p.limiter.lookahead_ms = 2;
    p.limiter.auto_release = true;
    p.limiter.true_peak    = TruePeak::k4x;
    return p;
}

// The character presets: the same user settings on every band and every character
// (THRESHOLD, RATIO, KNEE, ATTACK, RELEASE, MAKEUP are the user's, not the
// character's), so only the modelled behaviour differs between them.
inline EngineParams Shared(CompCharacter c)
{
    EngineParams p = Base();
    for(auto& b : p.comp.band)
    {
        b.character         = c;
        b.comp.threshold_db = -24;
        b.comp.ratio        = 4;
        b.comp.knee_db      = 6;
        b.comp.attack_ms    = 5;
        b.comp.release_ms   = 120;
        b.comp.makeup_db    = 4;
    }
    return p;
}

// Factory preset I (F1-F8) as the module would play it with every knob fully left.
template <int I>
EngineParams Factory()
{
    pollen::core::ParamSet p;
    p.Defaults();
    pollen::core::LoadFactory(I, p);
    return pollen::core::ToEngine(p);
}

struct Preset
{
    const char* name;
    const char* about;
    EngineParams (*make)();
};

inline const Preset* Presets(int* count)
{
    static const Preset kPresets[] = {
        {"bypass", "BYPASS on: the input, delayed by Latency() (the reference)",
         [] {
             EngineParams p = Base();
             p.bypass       = true;
             return p;
         }},
        {"vca", "VCA character at the shared settings (Shared())",
         [] { return Shared(CompCharacter::kVca); }},
        {"fet", "FET character at the shared settings (Shared())",
         [] { return Shared(CompCharacter::kFet); }},
        {"opto", "OPTO character at the shared settings (Shared())",
         [] { return Shared(CompCharacter::kOpto); }},
        {"worst", "CPU worst case: M/S, OPTO (the heaviest detector, with tube colour) in every band, SC HPF, TUBE at full drive, 5 ms lookahead, TRUE PEAK 4x",
         [] {
             EngineParams p = Base();
             p.eq.hpf_24db  = true;
             p.eq.bell_db   = 3;
             p.eq.tilt_db   = 1;
             p.comp.stereo  = StereoMode::kMidSide;
             p.comp.sc_hpf_hz = 100;
             p.comp.drive_db  = 12;
             for(auto& b : p.comp.band)
             {
                 b.character         = CompCharacter::kOpto;
                 b.comp.threshold_db = -30;
                 b.comp.ratio        = 8;
                 b.comp.attack_ms    = 0.5f;
                 b.comp.release_ms   = 50;
             }
             p.sat.type             = SatType::kTube;
             p.sat.drive_db         = 24;
             p.sat.mix              = 0.7f;
             p.limiter.lookahead_ms = 5;
             p.limiter.drive_db     = 12;
             return p;
         }},
        {"clean", "F1 CLEAN factory preset (core/presets.h)", Factory<0>},
        {"glue", "F2 GLUE factory preset", Factory<1>},
        {"punch", "F3 PUNCH factory preset", Factory<2>},
        {"warm", "F4 WARM factory preset", Factory<3>},
        {"bright", "F5 BRIGHT factory preset", Factory<4>},
        {"loud", "F6 LOUD factory preset", Factory<5>},
        {"split", "F7 SPLIT factory preset", Factory<6>},
        {"live", "F8 LIVE factory preset (its auto-glitch joins in M6)", Factory<7>},
    };
    *count = int(sizeof(kPresets) / sizeof(kPresets[0]));
    return kPresets;
}

inline const Preset* FindPreset(const std::string& name)
{
    int           n;
    const Preset* p = Presets(&n);
    for(int i = 0; i < n; ++i)
        if(name == p[i].name)
            return &p[i];
    return nullptr;
}

// ---- key=value settings

inline bool ParseBool(const std::string& v, bool* out)
{
    if(v == "1" || v == "on" || v == "true")
        return *out = true, true;
    if(v == "0" || v == "off" || v == "false")
        return *out = false, true;
    return false;
}

inline bool ParseFloat(const std::string& v, float* out)
{
    char*        end = nullptr;
    const double d   = std::strtod(v.c_str(), &end);
    if(end == v.c_str() || *end != '\0')
        return false;
    *out = float(d);
    return true;
}

// Band keys: comp.lo.*, comp.mid.*, comp.hi.*, or comp.all.*
inline bool SetBand(EngineParams& p, int b, const std::string& k, const std::string& v)
{
    auto& band = p.comp.band[b];
    if(k == "character")
    {
        if(v == "vca")
            band.character = CompCharacter::kVca;
        else if(v == "fet")
            band.character = CompCharacter::kFet;
        else if(v == "opto")
            band.character = CompCharacter::kOpto;
        else
            return false;
        return true;
    }
    if(k == "solo")
        return ParseBool(v, &band.solo);
    if(k == "mute")
        return ParseBool(v, &band.mute);
    float* f = k == "threshold" ? &band.comp.threshold_db
               : k == "ratio"   ? &band.comp.ratio
               : k == "knee"    ? &band.comp.knee_db
               : k == "attack"  ? &band.comp.attack_ms
               : k == "release" ? &band.comp.release_ms
               : k == "makeup"  ? &band.comp.makeup_db
                                : nullptr;
    return f && ParseFloat(v, f);
}

inline bool SetKey(EngineParams& p, const std::string& key, const std::string& v)
{
    struct F
    {
        const char* key;
        float*      f;
    };
    const F floats[] = {
        {"trim", &p.trim_db},
        {"eq.hpf_hz", &p.eq.hpf_hz},         {"eq.low_db", &p.eq.low_db},
        {"eq.low_hz", &p.eq.low_hz},         {"eq.bell_db", &p.eq.bell_db},
        {"eq.bell_hz", &p.eq.bell_hz},       {"eq.bell_q", &p.eq.bell_q},
        {"eq.high_db", &p.eq.high_db},       {"eq.high_hz", &p.eq.high_hz},
        {"eq.tilt_db", &p.eq.tilt_db},
        {"comp.xover_lo", &p.comp.xover_lo_hz}, {"comp.xover_hi", &p.comp.xover_hi_hz},
        {"comp.sc_hpf", &p.comp.sc_hpf_hz},  {"comp.drive", &p.comp.drive_db},
        {"sat.drive", &p.sat.drive_db},      {"sat.mix", &p.sat.mix},
        {"sat.output", &p.sat.output_db},
        {"limit.ceiling", &p.limiter.ceiling_db}, {"limit.drive", &p.limiter.drive_db},
        {"limit.lookahead", &p.limiter.lookahead_ms}, {"limit.release", &p.limiter.release_ms},
    };
    for(const F& f : floats)
        if(key == f.key)
            return ParseFloat(v, f.f);
    struct B
    {
        const char* key;
        bool*       b;
    };
    const B bools[] = {
        {"bypass", &p.bypass},           {"eq.bypass", &p.eq_bypass},
        {"comp.bypass", &p.comp_bypass}, {"sat.bypass", &p.sat_bypass},
        {"limit.bypass", &p.limiter_bypass}, {"eq.hpf", &p.eq.hpf_on},
        {"eq.hpf_24db", &p.eq.hpf_24db}, {"limit.auto", &p.limiter.auto_release},
    };
    for(const B& b : bools)
        if(key == b.key)
            return ParseBool(v, b.b);
    if(key == "comp.stereo")
    {
        if(v == "link")
            p.comp.stereo = StereoMode::kLink;
        else if(v == "ms")
            p.comp.stereo = StereoMode::kMidSide;
        else
            return false;
        return true;
    }
    if(key == "sat.type")
    {
        if(v == "tape")
            p.sat.type = SatType::kTape;
        else if(v == "transformer")
            p.sat.type = SatType::kTransformer;
        else if(v == "tube")
            p.sat.type = SatType::kTube;
        else
            return false;
        return true;
    }
    if(key == "limit.true_peak")
    {
        if(v == "off")
            p.limiter.true_peak = TruePeak::kOff;
        else if(v == "2x")
            p.limiter.true_peak = TruePeak::k2x;
        else if(v == "4x")
            p.limiter.true_peak = TruePeak::k4x;
        else
            return false;
        return true;
    }
    const char* bands[] = {"comp.lo.", "comp.mid.", "comp.hi.", "comp.all."};
    for(int b = 0; b < 4; ++b)
        if(key.compare(0, std::strlen(bands[b]), bands[b]) == 0)
        {
            const std::string k = key.substr(std::strlen(bands[b]));
            if(b < 3)
                return SetBand(p, b, k, v);
            bool ok = true;
            for(int i = 0; i < 3; ++i)
                ok = SetBand(p, i, k, v) && ok;
            return ok;
        }
    return false;
}

inline const char* kKeyHelp =
    "  trim  eq.hpf eq.hpf_hz eq.hpf_24db eq.low_db eq.low_hz eq.bell_db eq.bell_hz eq.bell_q\n"
    "  eq.high_db eq.high_hz eq.tilt_db  comp.xover_lo comp.xover_hi comp.stereo=link|ms comp.sc_hpf\n"
    "  comp.drive  comp.{lo,mid,hi,all}.{character=vca|fet|opto,threshold,ratio,knee,attack,release,\n"
    "  makeup,solo,mute}  sat.type=tape|transformer|tube sat.drive sat.mix sat.output\n"
    "  limit.ceiling limit.drive limit.lookahead limit.release limit.auto limit.true_peak=off|2x|4x\n"
    "  bypass eq.bypass comp.bypass sat.bypass limit.bypass  (booleans: on/off)\n";
} // namespace host
