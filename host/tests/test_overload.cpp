// The overload response (core/overload.h), forced with synthetic CPU counts.
#include "core/meters.h"
#include "core/overload.h"
#include "test.h"

using namespace pollen;
using core::OverloadGuard;

namespace
{
// Frames of 33 ms, each with `hot` and `warm` blocks over the thresholds.
struct Rig
{
    OverloadGuard g;
    uint32_t      t = 1000, hot = 0, warm = 0;
    int32_t       true_peak = 2; // 4X
    int           notices   = 0;
    void          Frame(uint32_t h, uint32_t w)
    {
        hot += h;
        warm += w;
        if(g.Update(t += 33, hot, warm, true_peak))
            ++notices;
    }
};
} // namespace

TEST(overload_steps_true_peak_off_after_100_ms_hot)
{
    Rig r;
    r.Frame(0, 0);
    for(int i = 0; i < 3; ++i) // 99 ms hot: not yet
        r.Frame(1, 1);
    CHECK(r.g.Get() == OverloadGuard::kNone);
    r.Frame(1, 1);
    CHECK(r.g.Get() == OverloadGuard::kTruePeakOff && r.notices == 1);
    METRIC("overload: TRUE PEAK OFF after %d ms of blocks over 85%%", 4 * 33);

    // still warm: no step further down (none exists in M3) and no more notices
    for(int i = 0; i < 100; ++i)
        r.Frame(1, 1);
    CHECK(r.g.Get() == OverloadGuard::kTruePeakOff && r.notices == 1);

    // the player sets TRUE PEAK again: the step is undone, and can come back
    r.true_peak = 1;
    r.Frame(0, 0);
    CHECK(r.g.Get() == OverloadGuard::kNone);
    for(int i = 0; i < 5; ++i)
        r.Frame(1, 1);
    CHECK(r.g.Get() == OverloadGuard::kTruePeakOff && r.notices == 2);
}

TEST(overload_ignores_short_peaks_and_nothing_to_cut)
{
    Rig r;
    r.Frame(0, 0);
    // a hot frame every other frame: never 100 ms in a row
    for(int i = 0; i < 100; ++i)
        r.Frame(i % 2, 1);
    CHECK(r.g.Get() == OverloadGuard::kNone && r.notices == 0);

    // TRUE PEAK already OFF: no step, no notice
    Rig off;
    off.true_peak = 0;
    off.Frame(0, 0);
    for(int i = 0; i < 100; ++i)
        off.Frame(1, 1);
    CHECK(off.g.Get() == OverloadGuard::kNone && off.notices == 0);
}

TEST(overload_counts_come_from_the_meters)
{
    EngineMeters                e;
    core::MeterPublisher        pub;
    core::Seqlock<core::Meters> out;
    core::Meters                m;
    pub.Init(0.001f);
    pub.Block(e, 0.70f, out);
    pub.Block(e, 0.80f, out);
    pub.Block(e, 0.90f, out);
    out.Read(m);
    CHECK(m.hot_blocks == 1 && m.warm_blocks == 2);
}
