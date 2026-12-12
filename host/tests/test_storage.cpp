// Saved state and user presets in flash: the record format, the settings ring, the
// preset journal, and power cuts at every point of a write (ROADMAP M1: settings
// survive pulls during a save; old or new, never corrupt).
#include <cmath>
#include <cstring>
#include "core/presets.h"
#include "core/settings.h"
#include "fake_flash.h"
#include "test.h"

using namespace pollen::core;
using test::FakeFlash;

namespace
{
// A state that differs from the defaults in every kind of parameter.
ParamSet State(int variant)
{
    ParamSet p;
    p.Defaults();
    for(int i = 0; i < kNumParams; ++i)
    {
        const ParamDef& d = Def(i);
        p.raw[i]          = d.min + (i * 7 + variant * 13) % (d.max - d.min + 1);
    }
    return p;
}

bool SameMasked(const ParamSet& a, const ParamSet& b, uint16_t mask)
{
    for(int i = 0; i < kNumParams; ++i)
        if((Def(i).flags & mask) && a.raw[i] != b.raw[i])
            return false;
    return true;
}

FakeFlash& Flash()
{
    static FakeFlash f;
    return f;
}
} // namespace

TEST(storage_record_round_trip_and_tags)
{
    static uint8_t buf[4096];
    const ParamSet a   = State(1);
    const int      len = Encode(a, RecordKind::kSettings, 0, 7, 0, buf, sizeof(buf));
    METRIC("settings record %d bytes, a preset %d bytes (half-sector limit %d)", len,
           Encode(a, RecordKind::kPreset, 0, 0, 0, buf + 2048, 2040), kHalf - 8);
    RecordInfo info;
    CHECK(Check(buf, sizeof(buf), info) && info.sequence == 7 && info.kind == RecordKind::kSettings);
    ParamSet b;
    b.Defaults();
    Decode(buf, info, b);
    CHECK(SameMasked(a, b, flag::kSaved));

    // one flipped bit anywhere: rejected
    int caught = 0;
    for(int i = 0; i < len; ++i)
    {
        buf[i] ^= 0x10;
        caught += Check(buf, sizeof(buf), info) ? 0 : 1;
        buf[i] ^= 0x10;
    }
    CHECK(caught == len);

    // an unknown id is skipped, a missing one keeps its default, out-of-range values clamp
    const int lim = Index(ParamId::kCeiling);
    for(int k = 0; k < (len - kHeaderBytes) / kPairBytes; ++k)
    {
        uint8_t* q = buf + kHeaderBytes + k * kPairBytes;
        if(rec::Get16(q) == Index(ParamId::kLowGain))
            rec::Put16(q, 999); // unknown
        if(rec::Get16(q) == lim)
            rec::Put32(q + 4, 5000u); // too high
    }
    rec::Put32(buf + 16, 0);
    rec::Put32(buf + 16, Crc32(buf, len));
    CHECK(Check(buf, sizeof(buf), info));
    b.Defaults();
    Decode(buf, info, b);
    CHECK(b.Get(ParamId::kLowGain) == Def(ParamId::kLowGain).def);
    CHECK(b.Get(ParamId::kCeiling) == Def(ParamId::kCeiling).max);

    // a newer format version is not read (downgraded firmware: defaults, not misread)
    rec::Put16(buf + 4, kFormatVersion + 1);
    CHECK(!Check(buf, sizeof(buf), info));
}

TEST(storage_presets_hold_the_sound_only)
{
    static uint8_t buf[2048];
    ParamSet       a = State(2), b;
    const int      n = Encode(a, RecordKind::kPreset, 3, 0, 2, buf, sizeof(buf));
    RecordInfo     info;
    CHECK(n > 0 && Check(buf, sizeof(buf), info) && info.origin == 2 && info.slot == 3);
    b.Defaults();
    b.Set(ParamId::kBrightness, 2);
    Decode(buf, info, b);
    CHECK(SameMasked(a, b, flag::kPreset));
    CHECK(b.Get(ParamId::kBrightness) == 2 && b.Get(ParamId::kBypass) == 0 && b.Get(ParamId::kUiPage) == 1);
    int sound = 0, rig = 0;
    for(int i = 0; i < kNumParams; ++i)
        (Def(i).flags & flag::kPreset ? sound : rig) += 1;
    METRIC("%d parameters in a preset; %d more in the saved state only (SYSTEM, UI state)", sound, rig);
}

