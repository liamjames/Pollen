// The CV outs' sources (core/cv_sources.h): each polarity's span, OFFSET, the clamp, the
// level followers.
#include <cmath>
#include "core/cv_sources.h"
#include "core/params.h"
#include "test.h"

using namespace pollen;
using core::CvPolarity;
using core::CvSource;

namespace
{
bool Near(float a, float b, float tol = 1e-4f) { return std::fabs(a - b) <= tol; }
} // namespace

TEST(cv_polarities_span_the_jack)
{
    core::CvInputs in;
    // a unipolar source at its ends: 0 dB and 12 dB of band gain reduction
    in.gr_db[0] = 0.0f;
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kUni, 0.0f, in), 0.0f));
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kBi, 0.0f, in), -5.0f));
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kNeg, 0.0f, in), 0.0f));
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kInvert, 0.0f, in), 5.0f));
    in.gr_db[0] = 12.0f;
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kUni, 0.0f, in), 5.0f));
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kBi, 0.0f, in), 5.0f));
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kNeg, 0.0f, in), -5.0f));
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kInvert, 0.0f, in), 0.0f));
    in.gr_db[0] = 6.0f;
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kUni, 0.0f, in), 2.5f));
    in.gr_db[0] = 30.0f; // past the full scale: held at 5 V
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kUni, 0.0f, in), 5.0f));

    // a bipolar source (the band difference): 0 dB sits at 0 V on +-5V and mid-way on 0-5V
    in.diff_db[1] = 0.0f;
    CHECK(Near(core::CvVolts(CvSource::kDiffM, CvPolarity::kBi, 0.0f, in), 0.0f));
    CHECK(Near(core::CvVolts(CvSource::kDiffM, CvPolarity::kUni, 0.0f, in), 2.5f));
    in.diff_db[1] = -10.0f;
    CHECK(Near(core::CvVolts(CvSource::kDiffM, CvPolarity::kBi, 0.0f, in), -5.0f));
    CHECK(Near(core::CvVolts(CvSource::kDiffM, CvPolarity::kUni, 0.0f, in), 0.0f));
    in.diff_db[1] = 5.0f;
    CHECK(Near(core::CvVolts(CvSource::kDiffM, CvPolarity::kBi, 0.0f, in), 2.5f));

    // OFFSET adds after POLARITY, and the jack clamps at +-5 V
    in.gr_db[0] = 6.0f;
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kUni, -2.5f, in), 0.0f));
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kUni, 4.0f, in), 5.0f));
    CHECK(Near(core::CvVolts(CvSource::kGrLo, CvPolarity::kNeg, -4.0f, in), -5.0f));
    // OFF: the OFFSET alone (a fixed voltage)
    CHECK(Near(core::CvVolts(CvSource::kOff, CvPolarity::kInvert, 0.0f, in), 0.0f));
    CHECK(Near(core::CvVolts(CvSource::kOff, CvPolarity::kUni, 1.3f, in), 1.3f));

    // levels: -60 dBFS and below 0 V, 0 dBFS 5 V; the ramps follow the phase
    in.out_db = -60.0f;
    CHECK(Near(core::CvVolts(CvSource::kOutLevel, CvPolarity::kUni, 0.0f, in), 0.0f));
    in.out_db = -30.0f;
    CHECK(Near(core::CvVolts(CvSource::kOutLevel, CvPolarity::kUni, 0.0f, in), 2.5f));
    in.out_db = 0.0f;
    CHECK(Near(core::CvVolts(CvSource::kOutLevel, CvPolarity::kUni, 0.0f, in), 5.0f));
    in.bar_phase = 0.25f;
    CHECK(Near(core::CvVolts(CvSource::kBar, CvPolarity::kUni, 0.0f, in), 1.25f));
    METRIC("CV: every polarity spans its range, OFFSET adds, the jack clamps at +-5 V");
}

TEST(cv_sources_match_the_names)
{
    // core::CvSource follows names::kCvSrc; the parameter's range covers them all
    CHECK(static_cast<int>(CvSource::kCount) == static_cast<int>(sizeof(core::names::kCvSrc) / sizeof(char*)));
    const core::ParamDef& d = core::Def(core::ParamId::kCvSource);
    CHECK(d.max == static_cast<int>(CvSource::kCount) - 1);
    // six ids per out setting, each flagged, the defaults the M6 wiring had
    for(int o = 0; o < core::kNumCvOuts; ++o)
    {
        CHECK(core::Def(core::OutId(core::ParamId::kCvSource, o)).flags & core::flag::kOut);
        CHECK(core::Def(core::OutId(core::ParamId::kCvOffset, o)).flags & core::flag::kOut);
        CHECK(core::Def(core::OutId(core::ParamId::kCvSource, o)).id == core::OutId(core::ParamId::kCvSource, o));
        CHECK(!(core::Def(core::OutId(core::ParamId::kCvSource, o)).flags & core::flag::kPreset));
    }
    CHECK(core::Def(core::OutId(core::ParamId::kCvSource, 4)).def == static_cast<int>(CvSource::kEnv));
    CHECK(core::Def(core::OutId(core::ParamId::kCvSource, 5)).def == static_cast<int>(CvSource::kRandom));
    CHECK(core::Def(core::OutId(core::ParamId::kCvPolarity, 5)).def == static_cast<int>(CvPolarity::kBi));
}

TEST(cv_level_follower_rises_fast_falls_slow)
{
    core::LevelFollower f;
    f.Init(1000.0f); // a block a millisecond
    int up = 0;
    while(f.Process(1.0f) < -3.0f && up < 1000) // from silence to within 3 dB of 0 dBFS
        ++up;
    int down = 0;
    while(f.Process(0.001f) > -30.0f && down < 5000) // 0 dBFS to half-way to -60
        ++down;
    METRIC("CV level follower: %d ms to rise within 3 dB, %d ms to fall 30 dB of 60", up, down);
    CHECK(up > 10 && up < 60);
    CHECK(down > 100 && down < 400);
}
