// UI: canvas rules, value formatting, the input model and the page logic.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include "core/params.h"
#include "test.h"
#include "ui/canvas.h"
#include "ui/format.h"
#include "ui/input.h"
#include "ui/ui.h"

using namespace pollen;
using core::ParamId;
using ui::Ev;

namespace
{
struct CountingHost : ui::UiHost
{
    int  init = 0, loaded = 0, saved = 0, peaks_reset = 0;
    void ResetCpuPeaks() override { ++peaks_reset; }
    int               take_what = -1, chosen = -2, chooses = 0;
    bool              has_target = false;
    core::ParamStore* store      = nullptr; // set: ChooseTarget writes UI TARGET as the firmware does
    bool              ChooseTarget(int ref) override
    {
        chosen = ref;
        ++chooses;
        if(store)
            store->Set(ParamId::kUiTarget, ref < 0 ? 0 : core::kTargetRef0 + ref);
        return true;
    }
    bool PresetHasTarget(int) const override { return has_target; }
    int  used[25] = {}; // user slots in use: origin + 1
    bool full     = false;
    void InitAll() override { ++init; }
    core::MidiMap     map;
    int               cleared = 0;
    bool              waiting = false;
    bool              LearnCc(int ch, int cc, ParamId id) override { return map.Learn(ch, cc, id); }
    void              ClearLearnt() override { ++cleared, map.Clear(); }
    int               LearntCount() const override { return map.Count(); }
    void              LearnWaiting(bool on) override { waiting = on; }
    bool LoadPreset(int slot, int what) override
    {
        if(full)
            return false;
        loaded    = slot;
        take_what = what;
        return true;
    }
    bool SavePreset(int slot) override
    {
        saved      = slot;
        used[slot] = 1 + 3; // as if it started from F3
        return true;
    }
    bool UserSlot(int slot, int& origin) const override
    {
        origin = used[slot] - 1;
        return used[slot] > 0;
    }
};

// True if `text` is drawn at (x, y) in `c`: every pixel of its cell as the font draws it.
bool HasText(const ui::Canvas& c, int x, int y, const char* text, const ui::Font& f, bool inverse = false)
{
    ui::Canvas t;
    if(inverse)
        t.InvText(x, y, text, f);
    else
        t.Text(x, y, text, f);
    const int w = ui::Canvas::Width(text, f);
    for(int yy = y; yy < y + f.height; ++yy)
        for(int xx = x; xx < x + w && xx < ui::kWidth; ++xx)
            if(t.Get(xx, yy) != c.Get(xx, yy))
                return false;
    return true;
}

std::string Fmt(ParamId id, float v)
{
    char out[ui::kValueChars];
    ui::FormatValue(id, core::ToRaw(id, v), out);
    return out;
}
} // namespace

TEST(ui_canvas_text_follows_libdaisy)
{
    ui::Canvas c;
    // a character that would cross the right edge (or the region's) is not drawn, nor anything after it
    CHECK(c.Text(120, 0, "AB", ui::kFont6x8) == 126);
    CHECK(c.Text(0, 10, "ABCDEF", ui::kFont6x8, true, 20) == 18);
    bool past = false;
    for(int y = 10; y < 18; ++y)
        for(int x = 18; x < 40; ++x)
            past = past || c.Get(x, y);
    CHECK(!past);
    // nothing may cross row 31: a glyph that would is dropped whole
    ui::Canvas d;
    CHECK(d.Text(0, 26, "A", ui::kFont6x8) == 0);
    // inverse text: a lit 1 px margin all round
    ui::Canvas e;
    CHECK(e.InvText(0, 0, "EQ", ui::kFont6x8) == 14);
    for(int x = 0; x <= 13; ++x)
        CHECK(e.Get(x, 0) && e.Get(x, 8));
    for(int y = 0; y <= 8; ++y)
        CHECK(e.Get(0, y) && e.Get(13, y));
    // SSD1306 page order
    ui::Canvas f;
    f.Set(5, 9);
    CHECK(f.Data()[5 + 128] == 0x02);
}

TEST(ui_values_format_as_ux_says)
{
    CHECK(Fmt(ParamId::kLowGain, 3.5f) == "+3.5");
    CHECK(Fmt(ParamId::kLowGain, -12.0f) == "-12");
    CHECK(Fmt(ParamId::kLowGain, 0.0f) == "0");
    CHECK(Fmt(ParamId::kCeiling, -0.3f) == "-0.3");
    CHECK(Fmt(core::BandId(ParamId::kCompThresh, 1), -18.0f) == "-18");
    CHECK(Fmt(ParamId::kCompDrive, 12.0f) == "12");
    CHECK(Fmt(ParamId::kLowFreq, 100.0f) == "100");
    CHECK(Fmt(ParamId::kBellFreq, 1000.0f) == "1.0K");
    CHECK(Fmt(ParamId::kHighFreq, 12000.0f) == "12K");
    CHECK(Fmt(ParamId::kHpf, 0.0f) == "OFF");
    CHECK(Fmt(core::BandId(ParamId::kCompAttack, 0), 0.1f) == "0.1");
    CHECK(Fmt(core::BandId(ParamId::kCompAttack, 0), 10.0f) == "10");
    CHECK(Fmt(core::BandId(ParamId::kCompRelease, 0), 150.0f) == "150");
    CHECK(Fmt(core::BandId(ParamId::kCompRatio, 0), 4.0f) == "4:1");
    CHECK(Fmt(core::BandId(ParamId::kCompRatio, 0), 1.5f) == "1.5:1");
    CHECK(Fmt(core::BandId(ParamId::kCompRatio, 0), 50.0f) == "INF");
    CHECK(Fmt(ParamId::kSatMix, 0.62f) == "62");
    CHECK(Fmt(ParamId::kBellQ, 0.7f) == "0.71");
    CHECK(Fmt(core::BandId(ParamId::kCompChar, 2), 2) == "OPTO");
    CHECK(Fmt(ParamId::kSaver, 0) == "OFF");
}

TEST(ui_every_value_and_name_fits_its_place)
{
    // UX.md: focus values <= 7 characters and, with their unit, inside x 0-76; names in
    // the header with the band prefix (ALL) inside x 23-104 for a 3-letter tag.
    int checked = 0, worst_px = 0;
    for(int i = 0; i < core::kNumParams; ++i)
    {
        const core::ParamDef& d = core::Def(i);
        for(int32_t r = d.min; r <= d.max; ++r, ++checked)
        {
            char v[ui::kValueChars + 8];
            ui::FormatValue(d.id, r, v);
            const char* unit = ui::UnitText(d.id, r, true);
            const int   px   = ui::Canvas::Width(v, ui::kFont11x18) + (*unit ? 1 + ui::Canvas::Width(unit, ui::kFont6x8) : 0);
            worst_px     = px > worst_px ? px : worst_px;
            CHECK_MSG(std::strlen(v) <= 7 && px <= 77, "%s raw %d: '%s' (%d px)", d.name, r, v, px);
        }
        const int name_px = ui::Canvas::Width(d.name, ui::kFont6x8) + ((d.flags & core::flag::kBand) ? 24 : 0);
        CHECK_MSG(23 + name_px <= 104, "%s does not fit the header", d.name);
    }
    METRIC("%d values formatted: all <= 7 characters; the widest, with its unit, %d px of 77", checked, worst_px);
}

TEST(ui_input_clicks_holds_and_both)
{
    ui::InputModel m;
    ui::Event      ev[ui::InputModel::kMaxEvents];
    ui::RawInput   in;
    auto           poll = [&](uint32_t t) { return m.Poll(t, in, ev); };

    in.right_down = true;
    CHECK(poll(0) == 0);
    in.right_down = false;
    CHECK(poll(300) == 1 && ev[0].type == Ev::kClickRight);

    in.left_down = true;
    CHECK(poll(1000) == 0);
    CHECK(poll(1799) == 0);
    CHECK(poll(1800) == 1 && ev[0].type == Ev::kHoldLeft); // at 0.8 s
    CHECK(poll(2500) == 0);                                  // once
    in.left_down = false;
    CHECK(poll(2600) == 0); // no click after a hold

    // both: no clicks or holds, BOTH_HOLD once at 3 s
    in.left_down = in.right_down = true;
    CHECK(poll(5000) == 0);
    CHECK(poll(5900) == 0);
    CHECK(poll(7999) == 0);
    CHECK(poll(8000) == 1 && ev[0].type == Ev::kBothHold);
    CHECK(poll(9000) == 0);
    in.left_down = false;
    CHECK(poll(9100) == 0);
    in.right_down = false;
    CHECK(poll(9200) == 0); // the last one released: still nothing

    in.left_steps  = 2;
    in.right_steps = -1;
    CHECK(poll(9300) == 2 && ev[0].type == Ev::kTurnLeft && ev[0].steps == 2 && ev[1].steps == -1);
}