TEST(storage_ring_saves_restores_and_wraps)
{
    FakeFlash& f = Flash();
    f          = FakeFlash();
    ParamSet out;
    {
        Storage<FakeFlash> s(f);
        CHECK(s.Boot(out) == BootState::kBlank);
        for(int k = 0; k < 20; ++k)
            CHECK(s.SaveSettings(State(k)));
    }
    Storage<FakeFlash> s(f);
    CHECK(s.Boot(out) == BootState::kRestored);
    CHECK(SameMasked(out, State(19), flag::kSaved));
    CHECK(f.nor_violations == 0);
    METRIC("20 saves over the 6-sector ring: %d erases (one per save), newest restored", f.erases);
}

TEST(storage_settings_survive_a_power_cut_anywhere)
{
    // Save A, then cut the power at every point of saving B: the next power-up must
    // restore exactly A or exactly B.
    FakeFlash&     f = Flash();
    const ParamSet a = State(3), b = State(4);
    int            trials = 0, got_a = 0, got_b = 0, bad = 0;
    for(long cut = 0; cut <= kSector + kHeaderBytes + kNumParams * kPairBytes + 64;
         cut += (cut < kSector ? 61 : 1), ++trials)
    {
        f = FakeFlash();
        {
            Storage<FakeFlash> s(f);
            ParamSet           x;
            s.Boot(x);
            for(int k = 0; k < 4 + int(cut % 5); ++k) // some history, varying the sector
                s.SaveSettings(State(10 + k));
            s.SaveSettings(a);
            f.budget = cut;
            s.SaveSettings(b);
        }
        f.PowerUp();
        Storage<FakeFlash> s(f);
        ParamSet           out;
        const BootState    st = s.Boot(out);
        if(st == BootState::kRestored && SameMasked(out, a, flag::kSaved))
            ++got_a;
        else if(st == BootState::kRestored && SameMasked(out, b, flag::kSaved))
            ++got_b;
        else
            ++bad;
    }
    METRIC("%d cut points during a save: %d restored the previous state, %d the new one, %d neither", trials, got_a,
           got_b, bad);
    CHECK(bad == 0 && got_a > 0 && got_b > 0);
}

TEST(storage_preset_slots_survive_a_power_cut_anywhere)
{
    // U3 and U4 share a sector. With U4 saved, cut the power at every point of saving U3
    // (and again during the repair at the next power-up): U4 must always survive, and
    // U3 must be the old version or the new one.
    FakeFlash&     f    = Flash();
    const ParamSet old3 = State(5), new3 = State(6), keep4 = State(7);
    int            trials = 0, old_seen = 0, new_seen = 0, bad = 0, repairs = 0;
    for(long cut = 0; cut <= 21000; cut += (cut % 4096 < 64 || cut % 4096 > 4000 ? 1 : 97), ++trials)
    {
        f = FakeFlash();
        {
            Storage<FakeFlash> s(f);
            ParamSet           x;
            s.Boot(x);
            CHECK(s.SavePreset(2, old3, 3) && s.SavePreset(3, keep4, 1));
            f.budget = cut;
            s.SavePreset(2, new3, 4);
        }
        // a second cut, during the next power-up's repair, on some trials
        if(trials % 3 == 0)
        {
            f.PowerUp();
            f.budget = (cut * 7) % 9000;
            Storage<FakeFlash> s(f);
            ParamSet           x;
            s.Boot(x);
        }
        f.PowerUp();
        const int          erases = f.erases;
        Storage<FakeFlash> s(f);
        ParamSet           x;
        s.Boot(x);
        repairs += f.erases > erases ? 1 : 0;

        ParamSet   u3, u4;
        RecordInfo i3, i4;
        u3.Defaults();
        u4.Defaults();
        const bool ok3 = s.LoadPreset(2, u3) && s.PresetInfo(2, i3);
        const bool ok4 = s.LoadPreset(3, u4) && s.PresetInfo(3, i4);
        if(!ok4 || !SameMasked(u4, keep4, flag::kPreset) || i4.origin != 1 || !ok3)
            ++bad;
        else if(SameMasked(u3, old3, flag::kPreset) && i3.origin == 3)
            ++old_seen;
        else if(SameMasked(u3, new3, flag::kPreset) && i3.origin == 4)
            ++new_seen;
        else
            ++bad;
    }
    METRIC("%d cut points during a preset save (a third also cut during the repair): old %d, new %d, "
           "neither %d; %d power-ups had a write to finish or a journal to clear",
           trials, old_seen, new_seen, bad, repairs);
    CHECK(bad == 0 && old_seen > 0 && new_seen > 0);
    CHECK(f.nor_violations == 0);
}

