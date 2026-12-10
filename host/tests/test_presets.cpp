// Factory presets: valid, distinct, what they say they are, and they run.
#include <cmath>
#include <cstring>
#include <vector>
#include "core/engine_map.h"
#include "core/presets.h"
#include "dsp/engine.h"
#include "test.h"

using namespace pollen::core;

TEST(factory_presets_are_whole_and_distinct)
{
    ParamSet sets[kFactoryPresets];
    for(int i = 0; i < kFactoryPresets; ++i)
    {
        const char* n = kFactory[i].name;
        CHECK(std::strlen(n) >= 1 && std::strlen(n) <= 7);
        sets[i].Defaults();
        sets[i].Set(ParamId::kBrightness, 5);
        LoadFactory(i, sets[i]);
        CHECK(sets[i].Get(ParamId::kBrightness) == 5); // the rig is untouched
        for(int j = 0; j < i; ++j)
            CHECK_MSG(std::memcmp(sets[i].raw, sets[j].raw, sizeof(sets[i].raw)) != 0, "%s == %s", n,
                      kFactory[j].name);
    }
    // the characters they claim
    const pollen::EngineParams split = ToEngine(sets[6]);
    CHECK(std::strcmp(kFactory[6].name, "SPLIT") == 0);
    CHECK(split.comp.band[0].character == pollen::dsp::CompCharacter::kOpto
          && split.comp.band[1].character == pollen::dsp::CompCharacter::kVca
          && split.comp.band[2].character == pollen::dsp::CompCharacter::kFet);
    CHECK(ToEngine(sets[3]).comp.band[1].character == pollen::dsp::CompCharacter::kOpto); // WARM
    CHECK(ToEngine(sets[2]).comp.band[1].character == pollen::dsp::CompCharacter::kFet);  // PUNCH
    CHECK(ToEngine(sets[0]).sat_bypass);                                                   // CLEAN
}

TEST(factory_presets_run_and_hold_the_ceiling)
{
    // Each preset on a loud two-tone signal: finite, and under its ceiling (true peak).
    static pollen::Engine e;
    const int             n = 48000;
    std::vector<float>    l(48), r(48);
    for(int i = 0; i < kFactoryPresets; ++i)
    {
        ParamSet p;
        p.Defaults();
        LoadFactory(i, p);
        const pollen::EngineParams ep = ToEngine(p);
        e.Init();
        e.Set(ep);
        e.Snap();
        float peak = 0.0f, gr = 0.0f;
        bool  finite = true;
        for(int t = 0; t < n; t += 48)
        {
            for(int k = 0; k < 48; ++k)
            {
                const float x = 0.7f * std::sin(0.013f * float(t + k)) + 0.3f * std::sin(0.31f * float(t + k));
                l[size_t(k)] = x;
                r[size_t(k)] = 0.9f * x;
            }
            const float*         in[2]  = {l.data(), r.data()};
            float*               out[2] = {l.data(), r.data()};
            pollen::EngineMeters m;
            e.Process(in, out, 48, m);
            for(int k = 0; k < 48; ++k)
            {
                finite = finite && std::isfinite(l[size_t(k)]) && std::isfinite(r[size_t(k)]);
                if(t > n / 2)
                    peak = std::fmax(peak, std::fmax(std::fabs(l[size_t(k)]), std::fabs(r[size_t(k)])));
            }
            gr = m.band_gr_db[1];
        }
        // the limiter's makeup puts the ceiling on 0 dBFS
        METRIC("F%d %-6s mid-band GR %4.1f dB, peak %5.2f dBFS (ceiling %4.1f, made up to 0)", i + 1, kFactory[i].name,
               double(gr), double(20.0f * std::log10(peak)), double(ep.limiter.ceiling_db));
        CHECK(finite);
        CHECK(ep.limiter.makeup && peak <= 1.0f);
    }
}
