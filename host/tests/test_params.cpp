// Parameter table, value mapping, ParamStore, the engine mapping and the command queue.
#include <cmath>
#include "core/commands.h"
#include "core/engine_map.h"
#include "core/params.h"
#include "test.h"

using namespace pollen::core;

static bool Near(float a, float b, float rel) { return std::fabs(a - b) <= rel * std::fmax(std::fabs(b), 1e-6f); }

TEST(params_table_and_mapping_round_trip)
{
    int steps = 0, bad = 0;
    for(int i = 0; i < kNumParams; ++i)
    {
        const ParamDef& d  = Def(i);
        const ParamId   id = d.id;
        for(int32_t r = d.min; r <= d.max; ++r, ++steps)
            if(ToRaw(id, ToPhysical(id, r)) != r)
            {
                if(++bad < 5)
                    CHECK_MSG(false, "%s raw %d -> %g -> %d", d.name, r, double(ToPhysical(id, r)),
                              ToRaw(id, ToPhysical(id, r)));
            }
        CHECK(Clamp(id, d.min - 1) == d.min && Clamp(id, d.max + 1) == d.max);
    }
    CHECK(bad == 0);
    METRIC("%d parameters, %d raw steps, every one maps to physical and back exactly", kNumParams, steps);
}

TEST(params_log_curves_land_on_decades)
{
    CHECK(ToPhysical(ParamId::kBellFreq, ToRaw(ParamId::kBellFreq, 1000.0f)) == 1000.0f);
    CHECK(ToPhysical(ParamId::kLowFreq, ToRaw(ParamId::kLowFreq, 100.0f)) == 100.0f);
    CHECK(ToPhysical(BandId(ParamId::kCompAttack, 1), ToRaw(BandId(ParamId::kCompAttack, 1), 10.0f)) == 10.0f);
    CHECK(ToPhysical(BandId(ParamId::kCompAttack, 0), Def(BandId(ParamId::kCompAttack, 0)).min) == 0.1f);
    // OFF at min
    CHECK(ToPhysical(ParamId::kHpf, Def(ParamId::kHpf).min) == 0.0f);
    CHECK(ToRaw(ParamId::kHpf, 0.0f) == Def(ParamId::kHpf).min);
    CHECK(ToRaw(ParamId::kHpf, 5.0f) == Def(ParamId::kHpf).min + 1); // on, at the bottom of the range
    const float hpf_lo = ToPhysical(ParamId::kHpf, Def(ParamId::kHpf).min + 1),
                hpf_hi = ToPhysical(ParamId::kHpf, Def(ParamId::kHpf).max);
    METRIC("HPF OFF, then %.1f-%.1f Hz in 1/24 octave steps", double(hpf_lo), double(hpf_hi));
    CHECK(Near(hpf_lo, 20.0f, 0.01f) && Near(hpf_hi, 150.0f, 0.01f));
}

TEST(params_band_ids_are_consecutive)
{
    for(ParamId first : {ParamId::kCompChar, ParamId::kCompThresh, ParamId::kCompRatio, ParamId::kCompKnee,
                         ParamId::kCompAttack, ParamId::kCompRelease, ParamId::kCompMakeup, ParamId::kCompSolo,
                         ParamId::kCompMute})
        for(int b = 0; b < kNumBands; ++b)
        {
            const ParamDef& d = Def(BandId(first, b));
            CHECK(d.flags & flag::kBand);
            CHECK(d.page == Page::kComp);
            CHECK(d.order == Def(first).order);
        }
    CHECK(Index(ParamId::kXoverLo) == Index(ParamId::kCompMute) + 3);
}