TEST(ui_pages_and_edits)
{
    static core::ParamStore s;
    s.Defaults();
    s.Set(ParamId::kDetail, 1); // every setting listed (these tests reach the trims)
    CountingHost h;
    ui::Ui       u(s, h);
    uint32_t     t = 1000;
    auto         go = [&](Ev e, int steps = 0) { u.Input({e, steps}, t += 40); };
    auto         home = [&] { // SHIFT + a left turn
        u.Shift(true);
        go(Ev::kTurnLeft, 1);
        u.Shift(false);
    };

    CHECK(u.CurrentPage() == core::Page::kHome);
    // the ring (TARGETS.md): MATCH, CLOCK, TONE, COMP, SAT, LIMIT, PRESETS, then the rig's
    // pages (CV, MIDI, KNOBS, SYSTEM), and wraps. No GLITCH page.
    go(Ev::kTurnLeft, 1);
    CHECK(u.CurrentPage() == core::Page::kScope);
    go(Ev::kTurnLeft, 1);
    CHECK(u.CurrentPage() == core::Page::kClock);
    go(Ev::kTurnLeft, 1);
    CHECK(u.CurrentPage() == core::Page::kEq);
    go(Ev::kTurnLeft, 4);
    CHECK(u.CurrentPage() == core::Page::kPresets);
    go(Ev::kTurnLeft, 1);
    CHECK(u.CurrentPage() == core::Page::kCv);
    go(Ev::kTurnLeft, 1);
    CHECK(u.CurrentPage() == core::Page::kMidi);
    go(Ev::kTurnLeft, 1);
    CHECK(u.CurrentPage() == core::Page::kKnobs);
    go(Ev::kTurnLeft, -11);
    CHECK(u.CurrentPage() == core::Page::kSystem); // wrapped back past HOME
    // the left press is SHIFT and nothing else: a click or a hold changes nothing; SHIFT +
    // a left turn (either way) goes HOME
    go(Ev::kClickLeft);
    go(Ev::kHoldLeft);
    CHECK(u.CurrentPage() == core::Page::kSystem && u.ItemIndex() == 0);
    u.Shift(true);
    go(Ev::kTurnLeft, -1);
    u.Shift(false);
    CHECK(u.CurrentPage() == core::Page::kHome);
    CHECK(u.Enabled(core::Page::kScope) && !u.Enabled(core::Page::kGlitch) && u.Enabled(core::Page::kCv));

    // TONE: ON is the first item (the block); right turns edit and mark the preset edited
    go(Ev::kTurnLeft, 3);
    CHECK(u.CurrentPage() == core::Page::kEq && u.CurrentItem().id == ParamId::kEqOn);
    go(Ev::kClickLeft);
    CHECK(s.Get(ParamId::kEqOn) == 1);
    go(Ev::kTurnRight, -1);
    CHECK(s.Get(ParamId::kEqOn) == 0);
    go(Ev::kTurnRight, 1);
    CHECK(s.Get(ParamId::kEqOn) == 1);
    go(Ev::kClickRight);
    CHECK(u.CurrentItem().id == ParamId::kHpf);
    go(Ev::kClickRight);
    go(Ev::kClickRight);
    CHECK(u.CurrentItem().id == ParamId::kLowGain);
    s.Set(ParamId::kUiEdited, 0);
    go(Ev::kTurnRight, 1);
    go(Ev::kTurnRight, 1);
    CHECK(s.Physical(ParamId::kLowGain) == 0.2f && s.Get(ParamId::kUiEdited) == 1);
    t += 60;
    go(Ev::kTurnRight, 3); // three in 100 ms: slow, one step each
    CHECK(s.Get(ParamId::kLowGain) == 5);
    go(Ev::kHoldRight);
    CHECK(s.Get(ParamId::kLowGain) == 0); // back to its default
    // pages stay where you left them
    go(Ev::kTurnLeft, 1);
    go(Ev::kTurnLeft, -1);
    CHECK(u.CurrentItem().id == ParamId::kLowGain);

    // COMP: ON, then BAND; the band chooses which id an edit touches; ALL moves all three
    go(Ev::kTurnLeft, 1);
    CHECK(u.CurrentPage() == core::Page::kComp && u.CurrentItem().id == ParamId::kCompOn);
    CHECK(u.ItemCount(core::Page::kComp) == 16); // ON, BAND, ... BALANCE (SHIFT + K6)
    go(Ev::kClickRight);
    CHECK(u.CurrentItem().action == ui::Action::kBand);
    go(Ev::kTurnRight, -1); // MD -> LO
    go(Ev::kClickRight);
    go(Ev::kClickRight);
    CHECK(u.CurrentItem().id == ParamId::kCompThresh);
    for(int i = 0; i < 10; ++i)
        go(Ev::kTurnRight, -1); // ten slow detents
    CHECK(s.Physical(core::BandId(ParamId::kCompThresh, 0)) == -13.0f);
    CHECK(s.Physical(core::BandId(ParamId::kCompThresh, 1)) == -12.0f);
    go(Ev::kClickLeft); // no block switch on the left any more
    CHECK(s.Get(ParamId::kCompOn) == 1);
    go(Ev::kClickRight); // wraps through ON to BAND
    for(int i = 0; i < 13; ++i)
        go(Ev::kClickRight);
    CHECK(u.CurrentItem().action == ui::Action::kBand);
    go(Ev::kTurnRight, -1); // LO -> ALL (wraps)
    CHECK(u.Band() == 3);
    go(Ev::kClickRight);
    go(Ev::kClickRight);
    go(Ev::kTurnRight, -1);
    go(Ev::kTurnRight, -1);
    CHECK(s.Physical(core::BandId(ParamId::kCompThresh, 0)) == -13.2f);
    CHECK(s.Physical(core::BandId(ParamId::kCompThresh, 1)) == -12.2f);
    CHECK(s.Physical(core::BandId(ParamId::kCompThresh, 2)) == -12.2f);

    // SYSTEM: INIT ALL takes three turns; back off and nothing happens
    home();
    go(Ev::kTurnLeft, -1);
    while(u.CurrentItem().action != ui::Action::kInitAll)
        go(Ev::kClickRight);
    go(Ev::kTurnRight, 1);
    go(Ev::kTurnRight, 1);
    CHECK(u.ConfirmStep() == 2 && h.init == 0);
    go(Ev::kTurnRight, -1);
    go(Ev::kClickRight); // leaving the item resets it
    while(u.CurrentItem().action != ui::Action::kInitAll)
        go(Ev::kClickRight);
    CHECK(u.ConfirmStep() == 0);
    go(Ev::kTurnRight, 1);
    go(Ev::kTurnRight, 1);
    go(Ev::kTurnRight, 1);
    CHECK(h.init == 1 && u.ConfirmStep() == 0);

    // no UPDATE: the bootloader is the Patch SM's buttons only, and holding both
    // encoders does nothing (a performance can't fall into it)
    home();
    go(Ev::kBothHold);
    CHECK(u.CurrentPage() == core::Page::kHome);
    go(Ev::kTurnLeft, -1); // SYSTEM again, still on INIT ALL
    go(Ev::kBothHold);
    CHECK(u.CurrentPage() == core::Page::kSystem && u.CurrentItem().action == ui::Action::kInitAll);
    CHECK(u.ConfirmStep() == 0 && h.init == 1);
}

TEST(ui_draws_every_item_and_times_out_notices)
{
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    ui::Ui       u(s, h);
    core::Meters m;
    ui::Canvas   c, before;
    uint32_t     t     = 5000;
    int          drawn = 0;
    for(int page = 0; page < ui::kRingSize; ++page)
    {
        for(int i = 0; i < 16; ++i)
        {
            u.Draw(c, m, t);
            ++drawn;
            u.Input({Ev::kClickRight, 0}, t += 10);
        }
        u.Input({Ev::kTurnLeft, 1}, t += 10);
    }
    u.Shift(true);
    u.Input({Ev::kTurnLeft, 1}, t);
    u.Shift(false);
    t += ui::Ui::kNavMs;
    u.Draw(before, m, t);
    u.Notice("U3 SAVED", t);
    u.Draw(c, m, t + 1499);
    CHECK(c != before);
    u.Draw(c, m, t + 1500);
    CHECK(c == before);
    METRIC("%d page and item screens drawn without a fault; the notice shows for 1.5 s", drawn);
}

TEST(ui_presets_load_and_save_take_three_turns)
{
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    ui::Ui       u(s, h);
    uint32_t     t = 1000;
    auto         go = [&](Ev e, int steps = 0) { u.Input({e, steps}, t += 10); };
    ui::Canvas   c;
    core::Meters m;

    go(Ev::kTurnLeft, 7); // HOME -> MATCH ... LIMIT -> PRESETS
    CHECK(u.CurrentPage() == core::Page::kPresets && u.ItemCount(core::Page::kPresets) == 4);
    CHECK(u.CurrentItem().action == ui::Action::kSlot);
    go(Ev::kTurnRight, 2); // F1 -> F3: browsing changes nothing
    go(Ev::kTurnRight, -25); // and the list wraps: F3 back round to F2
    u.Draw(c, m, t);
    CHECK(h.loaded == 0);

    // LOAD: three turns, then the host posts the preset (TAKE ALL)
    go(Ev::kClickRight);
    CHECK(u.CurrentItem().action == ui::Action::kTakeWhat);
    go(Ev::kClickRight);
    CHECK(u.CurrentItem().action == ui::Action::kLoad);
    go(Ev::kTurnRight, 1);
    go(Ev::kTurnRight, 1);
    CHECK(h.loaded == 0 && u.ConfirmStep() == 2);
    u.Draw(c, m, t);
    go(Ev::kTurnRight, 1);
    CHECK(h.loaded == 2 && h.take_what == ui::UiHost::kTakeAll && u.ConfirmStep() == 0); // F2

    // SAVE onto a factory slot: refused
    go(Ev::kClickRight);
    CHECK(u.CurrentItem().action == ui::Action::kSave);
    go(Ev::kTurnRight, 3);
    CHECK(h.saved == 0);

    // an empty user slot doesn't load; SAVE into it does, and it becomes the loaded preset
    go(Ev::kClickRight); // back to SLOT
    go(Ev::kTurnRight, 9); // F2 -> U3 (slot 11)
    go(Ev::kClickRight);
    go(Ev::kClickRight);
    go(Ev::kTurnRight, 3);
    CHECK(h.loaded == 2); // nothing posted for an empty slot
    go(Ev::kClickRight);
    s.Set(ParamId::kUiEdited, 1);
    go(Ev::kTurnRight, 3);
    CHECK(h.saved == 11 && s.Get(ParamId::kUiPreset) == 11 && s.Get(ParamId::kUiEdited) == 0);
    u.Draw(c, m, t);
    // now it loads, and a full command queue is reported rather than lost
    go(Ev::kClickRight);
    go(Ev::kClickRight);
    go(Ev::kClickRight);
    h.full = true;
    go(Ev::kTurnRight, 3);
    CHECK(h.loaded == 2);
    h.full = false;
    go(Ev::kTurnRight, 3);
    CHECK(h.loaded == 11);

    // TAKE TARGET: only from a preset that has one; SOUND keeps the target you have
    go(Ev::kClickRight); // SAVE
    go(Ev::kClickRight); // SLOT
    go(Ev::kClickRight); // TAKE
    go(Ev::kTurnRight, 2);
    u.Draw(c, m, t);
    go(Ev::kClickRight); // LOAD
    h.loaded = 0;
    go(Ev::kTurnRight, 3);
    CHECK(h.loaded == 0); // U3 has no target: nothing loaded
    h.has_target = true;
    go(Ev::kTurnRight, 3);
    CHECK(h.loaded == 11 && h.take_what == ui::UiHost::kTakeTarget);
    go(Ev::kClickRight); // SAVE
    go(Ev::kClickRight); // SLOT
    go(Ev::kClickRight); // TAKE
    go(Ev::kTurnRight, -1);
    go(Ev::kClickRight);
    go(Ev::kTurnRight, 3);
    CHECK(h.take_what == ui::UiHost::kTakeSound);
}