TEST(storage_presets_load_over_the_rig)
{
    FakeFlash& f = Flash();
    f          = FakeFlash();
    Storage<FakeFlash> s(f);
    ParamSet           cur;
    s.Boot(cur);
    ParamSet p = State(8);
    CHECK(s.SavePreset(15, p, 0));
    CHECK(!s.LoadPreset(14, cur)); // empty slot: nothing happens
    RecordInfo info;
    CHECK(!s.PresetInfo(0, info) && s.PresetInfo(15, info));

    cur.Defaults();
    cur.Set(ParamId::kBrightness, 4);
    cur.Set(ParamId::kKnobPop, 2);
    CHECK(s.LoadPreset(15, cur));
    CHECK(SameMasked(cur, p, flag::kPreset));
    CHECK(cur.Get(ParamId::kBrightness) == 4 && cur.Get(ParamId::kKnobPop) == 2);
}

TEST(storage_autosave_waits_for_the_edits_to_stop)
{
    Autosave a;
    a.Reset(0);
    CHECK(!a.Tick(0, 0));
    CHECK(!a.Tick(100, 1)); // an edit
    CHECK(!a.Tick(2000, 2));
    CHECK(!a.Tick(4999, 2)); // 2.999 s after the last edit
    CHECK(a.Tick(5000, 2));
    a.Saved();
    CHECK(!a.Tick(9000, 2)); // saved; nothing new
    CHECK(!a.Tick(9001, 3));
    CHECK(a.Tick(12001, 3));
}