TEST(params_defaults_match_the_engine_defaults)
{
    // The table's defaults are the DSP blocks' own defaults, to within a step.
    ParamSet p;
    p.Defaults();
    const pollen::EngineParams e = ToEngine(p), d{};
    CHECK(e.bypass == d.bypass && e.eq_bypass == d.eq_bypass && e.comp_bypass == d.comp_bypass
          && e.sat_bypass == d.sat_bypass && e.limiter_bypass == d.limiter_bypass);
    CHECK(e.trim_db == d.trim_db);
    CHECK(e.eq.hpf_on == d.eq.hpf_on && e.eq.hpf_24db == d.eq.hpf_24db);
    CHECK(e.eq.low_db == d.eq.low_db && e.eq.bell_db == d.eq.bell_db && e.eq.high_db == d.eq.high_db);
    CHECK(Near(e.eq.low_hz, d.eq.low_hz, 0.03f) && Near(e.eq.bell_hz, d.eq.bell_hz, 0.03f)
          && Near(e.eq.high_hz, d.eq.high_hz, 0.03f) && Near(e.eq.bell_q, d.eq.bell_q, 0.03f));
    for(int b = 0; b < 3; ++b)
    {
        const auto &x = e.comp.band[b], &y = d.comp.band[b];
        CHECK(x.character == y.character && x.solo == y.solo && x.mute == y.mute);
        CHECK(x.comp.threshold_db == y.comp.threshold_db && x.comp.ratio == y.comp.ratio
              && x.comp.knee_db == y.comp.knee_db && x.comp.makeup_db == y.comp.makeup_db);
        CHECK(Near(x.comp.attack_ms, y.comp.attack_ms, 0.03f) && Near(x.comp.release_ms, y.comp.release_ms, 0.03f));
    }
    CHECK(Near(e.comp.xover_lo_hz, d.comp.xover_lo_hz, 0.03f) && Near(e.comp.xover_hi_hz, d.comp.xover_hi_hz, 0.03f));
    CHECK(e.comp.stereo == d.comp.stereo && e.comp.sc_hpf_hz == d.comp.sc_hpf_hz && e.comp.drive_db == d.comp.drive_db);
    CHECK(e.sat.type == d.sat.type && e.sat.drive_db == d.sat.drive_db && e.sat.mix == d.sat.mix
          && e.sat.output_db == d.sat.output_db);
    CHECK(Near(e.limiter.ceiling_db, d.limiter.ceiling_db, 1e-6f) && e.limiter.drive_db == d.limiter.drive_db
          && Near(e.limiter.lookahead_ms, d.limiter.lookahead_ms, 1e-6f)
          && Near(e.limiter.release_ms, d.limiter.release_ms, 0.03f)
          && e.limiter.auto_release == d.limiter.auto_release && e.limiter.true_peak == d.limiter.true_peak);
}

TEST(params_characters_map_to_the_engine)
{
    ParamSet p;
    p.Defaults();
    p.Set(BandId(ParamId::kCompChar, 0), static_cast<int32_t>(CharRaw::kOpto));
    p.Set(BandId(ParamId::kCompChar, 1), static_cast<int32_t>(CharRaw::kVca));
    p.Set(BandId(ParamId::kCompChar, 2), static_cast<int32_t>(CharRaw::kFet));
    p.SetPhysical(BandId(ParamId::kCompRatio, 2), 8.0f);
    p.SetPhysical(BandId(ParamId::kCompKnee, 1), 12.0f);
    const pollen::EngineParams e = ToEngine(p);
    CHECK(e.comp.band[0].character == pollen::dsp::CompCharacter::kOpto);
    CHECK(e.comp.band[1].character == pollen::dsp::CompCharacter::kVca);
    CHECK(e.comp.band[2].character == pollen::dsp::CompCharacter::kFet);
    CHECK(e.comp.band[2].comp.ratio == 8.0f && e.comp.band[0].comp.ratio == 4.0f);
    CHECK(e.comp.band[1].comp.knee_db == 12.0f && e.comp.band[0].comp.knee_db == 6.0f);
}