TEST(ui_knob_watch_tells_a_hand_from_noise_and_cv)
{
    ui::KnobWatch<2> w;
    float            pos[2] = {0.30f, 0.70f};
    uint32_t         t      = 5000;
    CHECK(w.Update(t, pos) == -1); // power-up: positions only

    // ADC noise under 1% of travel: nothing
    int fired = 0;
    for(int i = 0; i < 100; ++i)
    {
        pos[0] = 0.30f + ((i & 1) ? 0.008f : -0.008f);
        fired += w.Update(t += 33, pos) >= 0 ? 1 : 0;
    }
    CHECK(fired == 0);

    // a hand: 0.30 -> 0.60 in 0.5 s, every frame a touch of knob 0
    int hand = 0, last = -1;
    for(int i = 1; i <= 15; ++i)
    {
        pos[0] = 0.30f + 0.02f * static_cast<float>(i);
        const int k = w.Update(t += 33, pos);
        hand += k == 0 ? 1 : 0;
        last = k;
    }
    CHECK(hand == 15 && last == 0);

    // CV through knob 1: a slow LFO that never pauses. Touches stop after 2 s
    t += 1000;
    uint32_t start = t, last_touch = 0;
    for(int i = 0; i < 300; ++i) // 10 s
    {
        pos[1] = 0.5f + 0.4f * std::sin(static_cast<float>(i) * 0.05f);
        if(w.Update(t += 33, pos) == 1)
            last_touch = t;
    }
    METRIC("touch view: CV through a knob stops touching after %u ms", last_touch - start);
    CHECK(last_touch - start <= 2000 + 33 && last_touch > start);

    // a pause, then a hand on the same knob: a touch again
    t += 1000;
    pos[1] += 0.05f;
    CHECK(w.Update(t, pos) == 1);
}

TEST(ui_touch_view_follows_knob_pop)
{
    static core::ParamStore s;
    s.Defaults();
    s.Set(ParamId::kDetail, 1); // every setting listed (these tests reach the trims)
    CountingHost h;
    ui::Ui       u(s, h);
    uint32_t     t = 1000;
    core::Meters m;
    ui::Canvas   page, touch, after;
    auto         knobs = [&](uint32_t dt) { u.Knobs(m.knob, t += dt); };

    knobs(0);
    u.Draw(page, m, t);
    m.knob[core::kK7] = 0.5f; // K7 by hand
    knobs(33);
    CHECK(u.Touching(t));
    u.Draw(touch, m, t);
    CHECK(std::memcmp(&page, &touch, sizeof(page)) != 0);
    knobs(1100);
    CHECK(u.Touching(t)); // 1.2 s after the last move
    knobs(150);
    CHECK(!u.Touching(t));
    u.Draw(after, m, t);
    CHECK(std::memcmp(&page, &after, sizeof(page)) == 0); // back where it was

    // an encoder ends it at once: the encoders work on the page
    m.knob[core::kK7] = 0.6f;
    knobs(33);
    CHECK(u.Touching(t));
    u.Input({Ev::kTurnLeft, 1}, t += 10);
    CHECK(!u.Touching(t));

    // PAGE: to the knob's page and item, and no overlay
    s.Edit(ParamId::kKnobPop, 1);
    m.knob[core::kK5] = 0.8f; // K5 HIGH
    knobs(500);
    CHECK(!u.Touching(t) && u.CurrentPage() == core::Page::kEq);
    CHECK(u.CurrentItem().action == ui::Action::kParam && u.CurrentItem().id == ParamId::kHighGain);
    m.knob[core::kMiniL] = 0.4f; // mini L: IN, IN TRIM's BASE on SYSTEM
    knobs(500);
    CHECK(u.CurrentPage() == core::Page::kSystem && u.CurrentItem().id == ParamId::kInTrim);

    // OFF: nothing
    s.Edit(ParamId::kKnobPop, 2);
    m.knob[core::kK4] = 0.9f;
    knobs(500);
    CHECK(!u.Touching(t) && u.CurrentPage() == core::Page::kSystem);
}

TEST(ui_eq_plot_draws_what_the_eq_does)
{
    // The curve (analog shapes) against the EQ's digital designs, column by column, over
    // every band at its extremes and the TILT mini's: within half a pixel.
    static dsp::Eq eq;
    eq.Init();
    double worst_db = 0.0;
    int    worst_px = 0, settings = 0;
    for(int hpf = 0; hpf < 3; ++hpf)
        for(float g : {-12.0f, -4.0f, 6.0f, 12.0f})
            for(float tilt : {-12.0f, 0.0f, 12.0f})
                for(float q : {0.3f, 1.0f, 4.0f})
                {
                    dsp::EqSettings s;
                    s.hpf_on   = hpf > 0;
                    s.hpf_hz   = 150.0f;
                    s.hpf_24db = hpf == 2;
                    s.low_db   = g;
                    s.low_hz   = 300.0f;
                    s.bell_db  = -g;
                    s.bell_hz  = 2000.0f;
                    s.bell_q   = q;
                    s.high_db  = g;
                    s.high_hz  = 16000.0f;
                    s.tilt_db  = tilt;
                    eq.SetTarget(s);
                    eq.Snap();
                    ++settings;
                    for(int col = 0; col < ui::kWidth; ++col)
                    {
                        const double f   = 20.0 * std::pow(1000.0, col / 127.0);
                        const double dig = 20.0 * std::log10(std::abs(eq.Response(static_cast<float>(f))));
                        const double ana = ui::EqDb(s, f);
                        worst_db         = std::fmax(worst_db, std::fabs(dig - ana));
                        auto row = [](double db) { return static_cast<int>(std::lround(db / 12.0 * 10.0)); };
                        const int px = std::abs(row(dig) - row(ana));
                        worst_px     = px > worst_px ? px : worst_px;
                    }
                }
    METRIC("EQ plot: curve vs the digital EQ over %d settings x 128 columns: worst %.3f dB, %d px", settings, worst_db,
           worst_px);
    CHECK(worst_db < 0.5 && worst_px <= 1);

    // The page: TILT's mini moves the curve; off draws it dotted; each band's items fill its handle
    static core::ParamStore st;
    st.Defaults();
    st.Set(ParamId::kDetail, 1); // every setting listed (these tests reach the trims)
    CountingHost h;
    ui::Ui       u(st, h);
    uint32_t     t = 1000;
    while(u.CurrentPage() != core::Page::kEq)
        u.Input({Ev::kTurnLeft, 1}, t += 10);
    core::Meters m;
    ui::Canvas   flat, tilted, off;
    u.Draw(flat, m, t);
    m.knob[core::kK3] = 0.0f; // LOW -12 dB
    m.knob[core::kK5] = 1.0f; // HIGH +12 dB
    u.Draw(tilted, m, t);
    CHECK(std::memcmp(&flat, &tilted, sizeof(flat)) != 0);
    auto lit = [](const ui::Canvas& c, int x0, int x1, int y0, int y1) {
        int n = 0;
        for(int y = y0; y <= y1; ++y)
            for(int x = x0; x <= x1; ++x)
                n += c.Get(x, y) ? 1 : 0;
        return n;
    };
    CHECK(lit(tilted, 120, 127, 10, 15) > 0 && lit(tilted, 0, 6, 25, 31) > 0); // high end up, low end down
    st.Set(ParamId::kEqOn, 0);
    u.Draw(off, m, t);
    CHECK(lit(off, 0, 127, 10, 31) < lit(tilted, 0, 127, 10, 31));
    st.Set(ParamId::kEqOn, 1);
    st.Set(ParamId::kHpf, 38); // 30 Hz: its handle on the plot, not at the edge
    m.knob[core::kK3] = m.knob[core::kK5] = 0.5f;
    int filled = 0;
    for(int i = 0; i < u.ItemCount(core::Page::kEq); ++i)
    {
        ui::Canvas c;
        u.Draw(c, m, t);
        // a filled handle: a lit 3 x 3 in a cleared 5 x 5
        bool found = false;
        for(int y = 12; y <= 29 && !found; ++y)
            for(int x = 2; x <= 125 && !found; ++x)
                found = lit(c, x - 1, x + 1, y - 1, y + 1) == 9 && lit(c, x - 2, x + 2, y - 2, y + 2) == 9;
        filled += found ? 1 : 0;
        u.Input({Ev::kClickRight, 0}, t += 10);
    }
    METRIC("EQ plot: %d of %d items show a filled handle (ON and TILT have none)", filled, u.ItemCount(core::Page::kEq));
    CHECK(filled == u.ItemCount(core::Page::kEq) - 2);
}

TEST(ui_limit_history_keeps_5_s_and_catches_short_peaks)
{
    // A 1 ms, 9 dB burst of gain reduction between two frames still reaches the history
    // (the publisher's hold), and scrolls out after 5 s.
    EngineMeters              e;
    core::MeterPublisher      pub;
    pub.Init(48.0f / 48000.0f);
    core::Seqlock<core::Meters> out;
    core::Meters                m;
    static core::ParamStore     st;
    st.Defaults();
    CountingHost h;
    ui::Ui       u(st, h);
    while(u.CurrentPage() != core::Page::kLimit)
        u.Input({Ev::kTurnLeft, 1}, 1000);
    uint32_t   t = 2000;
    ui::Canvas c;
    auto       frame = [&](int blocks, float gr_db) {
        for(int b = 0; b < blocks; ++b)
        {
            e.limiter_gr_db = b == 0 ? gr_db : 0.0f;
            pub.Block(e, 0.5f, out);
        }
        out.Read(m);
        u.Draw(c, m, t += 33);
    };
    for(int i = 0; i < 10; ++i)
        frame(33, 0.0f);
    frame(33, 9.0f); // one block of 9 dB, 32 blocks of none before the frame
    int tallest = 0;
    for(int x = 80; x < 128; ++x)
    {
        int n = 0;
        while(c.Get(x, 12 + n + 1))
            ++n;
        tallest = n > tallest ? n : tallest;
    }
    METRIC("LIMIT history: a 1 ms, 9 dB burst shows as %d of 19 rows (%.1f dB after the hold's fall)", tallest,
           tallest / 19.0 * 12.0);
    CHECK(tallest >= 13); // 9 dB less 33 ms of 20 dB/s fall is 8.3 dB: 13 rows
    for(int i = 0; i < 180; ++i) // 5.9 s later: 5 s of history, and the hold's 450 ms fall from 9 dB
        frame(33, 0.0f);
    int lit = 0;
    for(int x = 80; x < 128; ++x)
        for(int y = 13; y < 32; ++y)
            lit += c.Get(x, y) ? 1 : 0;
    CHECK(lit == 0);
}