TEST(storage_reference_slots_round_trip_and_survive_a_power_cut)
{
    // SCOPE's R1-R4 share sector 14 and go through the presets' journal. With R2 stored,
    // cut the power at every point of storing R1 (and again during the repair on some
    // trials): R2 always survives, R1 is old or new, and the presets are untouched.
    FakeFlash& f = Flash();
    int8_t     a[128], b[128], keep[128];
    for(int c = 0; c < 128; ++c)
    {
        a[c]    = int8_t(c - 64);
        b[c]    = int8_t(64 - c);
        keep[c] = int8_t((c * 7) % 120 - 60);
    }
    int trials = 0, old_seen = 0, new_seen = 0, bad = 0;
    for(long cut = 0; cut <= 21000; cut += (cut % 4096 < 64 || cut % 4096 > 4000 ? 1 : 97), ++trials)
    {
        f = FakeFlash();
        {
            Storage<FakeFlash> s(f);
            ParamSet           x;
            s.Boot(x);
            CHECK(s.SaveReference(0, a, -200) && s.SaveReference(1, keep, -315) && s.SavePreset(0, State(3), 2));
            f.budget = cut;
            s.SaveReference(0, b, -180);
        }
        if(trials % 3 == 0)
        {
            f.PowerUp();
            f.budget = (cut * 7) % 9000;
            Storage<FakeFlash> s(f);
            ParamSet           x;
            s.Boot(x);
        }
        f.PowerUp();
        Storage<FakeFlash> s(f);
        ParamSet           x, u1;
        s.Boot(x);
        int8_t  r1[128], r2[128];
        int16_t l1 = 0, l2 = 0;
        u1.Defaults();
        const bool ok1 = s.LoadReference(0, r1, l1), ok2 = s.LoadReference(1, r2, l2);
        if(!ok2 || l2 != -315 || std::memcmp(r2, keep, 128) != 0 || !ok1 || !s.LoadPreset(0, u1)
           || !SameMasked(u1, State(3), flag::kPreset))
            ++bad;
        else if(l1 == -200 && std::memcmp(r1, a, 128) == 0)
            ++old_seen;
        else if(l1 == -180 && std::memcmp(r1, b, 128) == 0)
            ++new_seen;
        else
            ++bad;
    }
    // CLEAR empties a slot; an empty slot loads nothing
    f = FakeFlash();
    Storage<FakeFlash> s(f);
    ParamSet           x;
    s.Boot(x);
    int8_t  r[128];
    int16_t l = 0;
    const bool empty_at_first = !s.LoadReference(3, r, l);
    CHECK(s.SaveReference(3, a, -100) && s.LoadReference(3, r, l) && l == -100 && std::memcmp(r, a, 128) == 0);
    CHECK(s.SaveReference(3, a, 0, true) && !s.LoadReference(3, r, l));
    METRIC("reference slots: %d cut points while storing R1 (a third also cut during the repair): old %d, new %d, "
           "neither %d; empty at first %s, CLEAR empties",
           trials, old_seen, new_seen, bad, empty_at_first ? "yes" : "no");
    CHECK(bad == 0 && old_seen > 0 && new_seen > 0 && empty_at_first);
    CHECK(f.nor_violations == 0);
}

namespace
{
Target SomeTarget(int v)
{
    Target t;
    t.valid       = true;
    t.trace.level = static_cast<int16_t>(-200 - v);
    for(int c = 0; c < ScopeData::kColumns; ++c)
        t.trace.shape[c] = static_cast<int8_t>((c * 5 + v) % 200 - 100);
    t.loud     = static_cast<int16_t>(-95 + v);
    t.plr      = static_cast<int16_t>(88 + v);
    t.side_mid = static_cast<uint16_t>(1234 + v);
    t.gr[0]    = 31;
    t.gr[1]    = static_cast<int16_t>(-v);
    t.gr[2]    = 17;
    return t;
}

bool SameTarget(const Target& a, const Target& b)
{
    return a.valid == b.valid && a.trace.level == b.trace.level
           && std::memcmp(a.trace.shape, b.trace.shape, sizeof a.trace.shape) == 0 && a.loud == b.loud
           && a.plr == b.plr && a.side_mid == b.side_mid && a.gr[0] == b.gr[0] && a.gr[1] == b.gr[1]
           && a.gr[2] == b.gr[2];
}
} // namespace

TEST(storage_presets_carry_their_target)
{
    // TARGETS.md P2: a preset holds its sound and its target, as extra pairs that
    // firmware from before M7 skips.
    static uint8_t buf[2048];
    const ParamSet a = State(3);
    const Target   t = SomeTarget(5);
    const int      n = Encode(a, RecordKind::kPreset, 1, 0, 0, buf, kHalf - 8, &t);
    METRIC("a preset with its target: %d bytes (half-sector limit %d)", n, kHalf - 8);
    RecordInfo info;
    CHECK(n > 0 && Check(buf, kHalf - 8, info));
    ParamSet b;
    Target   got;
    b.Defaults();
    Decode(buf, info, b, &got);
    CHECK(SameMasked(a, b, flag::kPreset) && SameTarget(t, got));

    // Old firmware: Decode without a target, same sound.
    ParamSet c;
    c.Defaults();
    Decode(buf, info, c);
    CHECK(SameMasked(a, c, flag::kPreset));

    // A preset saved before M7 (no target pairs): NO TARGET.
    const int n0 = Encode(a, RecordKind::kPreset, 1, 0, 0, buf, kHalf - 8);
    CHECK(n0 > 0 && n0 < n && Check(buf, kHalf - 8, info));
    got = t;
    Decode(buf, info, b, &got);
    CHECK(!got.valid);

    // A target of an unknown layout (a later firmware's): ignored, the sound still loads.
    Encode(a, RecordKind::kPreset, 1, 0, 0, buf, kHalf - 8, &t);
    for(int k = 0; k < (n - kHeaderBytes) / kPairBytes; ++k)
    {
        uint8_t* q = buf + kHeaderBytes + k * kPairBytes;
        if(rec::Get16(q) == target::kId0)
            rec::Put16(q + 6, target::kLayout + 1);
    }
    rec::Put32(buf + 16, 0);
    rec::Put32(buf + 16, Crc32(buf, n));
    CHECK(Check(buf, kHalf - 8, info));
    c.Defaults();
    Decode(buf, info, c, &got);
    CHECK(!got.valid && SameMasked(a, c, flag::kPreset));
}