TEST(params_knobs_add_to_their_base)
{
    ParamSet p;
    p.Defaults();
    p.SetPhysical(ParamId::kCompDrive, 6.0f);
    KnobInputs k;
    CHECK(ToEngine(p, k).comp.drive_db == 6.0f); // knob fully left: the BASE
    k[kK6] = 0.5f;
    CHECK(Near(ToEngine(p, k).comp.drive_db, 24.0f, 1e-6f)); // + half of 36 dB
    k[kK6] = 1.0f;
    CHECK(ToEngine(p, k).comp.drive_db == 36.0f); // clamped at the top
    k[kK3] = 0.0f;
    CHECK(ToEngine(p, k).eq.low_db == -12.0f); // K3 LOW, centred on its BASE

    // The knob controls reach their extremes (knob ranges are wide by design)
    KnobInputs full;
    for(int i = 0; i < kNumKnobs; ++i)
        full[i] = 1.0f;
    ParamSet d;
    d.Defaults();
    const pollen::EngineParams e = ToEngine(d, full);
    CHECK(e.trim_db == 12.0f && e.comp.drive_db == 36.0f && e.sat.drive_db == 48.0f);
    CHECK(e.limiter.drive_db == 30.0f && e.eq.low_db == 12.0f && e.eq.bell_db == 12.0f && e.eq.high_db == 12.0f);
    CHECK(Near(e.width, 2.0f, 1e-6f));

    // IN on mini L (P9): silent under 2%, -48 dB just above, unity at 80%, +12 fully
    // clockwise, on IN TRIM's BASE
    d.SetPhysical(ParamId::kInTrim, -6.0f);
    k = {};
    CHECK(Near(ToEngine(d, k).trim_db, -6.0f, 1e-5f));
    k[kMiniL] = 0.01f;
    CHECK(ToEngine(d, k).trim_db <= -100.0f);
    k[kMiniL] = 0.02f;
    CHECK(std::fabs(ToEngine(d, k).trim_db + 54.0f) < 1e-4f);
    k[kMiniL] = 0.9f;
    CHECK(std::fabs(ToEngine(d, k).trim_db) < 1e-4f);
    for(float db : {-48.0f, -20.0f, 0.0f, 5.0f, 12.0f})
        CHECK(std::fabs(InTaperDb(InTaperPos(db)) - db) < 1e-4f);

    // Mini R is LIMIT (TARGETS.md, P10); OUTPUT is a setting now (no knob), 0 dB by default
    k = {};
    CHECK(ToEngine(d, k).out_db == 0.0f && ToEngine(d, k).limiter.drive_db == 0.0f);
    k[kMiniR] = 0.5f;
    CHECK(Near(ToEngine(d, k).limiter.drive_db, 15.0f, 1e-5f));
    d.SetPhysical(ParamId::kOutput, -12.0f);
    CHECK(Near(ToEngine(d, k).out_db, -12.0f, 1e-6f));
    CHECK(!(Def(ParamId::kOutput).flags & flag::kPreset) && (Def(ParamId::kOutput).flags & flag::kSaved));
}

TEST(params_store_edits)
{
    static ParamStore s;
    s.Defaults();
    const uint32_t e0 = s.Edits();
    // numbers stop at their ends
    CHECK(s.Step(ParamId::kCeiling, 1000));
    CHECK(s.Get(ParamId::kCeiling) == 0);
    CHECK(!s.Step(ParamId::kCeiling, 1));
    // switches wrap both ways
    s.Edit(BandId(ParamId::kCompChar, 1), 2);
    s.Step(BandId(ParamId::kCompChar, 1), 1);
    CHECK(s.Get(BandId(ParamId::kCompChar, 1)) == 0);
    s.Step(BandId(ParamId::kCompChar, 1), -1);
    CHECK(s.Get(BandId(ParamId::kCompChar, 1)) == 2);
    // a SYSTEM edit doesn't mark the preset as edited; a sound edit does
    s.Set(ParamId::kUiEdited, 0);
    s.Step(ParamId::kBrightness, 1);
    CHECK(s.Get(ParamId::kUiEdited) == 0);
    s.Step(ParamId::kLowGain, 5);
    CHECK(s.Get(ParamId::kUiEdited) == 1);
    CHECK(s.Edits() == e0 + 6);
}

TEST(commands_apply_whole_presets_between_blocks)
{
    static ParamStore           s;
    static CommandQueue<4>      q;
    s.Defaults();
    s.Set(ParamId::kBrightness, 3);
    s.Set(ParamId::kUiEdited, 1);

    Command* c = q.Begin();
    CHECK(c != nullptr);
    c->values.Defaults();
    c->values.SetPhysical(BandId(ParamId::kCompThresh, 0), -30.0f);
    c->values.Set(ParamId::kBrightness, 16); // not in a preset: must not be applied
    c->mask        = flag::kPreset;
    c->preset_slot = 3;
    CHECK(s.Physical(BandId(ParamId::kCompThresh, 0)) == -12.0f); // nothing until committed and drained
    q.Commit();
    CHECK(s.Physical(BandId(ParamId::kCompThresh, 0)) == -12.0f);
    CHECK(q.Drain(s) == 1);
    CHECK(s.Physical(BandId(ParamId::kCompThresh, 0)) == -30.0f);
    CHECK(s.Get(ParamId::kBrightness) == 3);
    CHECK(s.Get(ParamId::kUiPreset) == 3 && s.Get(ParamId::kUiEdited) == 0);
    CHECK(q.Empty());

    // full ring: the producer is told, nothing is lost
    int pushed = 0;
    while(Command* d = q.Begin())
    {
        d->values.Defaults();
        d->mask = flag::kPreset;
        q.Commit();
        ++pushed;
    }
    CHECK(pushed == 4);
    CHECK(q.Drain(s) == 4 && q.Begin() != nullptr);
}