TEST(ui_knobs_page_holds_every_knobs_base)
{
    // CV BASE: the KNOBS page lists each knob's BASE in panel order (K1-K8, mini L, mini R),
    // then KNOB POP, and DECAY and the GLITCH FILTER (SHIFT + K2's and K8's BASEs); the header names the knob; the panel bars follow the knobs.
    static core::ParamStore s;
    s.Defaults();
    s.Set(ParamId::kDetail, 1); // every setting listed (these tests reach the trims)
    CountingHost h;
    ui::Ui       u(s, h);
    uint32_t     t = 1000;
    for(int i = 0; i < 16 && u.CurrentPage() != core::Page::kKnobs; ++i)
        u.Input({Ev::kTurnLeft, 1}, t += 10);
    CHECK(u.CurrentPage() == core::Page::kKnobs);
    const ParamId want[] = {ParamId::kGlitchType, ParamId::kGlitchVariation, ParamId::kLowGain,     ParamId::kBellGain,
                            ParamId::kHighGain,   ParamId::kCompDrive,       ParamId::kSatDrive,    ParamId::kWidth,
                            ParamId::kInTrim,     ParamId::kLimDrive,        ParamId::kKnobPop,     ParamId::kGlitchDecay,
                            ParamId::kGlitchTone};
    CHECK(u.ItemCount(core::Page::kKnobs) == 13);
    int in_order = 0;
    for(ParamId id : want)
    {
        in_order += u.CurrentItem().action == ui::Action::kParam && u.CurrentItem().id == id;
        u.Input({Ev::kClickRight, 1}, t += 10);
    }
    METRIC("KNOBS page: %d of 13 items in panel order", in_order);
    CHECK(in_order == 13);

    // a turn edits the BASE, as on the block's own page: K7 SAT DRIVE from 0 dB up
    for(int i = 0; i < 6; ++i)
        u.Input({Ev::kClickRight, 1}, t += 10);
    CHECK(u.CurrentItem().id == ParamId::kSatDrive);
    u.Input({Ev::kTurnRight, 3}, t += 10);
    CHECK(s.Get(ParamId::kSatDrive) > 0);
    s.Set(ParamId::kSatDrive, 0);
    // OUTPUT has no knob since M7: SYSTEM with DETAIL on, the rig's level, not in a preset
    CHECK(core::Def(ParamId::kOutput).page == core::Page::kSystem);
    CHECK((core::Def(ParamId::kOutput).flags & core::flag::kDetail) && !(core::Def(ParamId::kOutput).flags & core::flag::kPreset));

    // the panel: moving a knob changes it, and only the panel
    core::Meters m;
    ui::Canvas   a, b;
    u.Draw(a, m, t);
    m.knob[3] = 0.9f;
    u.Draw(b, m, t);
    int diff = 0, outside = 0;
    for(int y = 0; y < ui::kHeight; ++y)
        for(int x = 0; x < ui::kWidth; ++x)
            if(a.Get(x, y) != b.Get(x, y))
            {
                ++diff;
                outside += x < 80;
            }
    METRIC("K8 0 -> 90%%: %d pixels change, %d outside the panel", diff, outside);
    CHECK(diff > 0 && outside == 0);
}


TEST(ui_match_target_is_a_list_of_the_songs)
{
    // MATCH -> TARGET (Liam, 2026-12-13): a list, NONE then the built-in reference targets
    // (core/ref_targets.h, measured from the reference songs); a turn picks one at once;
    // the list wraps; a preset's own target sits before the first.
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    h.store = &s;
    static ui::Ui u(s, h);
    uint32_t      t = 1000;
    auto          go = [&](Ev e, int steps = 0) { u.Input({e, steps}, t += 10); };
    go(Ev::kTurnLeft, 1);
    CHECK(u.CurrentItem().action == ui::Action::kTarget);
    go(Ev::kTurnRight, 1);
    CHECK(h.chosen == 0 && s.Get(ParamId::kUiTarget) == core::kTargetRef0);
    core::Meters m;
    ui::Canvas   c;
    u.Draw(c, m, t);
    const char* first = core::kRefTargets[0].name;
    CHECK(HasText(c, 80, 18, first, ui::kFont4x6, true)); // the panel: the one in use inverse
    go(Ev::kTurnRight, 3);
    CHECK(h.chosen == 3);
    go(Ev::kTurnRight, -4);
    CHECK(h.chosen == -1 && s.Get(ParamId::kUiTarget) == 0); // NONE
    go(Ev::kTurnRight, -1); // wraps to the last
    CHECK(h.chosen == core::kNumRefTargets - 1);
    s.Set(ParamId::kUiTarget, 3); // F3's own target: right goes to the first song, left to NONE
    go(Ev::kTurnRight, 1);
    CHECK(h.chosen == 0);
    s.Set(ParamId::kUiTarget, 3);
    go(Ev::kTurnRight, -1);
    CHECK(h.chosen == -1);
    METRIC("MATCH TARGET: %d songs in the list, wraps, %d choices made", core::kNumRefTargets, h.chooses);

    // a song's target carries no compression: COMP keeps the preset's gain reduction, or
    // has no target at all
    core::Target preset;
    preset.valid = true;
    preset.gr[0] = 40;
    preset.gr[1] = 30;
    preset.gr[2] = 20;
    const core::Target with = core::RefTarget(0, preset), without = core::RefTarget(0, core::Target());
    CHECK(with.valid && with.HasGr() && with.gr[1] == 30);
    CHECK(without.valid && !without.HasGr());
    CHECK(with.loud == core::kRefTargets[0].loud && with.plr == core::kRefTargets[0].plr);
}

TEST(ui_frame_pacing_idles_unless_something_moves)
{
    // Fix list F3: each frame's I2C traffic reaches the audio input. Pages without a live
    // spectrum idle at 10 frames a second; an encoder or a touch brings back full rate.
    static core::ParamStore store;
    store.Defaults();
    CountingHost h;
    ui::Ui       ui(store, h);
    const uint32_t t0 = 10000;
    ui.Input({Ev::kClickRight, 0}, 1000); // power-up's last input, long ago
    store.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kHome));
    store.Set(ParamId::kUiHomeView, 0);
    const uint32_t home_idle = ui.FrameMs(t0);
    ui.Input({Ev::kTurnRight, 1}, t0);
    const uint32_t after_turn = ui.FrameMs(t0 + 500), later = ui.FrameMs(t0 + 1500);
    store.Set(ParamId::kUiHomeView, 2);
    const uint32_t home_match = ui.FrameMs(t0 + 5000);
    store.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kScope));
    const uint32_t scope = ui.FrameMs(t0 + 5000);
    store.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kEq));
    const uint32_t eq = ui.FrameMs(t0 + 5000);
    METRIC("frame pacing: HOME meters idle %u ms, 0.5 s after a turn %u, 1.5 s after %u; HOME MATCH %u, MATCH %u, EQ %u",
           home_idle, after_turn, later, home_match, scope, eq);
    CHECK(home_idle == 100 && after_turn == 33 && later == 100);
    CHECK(home_match == 100 && scope == 100 && eq == 33); // MATCH is a list: nothing moves on it
}

TEST(ui_debug_page_shows_each_stage_and_resets_peaks)
{
    // ARCHITECTURE.md, Diagnostics: the DEBUG page is in the ring only with SYSTEM ->
    // DEBUG PAGE ON; it shows each engine stage's share now and peak; hold right asks the
    // host to clear the peaks.
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    ui::Ui       u(s, h);
    uint32_t     t = 1000;
    auto         go = [&](Ev e, int steps = 0) { u.Input({e, steps}, t += 10); };
    bool         seen_off = false;
    for(int i = 0; i < 20; ++i)
    {
        go(Ev::kTurnLeft, 1);
        seen_off = seen_off || u.CurrentPage() == core::Page::kDebug;
    }
    s.Set(ParamId::kDebugPage, 1);
    bool seen_on = false;
    for(int i = 0; i < 20 && !seen_on; ++i)
    {
        go(Ev::kTurnLeft, 1);
        seen_on = u.CurrentPage() == core::Page::kDebug;
    }
    core::Meters m;
    m.cpu = 0.41f;
    m.cpu_peak = 0.65f;
    const float now[5] = {0.004f, 0.031f, 0.210f, 0.090f, 0.061f};
    for(int i = 0; i < 5; ++i)
    {
        m.stage_cpu[i]  = now[i];
        m.stage_peak[i] = now[i] * 1.2f;
    }
    u.SetDebug(4800, 1);
    ui::Canvas c;
    u.Draw(c, m, t);
    int lit = 0;
    for(int y = 0; y < 32; ++y)
        for(int x = 0; x < 128; ++x)
            lit += c.Get(x, y) ? 1 : 0;
    go(Ev::kTurnRight, 3); // nothing to edit: no crash, no change
    go(Ev::kHoldRight);
    METRIC("DEBUG page: hidden with DEBUG PAGE OFF %s, in the ring with ON %s; %d pixels lit; hold right resets peaks %d",
           seen_off ? "no" : "yes", seen_on ? "yes" : "no", lit, h.peaks_reset);
    CHECK(!seen_off && seen_on && lit > 200 && h.peaks_reset == 1);
}

