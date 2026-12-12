// SHIFT (core/shift.h, TARGETS.md): the shift parameter moves by the knob's travel, the
// primary holds while SHIFT is down and carries on from the same value after, and nothing
// jumps either way.
#include <cmath>

#include "core/engine_map.h"
#include "core/shift.h"
#include "test.h"

using namespace pollen::core;

namespace
{
bool Near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

ParamStore& Store()
{
    static ParamStore s;
    s.Defaults();
    return s;
}
} // namespace

TEST(shift_moves_the_shift_parameter_and_holds_the_primary)
{
    ParamStore& st = Store();
    ShiftLayer  sh;
    KnobInputs  k;
    k[kK3] = 0.3f; // LOW at -4.8 dB
    ParamSet ps;
    st.Snapshot(ps);
    const float low0 = ToEngine(ps, k).eq.low_db, hpf0 = st.Physical(ParamId::kHpf);

    // SHIFT down, K3 turned a quarter: HPF moves a quarter of its range, LOW stays
    sh.SetDown(true);
    KnobInputs seen = k;
    CHECK(!sh.Process(seen, st) && sh.Active());
    int32_t hpf_steps = 0;
    for(int i = 1; i <= 25; ++i) // over 25 blocks, a little at a time
    {
        seen      = k;
        seen[kK3] = 0.3f + 0.01f * static_cast<float>(i);
        sh.Process(seen, st);
        st.Snapshot(ps);
        CHECK(Near(ToEngine(ps, seen).eq.low_db, low0, 1e-6f)); // the primary holds
    }
    hpf_steps = st.Get(ParamId::kHpf) - Def(ParamId::kHpf).def;
    METRIC("shift: K3 +25%% with SHIFT: HPF %+d of %d steps (%.0f -> %.0f Hz), LOW held at %.1f dB", hpf_steps,
           ShiftRange(ParamId::kHpf), double(hpf0), double(st.Physical(ParamId::kHpf)), double(low0));
    CHECK(std::abs(hpf_steps - ShiftRange(ParamId::kHpf) / 4) <= 1);

    // SHIFT up with the knob at 0.55: LOW carries on from -4.8 dB, then follows the knob
    sh.SetDown(false);
    seen = k;
    seen[kK3] = 0.55f;
    CHECK(sh.Process(seen, st) && !sh.Active());
    st.Snapshot(ps);
    const float after = ToEngine(ps, seen).eq.low_db;
    METRIC("shift: released at K3 55%%: LOW %.2f dB (was %.2f), BASE now %.1f dB", double(after), double(low0),
           double(st.Physical(ParamId::kLowGain)));
    CHECK(Near(after, low0, 0.051f));
    seen[kK3] = 0.65f;
    st.Snapshot(ps);
    CHECK(Near(ToEngine(ps, seen).eq.low_db, low0 + 2.4f, 0.06f)); // + 10% of 24 dB
}

TEST(shift_ignores_flicker_and_leaves_the_minis_alone)
{
    ParamStore& st = Store();
    ShiftLayer  sh;
    KnobInputs  k;
    sh.SetDown(true);
    sh.Process(k, st);
    const int32_t tilt = st.Get(ParamId::kTilt);
    for(int i = 0; i < 2000; ++i) // the ADC's last bits: +-1/1000
    {
        KnobInputs n = k;
        n[kK5]       = 0.5f + ((i * 7) % 3 - 1) * 0.001f;
        n[kMiniR]    = 0.7f;
        sh.Process(n, st);
        CHECK(n[kMiniR] == 0.7f); // LIMIT has no shift: still live
    }
    CHECK(st.Get(ParamId::kTilt) == tilt);
    // TYPE wraps: SHIFT taken up with K1 moved from 0 to full keeps the same type
    st.Set(ParamId::kGlitchType, 3);
    sh.SetDown(false);
    sh.Process(k, st);
    sh.SetDown(true);
    KnobInputs t;
    t[kK1] = 0.0f;
    sh.Process(t, st);
    sh.SetDown(false);
    t[kK1] = 1.0f;
    sh.Process(t, st);
    ParamSet ps;
    st.Snapshot(ps);
    CHECK(static_cast<int>(ToGlitch(ps, t).type) == 3);
}