TEST(storage_target_survives_slots_and_power_up)
{
    FakeFlash& f = Flash();
    f            = FakeFlash();
    {
        Storage<FakeFlash> s(f);
        ParamSet           cur;
        Target             t;
        s.Boot(cur, &t);
        CHECK(!t.valid);
        const Target t1 = SomeTarget(1), t2 = SomeTarget(2);
        CHECK(s.SavePreset(4, State(1), 2, &t1) && s.SavePreset(5, State(2), 0)); // U6 without one
        CHECK(s.SaveSettings(State(4), &t2));
    }
    f.PowerUp();
    Storage<FakeFlash> s(f);
    ParamSet           cur;
    Target             t;
    CHECK(s.Boot(cur, &t) == BootState::kRestored && SameTarget(t, SomeTarget(2)));
    CHECK(s.LoadPreset(4, cur, &t) && SameTarget(t, SomeTarget(1)));
    CHECK(s.LoadPreset(5, cur, &t) && !t.valid);
}

TEST(target_take_keeps_what_it_heard)
{
    // 10 s of 5 ms windows: a steady -18 dBFS RMS with peaks at -6, side 0.2 of mid,
    // and analyser frames of a pink-ish slope; gain reduction 3, 2, 1 dB.
    TargetTaker tk;
    const float power = std::pow(10.0f, -1.8f), peak = std::pow(10.0f, -0.3f);
    for(int i = 0; i < 2000; ++i)
        tk.Window(peak, power, 0.2f * power, power);
    float raw[ScopeData::kColumns];
    for(int c = 0; c < ScopeData::kColumns; ++c)
        raw[c] = static_cast<float>(-30.0 - 3.0 * std::log2(ScopeColumnHz(c) / 1000.0));
    for(int k = 0; k < 230; ++k)
        tk.Frame(raw);
    const float gr[3] = {3.0f, 2.0f, 1.0f};
    for(int k = 0; k < 100; ++k)
        tk.Gr(gr);
    const Target t = tk.Finish();
    METRIC("take: %.1f s, loud %.1f dBFS, PLR %.1f dB, side/mid %.3f, GR %.1f %.1f %.1f dB", tk.Seconds(),
           t.LoudDb(), t.PlrDb(), t.SideMid(), t.GrDb(0), t.GrDb(1), t.GrDb(2));
    CHECK(t.valid && std::fabs(t.LoudDb() + 18.0f) < 0.06f && std::fabs(t.PlrDb() - 12.0f) < 0.06f);
    CHECK(std::fabs(t.SideMid() - 0.2f) < 0.001f && t.gr[0] == 30 && t.gr[2] == 10);
    double worst = 0.0;
    for(int c = 0; c < ScopeData::kColumns; ++c)
        worst = std::fmax(worst, std::fabs(double(t.Db(c) - raw[c])));
    CHECK(worst <= 0.3);
    CHECK(!TargetTaker().Finish().valid); // heard nothing: no target
}