TEST(ui_match_page_matches_and_undoes)
{
    // MATCH (TARGETS.md, What each page shows): TARGET and MATCH with DETAIL off. MATCH: three turns put each knob's BASE where the knob lands on
    // its target; one turn back within 10 s undoes. The EQ plot draws the target's spectrum.
    namespace mt = core::match;
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    static ui::Ui u(s, h);
    uint32_t      t = 1000;
    auto          go = [&](Ev e, int steps = 0) { u.Input({e, steps}, t += 10); };
    core::Meters  m;
    for(int k = 0; k < core::kNumKnobs; ++k)
        m.knob[k] = core::kNeutral[k];
    m.knob[core::kK6]    = 0.25f; // COMP 9 dB on BASE 0
    m.knob[core::kMiniR] = 0.1f;  // LIMIT 3 dB
    m.knob[core::kK3]    = 0.6f;
    u.Knobs(m.knob, t);
    go(Ev::kTurnLeft, 1);
    CHECK(u.CurrentPage() == core::Page::kScope && u.ItemCount(core::Page::kScope) == 2);
    CHECK(u.CurrentItem().action == ui::Action::kTarget);

    // MATCH: targets for COMP 6 dB, LIMIT 4.5 dB, LOW -1.5 dB, TILT +2; BALANCE measuring
    mt::Targets tg;
    tg.t[mt::kTargetComp]    = {6.0f, true, false, true};
    tg.t[mt::kTargetLimit]   = {4.5f, true, false, true};
    tg.t[mt::kTargetLow]     = {-1.5f, true, false, true};
    tg.t[mt::kTargetTilt]    = {2.0f, true, false, true};
    tg.t[mt::kTargetBalance] = {3.0f, true, true, true};
    u.Targets(tg);
    s.Set(ParamId::kUiTarget, core::kTargetRef0); // a song's target in use
    go(Ev::kClickRight);
    CHECK(u.CurrentItem().action == ui::Action::kMatch);
    const int32_t low0 = s.Get(ParamId::kLowGain);
    go(Ev::kTurnRight, 2);
    CHECK(s.Get(ParamId::kCompDrive) == 0);
    go(Ev::kTurnRight, 1);
    const int32_t comp = s.Get(ParamId::kCompDrive), lim = s.Get(ParamId::kLimDrive);
    const int32_t low = s.Get(ParamId::kLowGain), tilt = s.Get(ParamId::kTilt), bal = s.Get(ParamId::kCompBalance);
    METRIC("MATCH: COMP BASE %.1f, LIMIT BASE %.1f, LOW BASE %.1f, TILT %.1f, BALANCE %.1f (measuring: left)",
           comp * 0.1, lim * 0.1, low * 0.1, tilt * 0.1, bal * 0.1);
    CHECK(comp == -30 || comp == 0); // COMP's range starts at 0: 9 dB on the knob is past 6
    CHECK(lim == 15 && tilt == 20 && bal == 0);
    // LOW where the knob sits (0.6) lands on -1.5
    CHECK(std::fabs(core::ToPhysical(ParamId::kLowGain, core::SlotRaw(core::kKnobSlots[core::kK3], low, 0.6f)) + 1.5f) < 0.06f);
    go(Ev::kTurnRight, -1); // undo
    CHECK(s.Get(ParamId::kLimDrive) == 0 && s.Get(ParamId::kTilt) == 0 && s.Get(ParamId::kLowGain) == low0);
    go(Ev::kTurnRight, 3);
    t += ui::Ui::kUndoMs + 10;
    go(Ev::kTurnRight, -1); // too late to undo
    CHECK(s.Get(ParamId::kLimDrive) == 15);

    // the EQ plot draws the target's spectrum (slot 0), dashed
    for(int k = 0; k < core::kNumKnobs; ++k)
        m.knob[k] = core::kNeutral[k];
    for(const ParamId id : {ParamId::kLowGain, ParamId::kTilt, ParamId::kLimDrive, ParamId::kCompDrive})
        s.Set(id, core::Def(id).def);
    static core::ScopeData d;
    for(int col = 0; col < core::ScopeData::kColumns; ++col)
        d.ref[0][col] = 0;
    d.ref_level[0] = -120;
    d.ref_valid[0] = true;
    s.Set(ParamId::kScopeTilt, 0);
    u.Targets(mt::Targets{});
    u.Scope(d);
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kEq));
    ui::Canvas with, without;
    u.Draw(with, m, t += 3000);
    d.ref_valid[0] = false;
    u.Scope(d);
    u.Draw(without, m, t);
    int changed = 0;
    for(int y = 0; y < 32; ++y)
        for(int x = 0; x < 128; ++x)
            changed += with.Get(x, y) != without.Get(x, y) ? 1 : 0;
    METRIC("EQ target: a flat target spectrum changes %d pixels (dashed, 2 on 2 off: 64 expected)", changed);
    CHECK(changed == 64);
    // and the targets' curve, dotted
    tg = mt::Targets{};
    tg.t[mt::kTargetTilt] = {6.0f, true, false, true};
    u.Targets(tg);
    u.Draw(with, m, t);
    changed = 0;
    for(int y = 0; y < 32; ++y)
        for(int x = 0; x < 128; ++x)
            changed += with.Get(x, y) != without.Get(x, y) ? 1 : 0;
    METRIC("EQ targets' curve: TILT +6 dB dotted, %d pixels", changed);
    CHECK(changed > 40);
}

TEST(ui_clock_pips_tempo_and_page)
{
    // M5 (UX.md): beat pips on every page but SCOPE (moving on the internal tempo with no
    // clock, outlined while locking, the beat filled once locked, stopped in HOLD); HOME's
    // tempo; the CLOCK page.
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    ui::Ui       u(s, h);
    static core::Meters m;
    static ui::Canvas   c;
    const uint32_t      t = 5000;
    auto pip = [&](int b) { return c.Get(111 + b * 4 + 1, 2); }; // a pip's centre: lit only when filled
    auto outlined = [&](int b) { return c.Get(111 + b * 4, 1) && !c.Get(111 + b * 4 + 1, 2); };

    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kHome));
    m.clock.beat = 1;
    u.Track(m, t);
    u.Draw(c, m, t); // NO CLOCK: the pips move on the internal tempo (plan C2)
    CHECK(pip(1) && !pip(0) && c.Get(111, 1));

    m.clock.state = static_cast<uint8_t>(core::ClockState::kLocking);
    u.Draw(c, m, t);
    CHECK(outlined(0) && outlined(3) && !pip(0));

    m.clock.state = static_cast<uint8_t>(core::ClockState::kLocked);
    m.clock.beat  = 6; // beat 7 of an 8-beat bar: pip 3
    m.clock.bpm   = 128.0f;
    u.Draw(c, m, t);
    CHECK(pip(2) && !pip(0) && !pip(3));
    m.clock.state = static_cast<uint8_t>(core::ClockState::kHold);
    m.clock.beat  = 1;
    u.Draw(c, m, t);
    CHECK(pip(2) && !pip(1)); // HOLD: the pips stop where they were

    // every page carries them
    int with = 0, pages = 0;
    for(core::Page p : {core::Page::kClock, core::Page::kEq, core::Page::kComp, core::Page::kSat, core::Page::kLimit,
                        core::Page::kKnobs, core::Page::kPresets, core::Page::kSystem, core::Page::kScope})
    {
        s.Set(ParamId::kUiPage, static_cast<int32_t>(p));
        u.Draw(c, m, t);
        ++pages;
        with += pip(2) ? 1 : 0;
    }
    CHECK(with == pages);

    // CLOCK: live (its pulses scroll), and its panel ticks one per pulse, 4 px apart
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kClock));
    m.clock.state   = static_cast<uint8_t>(core::ClockState::kLocked);
    m.clock.edges   = 3;
    m.clock.edge_ok = 0b101; // the middle one a stray
    m.clock.edge_age[0] = 0.0f;
    m.clock.edge_age[1] = 0.5f;
    m.clock.edge_age[2] = 1.0f;
    u.Draw(c, m, t);
    CHECK(c.Get(125, 28) && c.Get(121, 28));      // pulses: full ticks
    CHECK(!c.Get(123, 28) && c.Get(123, 30));     // the stray: a short one
    CHECK(u.FrameMs(t + 5000) == 33);
}

TEST(ui_tab_strip_shows_the_ring_while_the_left_encoder_turns)
{
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    ui::Ui       u(s, h);
    core::Meters m;
    ui::Canvas   strip, rest, c;
    uint32_t     t  = 1000;
    auto         go = [&](Ev e, int steps = 0) { u.Input({e, steps}, t += 10); };
    int          pages = 0;
    for(const core::Page q : ui::kRing)
        pages += u.Enabled(q) ? 1 : 0;

    // a left turn shows it for 1.5 s after the last detent
    go(Ev::kTurnLeft, 1);
    go(Ev::kTurnLeft, 1);
    go(Ev::kTurnLeft, 1); // TONE
    CHECK(u.CurrentPage() == core::Page::kEq && u.Navigating(t));
    u.Draw(strip, m, t);
    CHECK(u.Navigating(t + ui::Ui::kNavMs - 1) && !u.Navigating(t + ui::Ui::kNavMs));
    CHECK(u.FrameMs(t + 1200) == 33); // full rate while it shows, past the 1 s after a turn
    u.Draw(rest, m, t + ui::Ui::kNavMs);
    CHECK(strip != rest);
    int diff_below = 0; // it only touches rows 0-9
    for(int y = 10; y < ui::kHeight; ++y)
        for(int x = 0; x < ui::kWidth; ++x)
            diff_below += strip.Get(x, y) != rest.Get(x, y);
    CHECK(diff_below == 0);

    // the rule on row 9: a dot per page, a dash (several pixels) for EQ, the fifth page
    int dots = 0, dash = 0, dash_at = -1;
    for(int i = 0; i < pages; ++i)
    {
        const int a = i * ui::kWidth / pages, b = (i + 1) * ui::kWidth / pages - 1;
        int       lit = 0;
        for(int x = a; x <= b; ++x)
            lit += strip.Get(x, 9);
        if(lit == 1)
            ++dots;
        else if(lit > 1)
        {
            ++dash;
            dash_at = i;
        }
    }
    CHECK(dots == pages - 1 && dash == 1 && dash_at == 3);

    // a left press (SHIFT) keeps it; the right encoder and a knob end it; SHIFT + a turn
    // goes HOME, the strip up there
    go(Ev::kClickLeft);
    CHECK(u.Navigating(t));
    go(Ev::kClickRight);
    CHECK(!u.Navigating(t));
    go(Ev::kTurnLeft, 1);
    go(Ev::kTurnRight, 1);
    CHECK(!u.Navigating(t));
    u.Shift(true);
    go(Ev::kTurnLeft, 1);
    u.Shift(false);
    CHECK(u.CurrentPage() == core::Page::kHome);
    go(Ev::kTurnLeft, -1);
    m.knob[2] = 0.5f; // K7 by hand: the touch view, and the strip goes
    u.Knobs(m.knob, t += 10);
    u.Knobs(m.knob, t += 33);
    m.knob[2] = 0.6f;
    u.Knobs(m.knob, t += 33);
    CHECK(u.Touching(t) && !u.Navigating(t));

    // every page, on and off, with the strip up
    int drawn = 0;
    for(int k = 0; k < ui::kRingSize; ++k)
    {
        go(Ev::kTurnLeft, 1);
        u.Draw(c, m, t);
        ParamId b;
        if(ui::BlockParam(u.CurrentPage(), b))
            s.Set(b, 0);
        u.Draw(c, m, t);
        if(ui::BlockParam(u.CurrentPage(), b))
            s.Set(b, 1);
        drawn += 2;
    }

    // short rings never show a tag twice
    const char* tags[] = {"HOM", "EQ", "SYS"};
    for(int n = 1; n <= 3; ++n)
    {
        ui::Canvas one;
        ui::TabStrip(one, tags, n, 0, true, true);
        int lit = 0;
        for(int x = 0; x < ui::kWidth; ++x)
            for(int y = 0; y < 8; ++y)
                lit += one.Get(x, y);
        CHECK(lit > 0);
    }
    METRIC("tab strip: %d pages, %d dots and a dash on row 9, shown %u ms after the last left turn; %d screens drawn",
           pages, dots, ui::Ui::kNavMs, drawn);
}

