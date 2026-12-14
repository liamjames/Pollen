// Pollen UI: parameter values as text, following UX.md. Platform-free, no printf.
//
//   dB     +3.5  -0.3  -18  12          (a + when the range goes both ways)
//   Hz     30  120  1.0K  12K
//   ms     0.1  5.0  12  150  2985
//   ratio  4:1  1.5:1  INF
//   %      62
//   enums  their names; OFF at the bottom of an OFF-at-min range
//
// Values are at most 7 characters (the focus value); units come separately, "dB" after
// a big value and capitals ("DB") in the small font.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include "core/params.h"

namespace pollen::ui
{
constexpr int kValueChars = 8; // 7 and the terminator

namespace fmt
{
    // Appends the decimal digits of v >= 0.
    inline char* Digits(char* p, uint32_t v)
    {
        char tmp[10];
        int  n = 0;
        do
        {
            tmp[n++] = static_cast<char>('0' + v % 10);
            v /= 10;
        } while(v);
        while(n)
            *p++ = tmp[--n];
        return p;
    }

    // value = scaled / 10^decimals, written with that many decimals.
    inline char* Fixed(char* p, int32_t scaled, int decimals, bool plus)
    {
        if(scaled < 0)
            *p++ = '-';
        else if(plus && scaled > 0)
            *p++ = '+';
        uint32_t u   = scaled < 0 ? static_cast<uint32_t>(-scaled) : static_cast<uint32_t>(scaled);
        uint32_t div = 1;
        for(int i = 0; i < decimals; ++i)
            div *= 10;
        p = Digits(p, u / div);
        if(decimals > 0)
        {
            *p++ = '.';
            uint32_t frac = u % div;
            for(uint32_t d = div / 10; d > 0; d /= 10)
            {
                *p++ = static_cast<char>('0' + frac / d);
                frac %= d;
            }
        }
        *p = '\0';
        return p;
    }

    inline int32_t Round(float v) { return static_cast<int32_t>(std::lround(v)); }
} // namespace fmt

// The value of `id` at `raw`, in at most 7 characters.
inline void FormatValue(core::ParamId id, int32_t raw, char* out)
{
    using core::Unit;
    const core::ParamDef& d = core::Def(id);
    raw                     = core::Clamp(id, raw);
    if(core::IsOff(id, raw))
    {
        std::strcpy(out, "OFF");
        return;
    }
    if(core::IsAuto(id, raw))
    {
        std::strcpy(out, "AUTO");
        return;
    }
    if(d.curve == core::Curve::kEnum)
    {
        std::strcpy(out, d.names[raw - d.min]);
        return;
    }
    const float v    = core::ToPhysical(id, raw);
    const bool  plus = d.min < 0 && d.max > 0;
    switch(d.unit)
    {
        case Unit::kDb:
        case Unit::kSec:
        case Unit::kDbOct:
        case Unit::kDbSec:
        {
            const int32_t t = fmt::Round(v * 10.0f);
            if(t % 10 == 0)
                fmt::Fixed(out, t / 10, 0, plus);
            else
                fmt::Fixed(out, t, 1, plus);
            return;
        }
        case Unit::kHz:
            if(v < 999.5f)
                fmt::Fixed(out, fmt::Round(v), 0, false);
            else
            {
                char* p = v < 9950.0f ? fmt::Fixed(out, fmt::Round(v / 100.0f), 1, false)
                                      : fmt::Fixed(out, fmt::Round(v / 1000.0f), 0, false);
                p[0] = 'K';
                p[1] = '\0';
            }
            return;
        case Unit::kMs:
            if(v < 9.95f)
                fmt::Fixed(out, fmt::Round(v * 10.0f), 1, false);
            else
                fmt::Fixed(out, fmt::Round(v), 0, false);
            return;
        case Unit::kPct: fmt::Fixed(out, fmt::Round(v * 100.0f), 0, false); return;
        case Unit::kRatio:
        {
            if(raw == d.max)
            {
                std::strcpy(out, "INF");
                return;
            }
            const int32_t t = fmt::Round(v * 10.0f);
            char*         p = t % 10 == 0 ? fmt::Fixed(out, t / 10, 0, false) : fmt::Fixed(out, t, 1, false);
            std::strcpy(p, ":1");
            return;
        }
        case Unit::kNone:
            if(d.curve == core::Curve::kLog)
                fmt::Fixed(out, fmt::Round(v * 100.0f), 2, false);
            else
                fmt::Fixed(out, fmt::Round(v), 0, plus);
            return;
        case Unit::kMin: fmt::Fixed(out, fmt::Round(v), 0, false); return;
        case Unit::kBpm: fmt::Fixed(out, fmt::Round(v * 10.0f), 1, false); return;
        case Unit::kBeat: fmt::Fixed(out, fmt::Round(v), 0, plus); return;
        case Unit::kVolt: fmt::Fixed(out, fmt::Round(v * 10.0f), 1, true); return;
    }
    out[0] = '\0';
}

// The unit: `big` after an 11x18 value (lower case allowed), else capitals for 4x6.
inline const char* UnitText(core::ParamId id, int32_t raw, bool big)
{
    using core::Unit;
    if(core::IsOff(id, raw) || core::IsAuto(id, raw) || core::Def(id).curve == core::Curve::kEnum)
        return "";
    switch(core::Def(id).unit)
    {
        case Unit::kDb: return big ? "dB" : "DB";
        case Unit::kHz: return "HZ";
        case Unit::kMs: return "MS";
        case Unit::kPct: return "%";
        case Unit::kMin: return "MIN";
        case Unit::kSec: return big ? "s" : "S";
        case Unit::kDbOct: return big ? "dB/oct" : "DB/OCT";
        case Unit::kDbSec: return big ? "dB/s" : "DB/S";
        case Unit::kBpm: return "BPM";
        case Unit::kBeat: return big ? "BEAT" : ""; // the footer: `DOWNBEAT +1`
        case Unit::kVolt: return "V";
        case Unit::kRatio:
        case Unit::kNone: break;
    }
    return "";
}

} // namespace pollen::ui