TEST(ui_clock_followups)
{
    // Plan C1-C6 (docs/plans/M5.md): where the tempo comes from (BPM / INT / HLD), two rows
    // of pips for bars of 5-8 (modulo 8 past that), DOWNBEAT's footer and panel, OUT DELAY
    // AUTO with the delay in use in the footer, and a CLOCK STOPPED notice once a stop.
    static core::ParamStore s;
    s.Defaults();
    s.Set(ParamId::kDetail, 1); // every setting listed (these tests reach the trims)
    CountingHost h;
    ui::Ui       u(s, h);
    static core::Meters m;
    static ui::Canvas   c, a, b;
    uint32_t            t   = 5000;
    auto pip = [&](int k) { return c.Get(111 + (k % 4) * 4 + 1, 2 + (k / 4) * 4); };
    auto box = [&](int k) { return c.Get(111 + (k % 4) * 4, 1 + (k / 4) * 4); };

    // C1: the label beside HOME's tempo differs by state
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kHome));
    const uint8_t states[] = {static_cast<uint8_t>(core::ClockState::kNoClock),
                              static_cast<uint8_t>(core::ClockState::kLocked),
                              static_cast<uint8_t>(core::ClockState::kHold)};
    int labels_differ = 0;
    for(int i = 0; i < 3; ++i)
    {
        m.clock.state = states[i];
        u.Track(m, t);
        u.Draw(i == 0 ? a : i == 1 ? b : c, m, t);
    }
    for(int x = 31; x < 46; ++x)
        for(int y = 1; y < 7; ++y)
            labels_differ += (a.Get(x, y) != b.Get(x, y)) + (b.Get(x, y) != c.Get(x, y));
    CHECK(labels_differ > 6);

    // C6: LOCKED -> HOLD put up the notice once
    m.clock.state = static_cast<uint8_t>(core::ClockState::kLocked);
    u.Track(m, t);
    t += ui::Ui::kNoticeMs + 10;
    u.Track(m, t);
    u.Draw(a, m, t);
    m.clock.state = static_cast<uint8_t>(core::ClockState::kHold);
    u.Track(m, t);
    u.Draw(b, m, t);
    int notice_px = 0;
    for(int x = 8; x < 120; ++x)
        notice_px += a.Get(x, 10) != b.Get(x, 10);
    t += 50;
    u.Track(m, t); // still HOLD: no second notice
    CHECK(notice_px > 50);

    // C3: BAR LEN 7 is two rows; beat 5 lights the second row's second pip; BAR LEN 12
    // counts modulo 8
    t += ui::Ui::kNoticeMs + 10;
    m.clock.state = static_cast<uint8_t>(core::ClockState::kLocked);
    s.Set(ParamId::kBarLen, 7);
    m.clock.beat = 5;
    u.Track(m, t);
    u.Draw(c, m, t);
    CHECK(pip(5) && !pip(0) && box(6) && !box(7));
    s.Set(ParamId::kBarLen, 12);
    m.clock.beat = 9;
    u.Track(m, t);
    u.Draw(c, m, t);
    CHECK(pip(1) && box(7));
    s.Set(ParamId::kBarLen, 4);
    m.clock.beat = 2;
    u.Track(m, t);
    u.Draw(c, m, t);
    CHECK(pip(2) && !box(4)); // one row

    // C5 and C4 on the CLOCK page
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kClock));
    int guard = 0;
    while(!(u.CurrentItem().action == ui::Action::kParam && u.CurrentItem().id == ParamId::kClockDelay) && guard++ < 10)
        u.Input({Ev::kClickRight, 0}, t += 10);
    CHECK(s.Get(ParamId::kClockDelay) == -1); // AUTO by default
    char v[16];
    ui::FormatValue(ParamId::kClockDelay, -1, v);
    CHECK(std::strcmp(v, "AUTO") == 0);
    m.clock.delay_ms = 4.2f;
    u.Draw(a, m, t);
    m.clock.delay_ms = 1.8f;
    u.Draw(b, m, t);
    int footer = 0;
    for(int x = 0; x < 78; ++x)
        for(int y = 26; y < 32; ++y)
            footer += a.Get(x, y) != b.Get(x, y);
    CHECK(footer > 0); // the footer shows the delay in use

    while(!(u.CurrentItem().action == ui::Action::kParam && u.CurrentItem().id == ParamId::kClockDownbeat) && guard++ < 20)
        u.Input({Ev::kClickRight, 0}, t += 10);
    CHECK(u.CurrentItem().id == ParamId::kClockDownbeat);
    u.Input({Ev::kTurnRight, 1}, t += 10);
    CHECK(s.Get(ParamId::kClockDownbeat) == 1);
    ui::FormatValue(ParamId::kClockDownbeat, 1, v);
    CHECK(std::strcmp(v, "+1") == 0);
    m.clock.beat = 1; // counted from the moved beat 1: the lock's beat 2 plays
    u.Draw(c, m, t);
    // the panel's boxes: beat 1 of 4 big boxes at x 82 + 11 b; the lock's beat 2 filled
    CHECK(c.Get(82 + 2 * 11 + 4, 17) && !c.Get(82 + 1 * 11 + 4, 17));
    METRIC("clock follow-ups: label pixels differing %d, notice pixels %d, AUTO footer pixels %d", labels_differ,
           notice_px, footer);
}

TEST(ui_glitch_box_marker_wait_and_knobs)
{
    // M6: HOME's box (playing: filled; waiting: outlined with a bar that grows with the wait),
    // the 4x4 marker in every edit page's header while a glitch plays, the GLITCH page's
    // panel following K3, and K5's touch view turning from DECAY to PITCH at half way.
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    ui::Ui       u(s, h);
    core::Meters m;
    ui::Canvas   c;
    uint32_t     t = 1000;
    auto lit = [&](int x0, int y0, int x1, int y1) {
        int n = 0;
        for(int y = y0; y <= y1; ++y)
            for(int x = x0; x <= x1; ++x)
                n += c.Get(x, y);
        return n;
    };
    u.Draw(c, m, t);
    const int idle = lit(93, 9, 126, 30);
    m.glitch.playing = true;
    m.glitch.type    = 1;
    m.glitch.repeat  = 3;
    u.Draw(c, m, t);
    const int playing = lit(93, 9, 126, 30);
    m.glitch         = core::GlitchView{};
    m.glitch.waiting = true;
    m.glitch.wait    = 0.25f;
    u.Draw(c, m, t);
    const int wait25 = lit(96, 28, 123, 28);
    m.glitch.wait = 0.75f;
    u.Draw(c, m, t);
    const int wait75 = lit(96, 28, 123, 28);
    METRIC("HOME box: %d px lit idle, %d playing (filled); WAIT's bar %d px at 25%%, %d at 75%%", idle, playing, wait25,
           wait75);
    CHECK(playing > 600 && idle < 100 && wait25 == 7 && wait75 == 20);
    CHECK(u.FrameMs(t + 5000) == ui::Ui::kFastFrameMs); // the bar moves: full rate

    // the marker on edit pages (CLOCK, where GRID and GLT QUANT went)
    for(int i = 0; i < 4 && u.CurrentPage() != core::Page::kClock; ++i)
        u.Input({Ev::kTurnLeft, 1}, t += 10);
    CHECK(u.CurrentPage() == core::Page::kClock);
    t += 2000; // past the tab strip
    m.glitch = core::GlitchView{};
    u.Draw(c, m, t);
    const int off_marker = lit(105, 1, 108, 4);
    m.glitch.playing = true;
    u.Draw(c, m, t);
    const int on_marker = lit(105, 1, 108, 4);
    CHECK(off_marker == 0 && on_marker == 16);
    m.glitch = core::GlitchView{};

    // SHIFT: outlined in the header at once; a knob turned under it shows its shift
    // parameter (SHIFT + K3: HPF), not the primary (LOW)
    u.Draw(c, m, t);
    const ui::Canvas plain = c;
    u.Shift(true);
    u.Draw(c, m, t);
    int head = 0, below = 0;
    for(int y = 0; y < 32; ++y)
        for(int x = 0; x < 128; ++x)
            (y <= 8 ? head : below) += c.Get(x, y) != plain.Get(x, y);
    u.Knobs(m.knob, t += 33);
    m.knob[core::kK3] = 0.7f;
    u.Knobs(m.knob, t += 33);
    u.Draw(c, m, t);
    const ui::Canvas shifted = c;
    u.Shift(false);
    u.Input({Ev::kClickRight, 0}, t += 10);
    m.knob[core::kK3] = 0.5f;
    u.Knobs(m.knob, t += 33);
    m.knob[core::kK3] = 0.7f;
    u.Knobs(m.knob, t += 33);
    u.Draw(c, m, t);
    int differ = 0;
    for(int y = 0; y < 32; ++y)
        for(int x = 0; x < 128; ++x)
            differ += c.Get(x, y) != shifted.Get(x, y);
    METRIC("SHIFT: %d px change in the header, %d below; SHIFT + K3's touch view differs from K3's in %d px", head,
           below, differ);
    CHECK(head > 20 && below == 0 && u.Touching(t) && differ > 40);
    u.Input({Ev::kClickRight, 0}, t += 10);
    m.knob[core::kK3] = 0.5f;
    u.Knobs(m.knob, t += 33);
    t += 2000;

    // Mini L's touch view: IN in dB, OFF at the bottom
    u.Knobs(m.knob, t += 33);
    m.knob[core::kMiniL] = 0.5f;
    u.Knobs(m.knob, t += 33);
    CHECK(u.Touching(t));
    u.Draw(c, m, t);
    ui::Canvas in_db = c;
    m.knob[core::kMiniL] = 0.01f;
    u.Knobs(m.knob, t += 33);
    u.Draw(c, m, t);
    int value = 0;
    for(int y = 9; y < 28; ++y)
        for(int x = 0; x < 80; ++x)
            value += c.Get(x, y) != in_db.Get(x, y);
    METRIC("mini L touch view: the value changes in %d px between 50%% (-18.5 dB) and 1%% (OFF)", value);
    CHECK(value > 20);
}

TEST(ui_detail_off_shows_the_creative_settings)
{
    // DETAIL (TARGETS.md, P3): off by default, each page lists what you'd choose; on, every
    // setting. No page over 9 items with it off; a page stays on its item when DETAIL
    // changes, if that item is still listed.
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    ui::Ui       u(s, h);
    CHECK(s.Get(ParamId::kDetail) == 0);
    struct Want
    {
        core::Page  page;
        const char* names; // the parameters listed, in order ("" for an action)
    };
    const Want want[] = {
        {core::Page::kEq, "BLOCK,HPF,LOW FREQ,MID FREQ,MID Q,HIGH FREQ"},
        {core::Page::kComp, "BLOCK,,CHAR,RATIO,ATTACK,RELEASE,STEREO"},
        {core::Page::kSat, "BLOCK,TYPE,MIX"},
        {core::Page::kLimit, "BLOCK,LOOKAHEAD,RELEASE,REL MODE"},
        {core::Page::kClock, "CLK OUT,INT BPM,DOWNBEAT,GLT QUANT"},
        {core::Page::kSystem, "BYPASS,DETAIL,GATE,BRIGHTNESS,SAVER,BOOT,,"},
        {core::Page::kCv, ",SOURCE,POLARITY,OFFSET,CLOCK R"},
        {core::Page::kMidi, "CHANNEL,,,PRG CHANGE"},
        {core::Page::kKnobs, "TYPE,VARIATION,KNOB POP,DECAY,GLT FILTER"}, // the mastering BASEs are MATCH's
    };
    int worst = 0, wrong = 0;
    for(int pi = 0; pi < core::kNumPages; ++pi)
        worst = std::max(worst, u.ItemCount(static_cast<core::Page>(pi)));
    uint32_t t = 1000;
    for(const Want& w : want)
    {
        s.Set(ParamId::kUiPage, static_cast<int32_t>(w.page));
        std::string got;
        for(int i = 0; i < u.ItemCount(w.page); ++i)
        {
            const ui::Item it = u.CurrentItem();
            got += (i ? "," : "") + std::string(it.action == ui::Action::kParam ? core::Def(it.id).name : "");
            u.Input({Ev::kClickRight, 0}, t += 10);
        }
        if(got != w.names)
        {
            ++wrong;
            std::printf("    %s: %s\n", core::names::kPages[static_cast<int>(w.page)], got.c_str());
        }
    }
    METRIC("DETAIL off: at most %d items on a page; %d of %zu pages list other than the creative set", worst, wrong,
           sizeof(want) / sizeof(want[0]));
    CHECK(worst <= 9 && wrong == 0);

    // on: everything, and COMP stays on RATIO
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kComp));
    while(!(u.CurrentItem().action == ui::Action::kParam && u.CurrentItem().id == ParamId::kCompRatio))
        u.Input({Ev::kClickRight, 0}, t += 10);
    s.Set(ParamId::kDetail, 1);
    u.Input({Ev::kTurnRight, 0}, t += 10);
    CHECK(u.ItemCount(core::Page::kComp) == 16 && u.ItemCount(core::Page::kEq) == 11);
    CHECK(u.CurrentItem().id == ParamId::kCompRatio);
    // and off again from KNEE (not listed): back to the first item
    u.Input({Ev::kClickRight, 0}, t += 10);
    CHECK(u.CurrentItem().id == ParamId::kCompKnee);
    s.Set(ParamId::kDetail, 0);
    u.Input({Ev::kTurnRight, 0}, t += 10);
    CHECK(u.ItemCount(core::Page::kComp) == 7 && u.ItemIndex() == 0);
}


TEST(ui_touch_views_and_home_show_the_targets)
{
    // MATCH.md, Touch view with a target; TARGETS.md, HOME's MATCH view.
    namespace mt = core::match;
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    ui::Ui       u(s, h);
    uint32_t     t = 1000;
    core::Meters m;
    ui::Canvas   c;
    for(int k = 0; k < core::kNumKnobs; ++k)
        m.knob[k] = core::kNeutral[k];
    auto touch = [&](int knob, float pos) {
        u.Input({Ev::kClickRight, 0}, t += 10); // end any touch view
        u.Knobs(m.knob, t += 1500);
        m.knob[knob] = pos;
        u.Knobs(m.knob, t += 33);
        CHECK(u.Touching(t));
        c.Clear();
        u.Draw(c, m, t);
    };
    mt::Targets tg;
    tg.t[mt::kTargetLimit] = {4.5f, true, false, true};
    tg.t[mt::kTargetTilt]  = {-1.4f, true, false, true};
    tg.t[mt::kTargetWidth] = {1.25f, true, true, true};
    tg.t[mt::kTargetComp]  = {4.0f, true, false, true};
    u.Targets(tg);
    u.Knobs(m.knob, t);

    touch(core::kMiniR, 0.05f); // LIMIT 1.5 dB, its target 4.5
    CHECK(HasText(c, 82, 12, "TGT 4.5DB", ui::kFont4x6) && HasText(c, 82, 19, "UP 3.0DB", ui::kFont4x6));
    CHECK(c.Get(1 + int(std::lround(0.15f * 125.0f)), 26)); // the tick's cap at 15% of the travel
    touch(core::kMiniR, 0.16f); // 4.8 dB: within 0.5 of it
    CHECK(HasText(c, 82, 11, "TGT 4.5DB", ui::kFont4x6) && HasText(c, 82, 18, "MATCH", ui::kFont6x8, true));
    touch(core::kK8, 0.6f); // WIDTH, still measuring
    CHECK(HasText(c, 82, 12, "TGT 125%", ui::kFont4x6) && HasText(c, 82, 19, "MEASURING", ui::kFont4x6));
    s.Set(ParamId::kLimDrive, 110); // LIMIT's BASE 11 dB: its target is out of the knob's reach
    touch(core::kMiniR, 0.1f);
    CHECK(HasText(c, 82, 19, "BASE -6.5DB", ui::kFont4x6));
    CHECK(c.Get(3, 25) && c.Get(3, 31)); // the arrowhead at the left end
    s.Set(ParamId::kLimDrive, 0);
    touch(core::kK7, 0.4f); // SAT DRIVE: no target, today's touch view
    CHECK(HasText(c, 82, 13, "KNOB 40%", ui::kFont4x6) && !HasText(c, 82, 20, "NO TARGET", ui::kFont4x6));
    touch(core::kK3, 0.6f); // LOW takes a target but has none: says so (NONE picked, then a song's)
    CHECK(HasText(c, 82, 13, "KNOB 60%", ui::kFont4x6) && HasText(c, 82, 20, "NO TARGET", ui::kFont4x6));
    s.Set(ParamId::kUiTarget, core::kTargetRef0);
    touch(core::kK3, 0.65f);
    CHECK(HasText(c, 82, 20, "TGT --", ui::kFont4x6));
    s.Set(ParamId::kUiTarget, 0);
    u.Shift(true); // SHIFT + K5: TILT, its target on the line under SHIFT
    s.Set(ParamId::kTilt, -20);
    touch(core::kK5, 0.6f);
    CHECK(HasText(c, 82, 22, "UP 0.6DB", ui::kFont4x6));
    u.Shift(false);

    // HOME, MATCH: COMP 4 dB to go, LIMIT 4.5, no target on LOW
    u.Input({Ev::kClickRight, 0}, t += 10);
    m.knob[core::kMiniR] = 0.0f;
    m.knob[core::kK5]    = 0.5f;
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kHome));
    s.Set(ParamId::kUiHomeView, 2);
    c.Clear();
    u.Draw(c, m, t += 3000);
    CHECK(HasText(c, 66 + 62 - ui::Canvas::Width("+4.0", ui::kFont4x6), 8, "+4.0", ui::kFont4x6));
    CHECK(HasText(c, 66 + 62 - ui::Canvas::Width("+4.5", ui::kFont4x6), 20, "+4.5", ui::kFont4x6));
    CHECK(HasText(c, 62 - ui::Canvas::Width("--", ui::kFont4x6), 8, "--", ui::kFont4x6));
    CHECK(c.Get(66 + 28 + 2, 10) && !c.Get(66 + 28 - 1, 10)); // CMP: 4 of 36 dB, filled right of the centre
}

TEST(ui_cv_page_picks_an_out)
{
    // CV (M7 part 2): OUT picks which out SOURCE, POLARITY and OFFSET show and edit; CLOCK R
    // is one setting. The panel draws each out's voltage.
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    ui::Ui       u(s, h);
    uint32_t     t  = 1000;
    auto         go = [&](Ev e, int steps = 0) { u.Input({e, steps}, t += 10); };
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kCv));
    CHECK(u.CurrentPage() == core::Page::kCv && u.CurrentItem().action == ui::Action::kOut && u.Out() == 0);
    go(Ev::kTurnRight, 2); // OUT 3
    CHECK(u.Out() == 2);
    go(Ev::kClickRight); // SOURCE
    CHECK(u.CurrentItem().id == ParamId::kCvSource);
    go(Ev::kTurnRight, 4); // out 3's default GR HI (3), 4 on: DIFF H (7); an enum doesn't accelerate
    CHECK(s.Get(core::OutId(ParamId::kCvSource, 2)) == 7);
    CHECK(s.Get(core::OutId(ParamId::kCvSource, 0)) == 1 && s.Get(core::OutId(ParamId::kCvSource, 3)) == 4);
    go(Ev::kClickRight); // POLARITY
    go(Ev::kClickRight); // OFFSET
    CHECK(u.CurrentItem().id == ParamId::kCvOffset);
    for(int i = 0; i < 5; ++i)
        go(Ev::kTurnRight, 1); // slow detents: one step each
    CHECK(s.Get(core::OutId(ParamId::kCvOffset, 2)) == 5 && s.Get(core::OutId(ParamId::kCvOffset, 0)) == 0);
    go(Ev::kClickRight); // CLOCK R
    CHECK(u.CurrentItem().id == ParamId::kClockRSource && s.Get(ParamId::kClockRSource) == 1);

    // the panel: a bar per out, up for positive, down for negative
    ui::Canvas   c;
    core::Meters m;
    m.cv_volts[0] = 5.0f;
    m.cv_volts[1] = -5.0f;
    u.Draw(c, m, t += 10);
    int up = 0, down = 0;
    for(int y = 10; y < 16; ++y)
        up += c.Get(83, y);
    for(int y = 17; y < 23; ++y)
        down += c.Get(91, y);
    METRIC("CV panel: out 1 at +5 V lights %d px above 0 V, out 2 at -5 V %d px below", up, down);
    CHECK(up >= 5 && down >= 5);
}

TEST(ui_midi_learn)
{
    // LEARN (UX.md, MIDI learn): on, touch a setting (one detent, or its knob), send a CC
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    ui::Ui       u(s, h);
    uint32_t     t  = 1000;
    auto         go = [&](Ev e, int steps = 0) { u.Input({e, steps}, t += 100); };
    auto         cc = [](int ch, int n, int v) {
        return core::midi::Message{static_cast<uint8_t>(0xB0 + ch - 1), static_cast<uint8_t>(n), static_cast<uint8_t>(v)};
    };
    auto on = [&] {
        s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kMidi));
        while(u.CurrentItem().action != ui::Action::kLearn)
            go(Ev::kClickRight);
        go(Ev::kTurnRight, 1);
    };
    core::Meters m;
    ui::Canvas   c;

    on();
    CHECK(u.Learning() && !h.waiting);
    u.Draw(c, m, t += 2000);
    CHECK(HasText(c, 90, 2, "LRN", ui::kFont4x6) && HasText(c, 0, 26, "TOUCH A SETTING", ui::kFont4x6));
    u.MidiMessage(cc(1, 23, 5), t); // nothing touched yet: it binds nothing
    CHECK(u.Learning() && h.map.Count() == 0);
    // to TONE's HPF by page turns (they don't cancel before a setting is touched), one detent
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kClock));
    go(Ev::kTurnLeft, 1);
    CHECK(u.CurrentPage() == core::Page::kEq && u.Learning());
    go(Ev::kClickRight);
    go(Ev::kTurnRight, 1);
    CHECK(h.waiting);
    u.Draw(c, m, t += 2000);
    CHECK(HasText(c, 0, 26, "SEND CC: HPF", ui::kFont4x6)); // the plot page has no footer: a line of its own
    u.MidiMessage(core::midi::Message{0x90, 60, 100}, t); // a note isn't a CC
    CHECK(u.Learning());
    u.MidiMessage(cc(3, 74, 5), t);
    CHECK(!u.Learning() && !h.waiting && h.map.Find(2, 74) == ParamId::kHpf);
    u.Draw(c, m, t += 10);
    CHECK(HasText(c, (128 - 14 * 6) / 2, 14, "CC74 CH3 > HPF", ui::kFont6x8, false) == false && c.Get(60, 12)); // a notice is up

    // a band's setting: the band shown
    on();
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kComp));
    while(!(u.CurrentItem().action == ui::Action::kParam && u.CurrentItem().id == ParamId::kCompRatio))
        go(Ev::kClickRight);
    go(Ev::kTurnRight, 1);
    u.Draw(c, m, t += 2000);
    CHECK(HasText(c, 0, 26, "SEND CC: MD RATIO", ui::kFont4x6));
    u.MidiMessage(cc(1, 10, 5), t);
    CHECK(h.map.Find(0, 10) == core::BandId(ParamId::kCompRatio, 1));

    // a knob: K7 turned by hand; with SHIFT its second setting
    float pos[core::Meters::kKnobs] = {};
    for(int i = 0; i < 40; ++i)
        u.Knobs(pos, t += 33);
    for(const bool shifted : {false, true})
    {
        on();
        u.Shift(shifted);
        for(int i = 0; i < 6; ++i)
        {
            pos[core::kK7] += 0.05f;
            u.Knobs(pos, t += 33);
        }
        u.Shift(false);
        u.MidiMessage(cc(1, shifted ? 12 : 11, 5), t);
    }
    CHECK(h.map.Find(0, 11) == ParamId::kSatDrive && h.map.Find(0, 12) == ParamId::kSatMix);

    // touched, then a page turn: cancelled. MIDI's own settings can't be learnt
    on();
    go(Ev::kClickRight);
    go(Ev::kClickRight);
    go(Ev::kTurnRight, 1); // PRG CHANGE
    CHECK(u.Learning() && !h.waiting);
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kSat));
    go(Ev::kClickRight);
    go(Ev::kTurnRight, 1);
    CHECK(h.waiting);
    go(Ev::kTurnLeft, 1);
    CHECK(!u.Learning() && !h.waiting);
    const int learnt = h.map.Count();
    u.MidiMessage(cc(1, 99, 5), t);
    CHECK(h.map.Count() == learnt);

    // CLEAR LEARN: three turns
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kMidi));
    while(u.CurrentItem().action != ui::Action::kClearLearn)
        go(Ev::kClickRight);
    go(Ev::kTurnRight, 1);
    go(Ev::kTurnRight, 1);
    CHECK(h.cleared == 0);
    go(Ev::kTurnRight, 1);
    CHECK(h.cleared == 1 && h.map.Count() == 0);
    METRIC("learn: a page setting, a band's, a knob's and its SHIFT setting bound; %d CCs, then cleared", learnt);
    CHECK(learnt == 4);
}

TEST(ui_midi_learn_names_fit)
{
    // the longest names: the footer's 77 px on every setting, and the notice's box
    static core::ParamStore s;
    s.Defaults();
    s.Set(ParamId::kDetail, 1);
    CountingHost h;
    ui::Ui       u(s, h);
    uint32_t     t = 1000;
    core::Meters m;
    ui::Canvas   c;
    int          worst = 0, checked = 0;
    for(int pi = 0; pi < core::kNumPages; ++pi)
        for(int i = 0; i < u.ItemCount(static_cast<core::Page>(pi)); ++i)
        {
            s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kMidi));
            while(u.CurrentItem().action != ui::Action::kLearn)
                u.Input({Ev::kClickRight, 0}, t += 100);
            u.Input({Ev::kTurnRight, 1}, t += 100);
            s.Set(ParamId::kUiPage, pi);
            if(!u.Learning() || u.CurrentPage() != static_cast<core::Page>(pi))
                continue;
            while(u.ItemIndex() != i)
                u.Input({Ev::kClickRight, 0}, t += 100);
            if(u.CurrentItem().action != ui::Action::kParam)
                continue;
            u.Input({Ev::kTurnRight, 1}, t += 100);
            if(!h.waiting)
                continue;
            ++checked;
            u.MidiMessage(core::midi::Message{0xBF, 119, 1}, t);
            u.Draw(c, m, t += 10);
            int lo = 127, hi = 0; // dark pixels of the notice's text row, inside its box
            for(int x = 10; x <= 117; ++x)
                for(int y = 14; y <= 21; ++y)
                    if(!c.Get(x, y))
                        lo = std::min(lo, x), hi = std::max(hi, x);
            worst = std::max(worst, hi - lo + 1);
        }
    METRIC("learn notices: %d settings, the widest %d of 108 px", checked, worst);
    CHECK(checked > 60 && worst <= 106);
}

TEST(ui_midi_page_and_program_change)
{
    static core::ParamStore s;
    s.Defaults();
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kMidi));
    CountingHost h;
    ui::Ui       u(s, h);
    core::Meters m;
    ui::Canvas   c;
    uint32_t     t = 1000;
    u.Draw(c, m, t);
    CHECK(HasText(c, 81, 19, "NOTHING IN", ui::kFont4x6));
    // newest first; the same control's next value takes its line
    u.MidiMessage({0xBF, 119, 1}, t);
    u.MidiMessage({0xC0, 2, 0}, t);
    u.MidiMessage({0xB0, 21, 100}, t);
    u.MidiMessage({0xB0, 21, 101}, t);
    u.Draw(c, m, t += 100);
    CHECK(HasText(c, 80, 12, "CC21 1 101", ui::kFont4x6) && HasText(c, 80, 19, "PC3 1", ui::kFont4x6)
          && HasText(c, 80, 26, "CC119 16 1", ui::kFont4x6));
    m.clock.midi = m.clock.midi_on = true;
    m.clock.bpm                    = 128.0f;
    m.clock.state                  = static_cast<uint8_t>(core::ClockState::kLocked);
    u.Draw(c, m, t += 100);
    CHECK(HasText(c, 80, 26, "CLOCK 128.0", ui::kFont4x6));

    // PC 1-8 F1-F8, 9-24 U1-U16 (an empty one says so), past them nothing
    u.Program(2, t);
    CHECK(h.loaded == 3 && h.take_what == ui::UiHost::kTakeAll);
    h.loaded = 0;
    u.Program(9, t); // U2: empty
    CHECK(h.loaded == 0);
    h.used[10] = 1;
    u.Program(9, t);
    CHECK(h.loaded == 10);
    h.loaded = 0;
    u.Program(24, t);
    u.Program(127, t);
    CHECK(h.loaded == 0);
}

TEST(ui_encoder_acceleration)
{
    static core::ParamStore s;
    s.Defaults();
    CountingHost h;
    ui::Ui       u(s, h);
    uint32_t     t = 1000;
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kClock));
    while(u.CurrentItem().id != ParamId::kIntBpm)
        u.Input({Ev::kClickRight, 0}, t += 100);
    const auto moved = [&](int steps, uint32_t dt) {
        const int32_t was = s.Get(ParamId::kIntBpm);
        u.Input({Ev::kTurnRight, steps}, t += dt);
        return s.Get(ParamId::kIntBpm) - was;
    };
    CHECK(moved(1, 5) == 1);    // the first is always one step
    CHECK(moved(1, 31) == 1 && moved(1, 30) == 4 && moved(1, 16) == 4 && moved(1, 15) == 10);
    CHECK(moved(-1, 5) == -1);  // the other way starts slow
    CHECK(moved(-1, 5) == -10 && moved(-2, 60) == -8 && moved(-2, 30) == -20); // two in one poll
    CHECK(moved(-1, 200) == -1);
    int n = 0;
    while(s.Get(ParamId::kIntBpm) < core::Def(ParamId::kIntBpm).max)
        moved(1, 14), ++n;
    METRIC("INT BPM (2600 steps): %d fast detents from about 120 to 300", n);
    // 100 steps or fewer, and lists: never
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kSystem));
    while(u.CurrentItem().id != ParamId::kSaver)
        u.Input({Ev::kClickRight, 0}, t += 100);
    const int32_t was = s.Get(ParamId::kSaver);
    u.Input({Ev::kTurnRight, 1}, t += 5);
    u.Input({Ev::kTurnRight, 1}, t += 5);
    CHECK(s.Get(ParamId::kSaver) == was + 2);
}

TEST(ui_home_shifts_a_pixel_every_five_minutes)
{
    static core::ParamStore s;
    s.Defaults();
    s.Set(ParamId::kSaver, 0);
    CountingHost h;
    ui::Ui       u(s, h);
    core::Meters m;
    const uint32_t t0 = 4 * ui::Ui::kHomeShiftMs + 1000;
    for(int view = 0; view < 3; ++view)
    {
        s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kHome));
        s.Set(ParamId::kUiHomeView, view);
        ui::Canvas base;
        u.Draw(base, m, t0);
        static const int kDx[] = {0, 1, 1, 0, 0}, kDy[] = {0, 0, 1, 1, 0};
        int              worst = 0, still = 0;
        ui::Canvas       lit = base;
        for(int k = 0; k < 5; ++k)
        {
            ui::Canvas c;
            u.Draw(c, m, t0 + static_cast<uint32_t>(k) * ui::Ui::kHomeShiftMs);
            int differ = 0;
            for(int y = 0; y < ui::kHeight - 1; ++y)
                for(int x = 0; x < ui::kWidth - 1; ++x)
                    if(x + kDx[k] < ui::kWidth - 1 && y + kDy[k] < ui::kHeight - 1)
                        differ += c.Get(x + kDx[k], y + kDy[k]) != base.Get(x, y);
            worst = differ > worst ? differ : worst;
            for(int y = 0; y < ui::kHeight; ++y)
                for(int x = 0; x < ui::kWidth; ++x)
                    if(!c.Get(x, y))
                        lit.Set(x, y, false);
        }
        int all = 0;
        for(int y = 0; y < ui::kHeight; ++y)
            for(int x = 0; x < ui::kWidth; ++x)
                all += base.Get(x, y), still += lit.Get(x, y);
        METRIC("HOME view %d: %d of %d lit pixels never rest over the cycle; %d misplaced", view, still, all, worst);
        CHECK(worst <= 40 && still < all); // the box's own edges stay put
    }
    // only HOME
    s.Set(ParamId::kUiPage, static_cast<int32_t>(core::Page::kClock));
    ui::Canvas a, b;
    u.Draw(a, m, t0);
    u.Draw(b, m, t0 + 2 * ui::Ui::kHomeShiftMs);
    CHECK(a == b);
}
