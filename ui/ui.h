// Pollen UI: the page ring, input -> edits, drawing, overlays. Platform-free.
//
// UX.md is the specification. What is here in M1:
//   - the page ring on the left encoder (pages with nothing to show yet are skipped),
//     left click switches the page's block on/off, left hold goes HOME;
//   - the right encoder: turn edits (switches wrap, numbers stop), click moves to the
//     next item, hold resets it to its default;
//   - generic edit pages built from the parameter table (header, focus value, footer,
//     panel); COMP's BAND (LO/MD/HI/ALL) in front of the per-band settings, with the
//     band GR panel;
//   - SYSTEM with the CPU panel and the INIT ALL three-turn confirm (no UPDATE: the
//     bootloader is reached with the Patch SM's RESET and BOOT buttons, so a performance
//     can't fall into it);
//   - HOME (METERS and BIG views), notices;
//   - the touch view (M3): a knob turned by hand shows its parameter for 1.2 s; KNOB POP
//     PAGE goes to its page instead, OFF does nothing;
//   - PRESETS (M3): SLOT browses F1-F8 and U1-U16, LOAD and SAVE (user slots only) take
//     three turns; the host loads through the Command queue and saves to storage.
//   - EQ (M3): the plot page, the response with band handles and the compressor's splits.
//   - the page tab strip: the ring in the header for 1.5 s after a left turn (UX.md,
//     The tab strip).
// SCOPE, the spectrum on the EQ plot and the rest come with their milestones (ROADMAP M4, M7).
#pragma once
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include "core/engine_map.h"
#include "core/meters.h"
#include "core/params.h"
#include "core/presets.h"
#include "core/scope.h"
#include "ui/canvas.h"
#include "ui/format.h"
#include "ui/input.h"
#include "ui/splash.h"
#include "ui/touch.h"
#include "ui/widgets.h"

#ifndef POLLEN_VERSION
#define POLLEN_VERSION "0.0-M1"
#endif

namespace pollen::ui
{
using core::Page;
using core::ParamId;

// What the UI asks of the rest of the firmware.
class UiHost
{
  public:
    virtual void InitAll() = 0; // every parameter to its default (a Command)

    // PRESETS. Slots as kUiPreset numbers them: 1-8 F1-F8, 9-24 U1-U16.
    // Posts the preset's sound as one Command; false if a user slot is empty or the
    // queue is full.
    virtual bool LoadPreset(int slot) = 0;
    // Saves the current sound into user slot `slot` (9-24); false if the write failed.
    virtual bool SavePreset(int slot) = 0;
    // User slot `slot` (9-24): in use, and the factory preset it started from (1-8, 0 INIT).
    virtual bool UserSlot(int slot, int& origin) const = 0;
    // DEBUG: clears the CPU peaks (the callback's and each stage's) at the next block.
    virtual void ResetCpuPeaks() {}
    // SCOPE: puts FROM (core::RefFrom) into reference slot 0-3 and stores it; false if
    // there is nothing to capture yet or the flash refused.
    virtual bool CaptureReference(int slot, int from) { return slot < 0 && from < 0; }

  protected:
    ~UiHost() = default;
};

enum class Action : uint8_t
{
    kParam,
    kBand,
    kInitAll,
    kCapture, // SCOPE: three turns, FROM into SLOT
    kVersion,
    kSlot, // PRESETS: browse F1-F8, U1-U16
    kLoad, // PRESETS: three turns
    kSave, // PRESETS: three turns, user slots only
};

struct Item
{
    Action  action = Action::kParam;
    ParamId id     = ParamId::kCount;
};

inline constexpr Page kRing[] = {Page::kHome, Page::kScope, Page::kGlitch, Page::kClock,   Page::kEq,
                                 Page::kComp, Page::kSat,   Page::kLimit,  Page::kCv,      Page::kKnobs,
                                 Page::kPresets, Page::kSystem, Page::kDebug};
constexpr int kRingSize = static_cast<int>(sizeof(kRing) / sizeof(kRing[0]));

inline const char* PageTag(Page p)
{
    switch(p)
    {
        case Page::kGlitch: return "GLT";
        case Page::kClock: return "CLK";
        case Page::kEq: return "EQ";
        case Page::kComp: return "CMP";
        case Page::kSat: return "SAT";
        case Page::kLimit: return "LIM";
        case Page::kCv: return "CV";
        case Page::kKnobs: return "KNB";
        case Page::kPresets: return "PRE";
        case Page::kSystem: return "SYS";
        case Page::kDebug: return "DBG";
        default: break;
    }
    return "";
}

// The parameter a left click switches on and off, if the page has a block.
inline bool BlockParam(Page p, ParamId& id)
{
    switch(p)
    {
        case Page::kGlitch: id = ParamId::kGlitchOn; return true;
        case Page::kEq: id = ParamId::kEqOn; return true;
        case Page::kComp: id = ParamId::kCompOn; return true;
        case Page::kSat: id = ParamId::kSatOn; return true;
        case Page::kLimit: id = ParamId::kLimOn; return true;
        default: break;
    }
    return false;
}

// The EQ's response in dB at f, for the EQ page's curve: the analog shapes
// (dsp::eq::analog) the designs are held to within 0.5 dB, so the curve is what's heard
// to under half a pixel (12 dB is 10 rows).
inline double EqDb(const dsp::EqSettings& s, double f)
{
    namespace an                 = dsp::eq::analog;
    const std::complex<double> h = an::LowShelf(f, s.low_hz, s.low_db) * an::Peak(f, s.bell_hz, s.bell_db, s.bell_q)
                                   * an::HighShelf(f, s.high_hz, s.high_db)
                                   * an::Tilt(f, dsp::eq::kTiltPivotHz, s.tilt_db)
                                   * (s.hpf_on ? an::Hpf(f, s.hpf_hz, s.hpf_24db) : std::complex<double>(1.0));
    return 20.0 * std::log10(std::abs(h));
}

class Ui
{
  public:
    static constexpr int      kMaxItems  = 16;
    static constexpr uint32_t kNoticeMs  = 1500;
    static constexpr uint32_t kClipMs    = 1000;
    static constexpr uint32_t kTouchMs   = 1200;
    static constexpr int      kBandAll   = 3;
    static constexpr int      kFastTurn  = 3; // detents in one poll that count as fast
    static constexpr uint32_t kEditMs    = 2000; // SCOPE's edit line
    static constexpr uint32_t kNavMs     = 1500; // the page tab strip, after the last left turn

    Ui(core::ParamStore& store, UiHost& host) : store_(store), host_(host)
    {
        BuildItems();
        for(int col = 0; col < kWidth; ++col)
            oct_[col] = static_cast<float>(std::log2(ColumnHz(col) / 1000.0));
    }

    // The analyser's latest frame (the main loop, after each one). While SCOPE is frozen
    // the traces stay; the reference slots and the CPU figure always follow.
    void Scope(const core::ScopeData& d)
    {
        if(!frozen_)
        {
            std::memcpy(scope_.live, d.live, sizeof(scope_.live));
            std::memcpy(scope_.avg, d.avg, sizeof(scope_.avg));
            scope_.frames = d.frames;
        }
        std::memcpy(scope_.ref, d.ref, sizeof(scope_.ref));
        std::memcpy(scope_.ref_level, d.ref_level, sizeof(scope_.ref_level));
        std::memcpy(scope_.ref_valid, d.ref_valid, sizeof(scope_.ref_valid));
        for(int s = 0; s < core::ScopeData::kSlots; ++s) // NORMALISE: each slot at the live level
            norm_[s] = scope_.ref_valid[s] && scope_.frames > 0 ? core::NormOffset(scope_, s, scope_.live) : 0.0f;
        scope_.cpu = d.cpu;
    }
    const core::ScopeData& ScopeShown() const { return scope_; }
    bool                   Frozen() const { return frozen_; }
    bool                   Editing(uint32_t now) const { return static_cast<int32_t>(edit_until_ - now) > 0; }

    Page CurrentPage() const
    {
        const Page p = static_cast<Page>(store_.Get(ParamId::kUiPage));
        return Enabled(p) ? p : Page::kHome;
    }
    int  ItemIndex() const { return item_[Index(CurrentPage())]; }
    int  ItemCount(Page p) const { return count_[Index(p)]; }
    Item CurrentItem() const { return items_[Index(CurrentPage())][ItemIndex()]; }
    int  Band() const { return band_; }
    int  ConfirmStep() const { return confirm_; }
    bool Enabled(Page p) const
    {
        if(p == Page::kDebug)
            return store_.Get(ParamId::kDebugPage) != 0;
        return p == Page::kHome || count_[Index(p)] > 0;
    }

    // DEBUG page figures the main loop measures: a frame's draw-and-send time, and the
    // overload response's level (core/overload.h).
    void SetDebug(uint32_t frame_us, int overload)
    {
        frame_us_ = frame_us;
        overload_ = overload;
    }

    void Notice(const char* text, uint32_t now)
    {
        size_t i = 0;
        for(; i + 1 < sizeof(notice_) && text[i]; ++i)
            notice_[i] = text[i];
        notice_[i]    = '\0';
        notice_until_ = now + kNoticeMs;
    }

    // The knob positions (Meters::knob), as often as the main loop runs. A knob turned by
    // hand does what KNOB POP says.
    void Knobs(const float (&pos)[core::Meters::kKnobs], uint32_t now)
    {
        const int k = watch_.Update(now, pos);
        if(k < 0)
            return;
        switch(store_.Get(ParamId::kKnobPop))
        {
            case 0: // TOUCH
                touch_knob_  = k;
                touch_until_ = now + kTouchMs;
                nav_until_   = now;
                break;
            case 1: Reveal(core::kKnobSlots[k].id); break; // PAGE
            default: break;                                // OFF
        }
    }
    bool Touching(uint32_t now) const { return static_cast<int32_t>(touch_until_ - now) > 0; }
    // The page tab strip shows (UX.md, Navigation).
    bool Navigating(uint32_t now) const { return static_cast<int32_t>(nav_until_ - now) > 0; }

    void Input(const Event& e, uint32_t now)
    {
        touch_until_ = now; // the encoders work on the page: show it
        last_input_  = now;
        if(e.type != Ev::kClickLeft) // a left click (the block switch) leaves the strip up
            nav_until_ = e.type == Ev::kTurnLeft ? now + kNavMs : now;
        const Page p = CurrentPage();
        switch(e.type)
        {
            case Ev::kTurnLeft: GoTo(Step(p, e.steps)); break;
            case Ev::kHoldLeft: GoTo(Page::kHome); break;
            case Ev::kClickLeft:
            {
                ParamId block;
                if(BlockParam(p, block))
                    store_.Edit(block, store_.Get(block) ? 0 : 1);
                else
                    SetItem(p, 0);
                break;
            }
            case Ev::kTurnRight:
                if(p == Page::kDebug)
                    break; // nothing to edit
                if(p == Page::kHome)
                    store_.Step(ParamId::kUiHomeView, e.steps > 0 ? 1 : -1);
                else
                    Turn(e.steps, now);
                if(p == Page::kScope)
                    edit_until_ = now + kEditMs;
                break;
            case Ev::kClickRight:
                if(p == Page::kDebug)
                    break;
                if(p == Page::kScope && !Editing(now))
                    ; // the first click only shows the edit line
                else if(p != Page::kHome && count_[Index(p)] > 0)
                    SetItem(p, (ItemIndex() + 1) % count_[Index(p)]);
                if(p == Page::kScope)
                    edit_until_ = now + kEditMs;
                break;
            case Ev::kHoldRight:
                if(p == Page::kDebug)
                {
                    host_.ResetCpuPeaks();
                    Notice("PEAKS RESET", now);
                }
                else if(p == Page::kScope)
                    frozen_ = !frozen_;
                else if(p != Page::kHome)
                    ResetItem();
                break;
            case Ev::kBothHold: break; // bound to nothing (UPDATE was removed)
        }
    }

    // Screen pacing (fix list F3): every frame's I2C traffic reaches the audio input, so the
    // screen is only sent as often as it needs to be. A page with a live spectrum (SCOPE,
    // the EQ plot, HOME's SCOPE view) keeps the scope's rate, as do the touch view and the
    // second after an encoder moves, and CLOCK (its pulses scroll); anything else idles at
    // 10 frames a second (the beat pips move at most a few times a second). Meters hold
    // their peaks (20 dB/s fall), so a peak between frames still shows.
    static constexpr uint32_t kFastFrameMs = 33, kIdleFrameMs = 100, kBusyMs = 1000;
    uint32_t FrameMs(uint32_t now) const
    {
        const Page p    = CurrentPage();
        const bool live = p == Page::kScope || p == Page::kEq || p == Page::kClock
                          || (p == Page::kHome && store_.Get(ParamId::kUiHomeView) == 2)
                          || glitch_.playing || glitch_.waiting; // the box, the marker, WAIT's bar
        const bool busy = static_cast<int32_t>(now - last_input_) < static_cast<int32_t>(kBusyMs);
        return live || busy || Touching(now) || Navigating(now) ? kFastFrameMs : kIdleFrameMs;
    }

    // What has to run on every tick of the main loop, whether or not a frame is drawn.
    void Track(const core::Meters& m, uint32_t now)
    {
        TrackLimiter(m, now);
        glitch_ = m.glitch;
        const bool stopped = clock_.state == static_cast<uint8_t>(core::ClockState::kLocked)
                             && m.clock.state == static_cast<uint8_t>(core::ClockState::kHold);
        clock_ = m.clock;
        if(clock_.state != static_cast<uint8_t>(core::ClockState::kHold))
            pip_beat_ = clock_.beat; // HOLD: the pips stop
        if(stopped)
            Notice("CLOCK STOPPED", now); // once a stop (plan C6)
        if(m.in_clips != last_in_clips_)
        {
            last_in_clips_ = m.in_clips;
            in_clip_until_ = now + kClipMs;
        }
        if(m.out_clips != last_out_clips_)
        {
            last_out_clips_ = m.out_clips;
            out_clip_until_ = now + kClipMs;
        }
    }

    void Draw(Canvas& c, const core::Meters& m, uint32_t now)
    {
        c.Clear();
        Track(m, now);
        const Page p = CurrentPage();
        if(Touching(now))
            DrawTouch(c, m);
        else if(p == Page::kHome)
        {
            const int32_t view = store_.Get(ParamId::kUiHomeView);
            if(view == 1)
                DrawHomeBig(c);
            else if(view == 2)
                DrawHomeScope(c);
            else
                DrawHome(c, m, now);
        }
        else if(p == Page::kScope)
            DrawScope(c, now);
        else if(p == Page::kEq)
            DrawEqPlot(c, m);
        else if(p == Page::kDebug)
            DrawDebug(c, m);
        else
            DrawEdit(c, p, m);
        if(Navigating(now) && !Touching(now))
            DrawTabs(c, p);
        if(static_cast<int32_t>(notice_until_ - now) > 0)
            ::pollen::ui::Notice(c, notice_);
    }

    // The power-up splash (ui/splash.h), `ms` after it started: a flower, its pollen blown
    // into POLLEN, the version. splash::kDurationMs long; later times keep it moving.
    static void DrawBoot(Canvas& c, uint32_t ms) { splash::Draw(c, ms, "V" POLLEN_VERSION); }

  private:
    static int Index(Page p) { return static_cast<int>(p); }

    // The page tab strip over the page just drawn: the enabled pages in ring order.
    void DrawTabs(Canvas& c, Page p) const
    {
        const char* tags[kRingSize];
        int         n = 0, at = 0;
        for(const Page q : kRing)
            if(Enabled(q))
            {
                if(q == p)
                    at = n;
                tags[n++] = q == Page::kHome ? "HOM" : q == Page::kScope ? "SCP" : PageTag(q);
            }
        ParamId block;
        const bool on = !BlockParam(p, block) || store_.Get(block) != 0;
        TabStrip(c, tags, n, at, on, p != Page::kHome);
    }

    void BuildItems()
    {
        for(int pi = 0; pi < core::kNumPages; ++pi)
        {
            const Page p = static_cast<Page>(pi);
            int        n = 0;
            if(p == Page::kComp)
                items_[pi][n++] = {Action::kBand, ParamId::kCount};
            if(p == Page::kKnobs) // CV BASE: every knob's BASE, wherever its own page is
                for(const int k : core::kKnobPanel)
                    items_[pi][n++] = {Action::kParam, core::kKnobSlots[k].id};
            for(int order = 0; order < 32; ++order)
                for(int i = 0; i < core::kNumParams && n < kMaxItems; ++i)
                {
                    const core::ParamDef& d = core::Def(i);
                    ParamId               block;
                    if(d.page != p || d.order != order || p == Page::kHome || p == Page::kNone)
                        continue;
                    if(BlockParam(p, block) && block == d.id)
                        continue;
                    if(p == Page::kKnobs && KnobSlotOf(d.id) >= 0)
                        continue; // already there, in knob order
                    if((d.flags & core::flag::kBand) && (core::Def(i - 1).flags & core::flag::kBand)
                       && core::Def(i - 1).order == d.order)
                        continue; // bands 1 and 2: shown through BAND
                    items_[pi][n++] = {Action::kParam, d.id};
                    if(p == Page::kScope && d.id == ParamId::kScopeFrom)
                        items_[pi][n++] = {Action::kCapture, ParamId::kCount}; // right after FROM
                }
            if(p == Page::kPresets)
            {
                items_[pi][n++] = {Action::kSlot, ParamId::kCount};
                items_[pi][n++] = {Action::kLoad, ParamId::kCount};
                items_[pi][n++] = {Action::kSave, ParamId::kCount};
            }
            if(p == Page::kSystem)
            {
                items_[pi][n++] = {Action::kInitAll, ParamId::kCount};
                items_[pi][n++] = {Action::kVersion, ParamId::kCount};
            }
            count_[pi] = n;
            item_[pi]  = 0;
        }
    }

    Page Step(Page from, int steps) const
    {
        int at = 0;
        for(int i = 0; i < kRingSize; ++i)
            if(kRing[i] == from)
                at = i;
        const int dir = steps > 0 ? 1 : -1;
        for(int k = 0; k < (steps > 0 ? steps : -steps); ++k)
            do
                at = (at + dir + kRingSize) % kRingSize;
            while(!Enabled(kRing[at]));
        return kRing[at];
    }

    void GoTo(Page p)
    {
        confirm_ = 0;
        if(p == Page::kPresets && store_.Get(ParamId::kUiPreset) > 0)
            slot_ = store_.Get(ParamId::kUiPreset); // start the browse at the loaded preset
        store_.Edit(ParamId::kUiPage, Index(p));
    }
    void SetItem(Page p, int i)
    {
        item_[Index(p)] = i;
        confirm_        = 0;
    }
    // ---- EQ: the plot page (UX.md, EQ) ----

    // The plot's columns: 20 Hz-20 kHz, log (the same columns as SCOPE).
    static constexpr int kPlotY0 = 10, kPlotY1 = 31, kPlotMid = (kPlotY0 + kPlotY1) / 2, kPlotHalf = 10; // rows per 12 dB
    static double ColumnHz(int col) { return 20.0 * std::pow(1000.0, col / 127.0); }
    static int    HzColumn(double hz) { return static_cast<int>(std::lround(std::log10(hz / 20.0) / 3.0 * 127.0)); }
    static int    DbRow(double db) { return kPlotMid - static_cast<int>(std::lround(db / 12.0 * kPlotHalf)); }

    // The band an EQ item belongs to (its handle is filled): 0 HPF, 1 LOW, 2 BELL, 3 HIGH, -1 none.
    static int EqBand(ParamId id)
    {
        switch(id)
        {
            case ParamId::kHpf:
            case ParamId::kHpfSlope: return 0;
            case ParamId::kLowGain:
            case ParamId::kLowFreq: return 1;
            case ParamId::kBellGain:
            case ParamId::kBellFreq:
            case ParamId::kBellQ: return 2;
            case ParamId::kHighGain:
            case ParamId::kHighFreq: return 3;
            default: return -1;
        }
    }

    // Header with the value inverse at the right; the response with a cleared halo (dotted
    // while the EQ is off), its band handles, and the compressor's splits dashed. The
    // spectrum and the target join with the scope (M4). TILT includes the mini knob.
    void DrawEqPlot(Canvas& c, const core::Meters& m)
    {
        store_.Snapshot(plot_set_);
        const auto               e  = core::ToEngine(plot_set_, core::FromPositions(m.knob));
        const bool               on = !e.eq_bypass;

        const Item    it  = CurrentItem();
        const ParamId id  = it.action == Action::kParam ? it.id : ParamId::kCount;
        char          v[kValueChars] = "";
        if(id != ParamId::kCount)
            FormatValue(id, store_.Get(id), v);
        Header(c, "EQ", id != ParamId::kCount ? core::Def(id).name : "", on, PipState(), PipBeat(), false, PipBeats());
        if(*v)
            c.InvText(104 - Canvas::Width(v, kFont6x8) - 2, 0, v, kFont6x8);

        if(scope_.frames > 0) // SCOPE's live trace (after its TILT), a 25% dither area
        {
            const float range = store_.Physical(ParamId::kScopeRange);
            for(int col = 0; col < kWidth; col += 2)
                for(int y = LevelRow(Tilted(scope_.live[col], col), range, kPlotY0, kPlotY1); y <= kPlotY1; ++y)
                    if(y % 2 == 0)
                        c.Set(col, y);
        }

        for(const float xo : {e.comp.xover_lo_hz, e.comp.xover_hi_hz})
            c.VLine(HzColumn(xo), kPlotY0, kPlotY1, 3);

        if(HasRef()) // the target: SCOPE's current slot, dashed 2 on 2 off, inverting what it crosses
        {
            const int32_t slot  = store_.Get(ParamId::kScopeSlot);
            const float   range = store_.Physical(ParamId::kScopeRange);
            for(int col = 0; col < kWidth; ++col)
                if((col / 2) % 2 == 0)
                {
                    const int y = LevelRow(Tilted(RefDb(slot, col), col), range, kPlotY0, kPlotY1);
                    c.Set(col, y, !c.Get(col, y));
                }
        }

        { // the item position in the plot's top-right corner (under the response, which wins)
            char      pos[8];
            const int w = Canvas::Width(ItemPos(pos, ItemIndex(), count_[Index(Page::kEq)]), kFont4x6);
            c.Rect(kWidth - w - 2, kPlotY0, kWidth - 1, kPlotY0 + 6, true, false);
            c.Text(kWidth - w, kPlotY0, pos, kFont4x6);
        }

        int pts[kWidth];
        for(int col = 0; col < kWidth; ++col)
            pts[col] = DbRow(EqDb(e.eq, ColumnHz(col)));
        auto span = [&](int col, int& a, int& b) {
            a = pts[col];
            b = col ? pts[col - 1] : pts[col];
            if(a > b)
            {
                const int t = a;
                a           = b;
                b           = t;
            }
        };
        for(int col = 0; col < kWidth; ++col) // the halo
        {
            int a, b;
            span(col, a, b);
            for(int y = a - 1; y <= b + 1; ++y)
                if(y >= kPlotY0 && y <= kPlotY1)
                    c.Set(col, y, false);
        }
        for(int col = 0; col < kWidth; ++col)
        {
            int a, b;
            span(col, a, b);
            if(on || col % 3 == 0)
                c.VLine(col, a > kPlotY0 ? a : kPlotY0, b < kPlotY1 ? b : kPlotY1);
        }

        const float hz[4] = {e.eq.hpf_hz, e.eq.low_hz, e.eq.bell_hz, e.eq.high_hz};
        const int   sel   = id != ParamId::kCount ? EqBand(id) : -1;
        for(int b = 0; b < 4; ++b)
        {
            const int x = HzColumn(hz[b]);
            int       y = pts[x < 0 ? 0 : x > kWidth - 1 ? kWidth - 1 : x];
            y           = y < kPlotY0 + 1 ? kPlotY0 + 1 : y > kPlotY1 - 1 ? kPlotY1 - 1 : y;
            c.Rect(x - 2, y - 2, x + 2, y + 2, true, false);
            c.Rect(x - 1, y - 1, x + 1, y + 1, b == sel);
            if(b == sel)
                c.VLine(x, y + 3, kPlotY1, 2);
        }
    }

    // The knob slot (core::kKnobSlots) that moves id, or -1.
    static int KnobSlotOf(ParamId id)
    {
        for(int k = 0; k < core::kNumKnobSlots; ++k)
            if(core::kKnobSlots[k].id == id)
                return k;
        return -1;
    }

    // KNOBS (G12): ten knobs in panel order, a 3 px bar each on a dotted track (from the
    // centre for TILT), the numbers `12345678LR` under them; the edited knob underlined
    // (inverted 4x6 is unreadable at 4 px a knob).
    void DrawKnobsPanel(Canvas& c, const core::Meters& m) const
    {
        static const char* const kNum[] = {"1", "2", "3", "4", "5", "6", "7", "8", "L", "R"};
        const Item               it     = CurrentItem();
        const int                sel    = it.action == Action::kParam ? KnobSlotOf(it.id) : -1;
        for(int j = 0; j < core::kNumKnobSlots; ++j)
        {
            const int k   = core::kKnobPanel[j];
            const int x   = 84 + j * 4;
            float     pos = m.knob[k];
            pos           = pos < 0.0f ? 0.0f : pos > 1.0f ? 1.0f : pos;
            c.VLine(x + 1, 11, 22, 2);
            const int top = 22 - static_cast<int>(std::lround(pos * 11.0f));
            if(core::kKnobSlots[k].offset == -0.5f)
                c.Rect(x, top < 17 ? top : 17, x + 2, top < 17 ? 17 : top, true);
            else
                c.Rect(x, top, x + 2, 22, true);
            c.Text(x, 24, kNum[j], kFont4x6);
            if(k == sel)
                c.Rect(x, 30, x + 2, 31, true);
        }
    }

    // KNOB POP PAGE: the parameter's page, at its item.
    void Reveal(ParamId id)
    {
        const Page p = core::Def(id).page;
        if(!Enabled(p))
            return;
        if(CurrentPage() != p)
            GoTo(p);
        for(int i = 0; i < count_[Index(p)]; ++i)
            if(items_[Index(p)][i].action == Action::kParam && items_[Index(p)][i].id == id && item_[Index(p)] != i)
                SetItem(p, i);
    }

    // The touch view (UX.md): the knob's tag and parameter, the value it gives (BASE plus
    // the knob), the knob position, and a bar filled to it (from the centre for TILT).
    // CV can't be told from the knob (HARDWARE.md: the knob attenuates the jack), so the
    // `+CV` / NOW line and the CV notch wait for CV BASE detection.
    //
    // The glitch's knobs (M6) say more: K2 what CHANCE is rolled against (`EACH 1 BEAT`,
    // G5); K3 the type's place in the ten, on a bar cut into ten; K4 what VARIATION does to
    // the type (`ROLL: FAST`, G6); K5 DECAY over its first half, then PITCH with DECAY
    // full, a notch at the middle (G7).
    void DrawTouch(Canvas& c, const core::Meters& m) const
    {
        const core::KnobSlot& s   = core::kKnobSlots[touch_knob_];
        float                 pos = m.knob[touch_knob_];
        pos                       = pos < 0.0f ? 0.0f : pos > 1.0f ? 1.0f : pos;
        const int32_t base        = store_.Get(s.id);
        const int32_t raw         = core::SlotRaw(s, base, pos);
        char          v[kValueChars], pct[8], line[24];
        *fmt::Digits(pct, static_cast<uint32_t>(std::lround(pos * 100.0f))) = '\0';
        Join(line, sizeof(line), "KNOB", pct, "%");
        const bool pitch = s.id == ParamId::kGlitchDecay && pos > 0.5f;
        Header(c, s.tag, pitch ? "PITCH" : s.label, true, PipState(), PipBeat(), glitch_.playing, PipBeats());
        if(s.id == ParamId::kGlitchDecay)
        {
            // the value core::ToGlitch gives: DECAY to 100%, then PITCH to -12 st
            const float b = core::ToPhysical(s.id, base);
            if(pitch)
                fmt::Fixed(v, fmt::Round(-120.0f * (2.0f * pos - 1.0f)), 1, true);
            else
                fmt::Fixed(v, fmt::Round(100.0f * (b + (1.0f - b) * 2.0f * pos)), 0, false);
            FocusValue(c, v, pitch ? "ST" : "%");
        }
        else if(s.id == ParamId::kInTrim)
        {
            // IN (mini L): its taper on IN TRIM's BASE, silent at the bottom
            const float db = core::InDb(base, pos);
            if(db <= core::kInSilentDb)
                FocusValue(c, "OFF", "");
            else
            {
                fmt::Fixed(v, fmt::Round(10.0f * db), 1, true);
                FocusValue(c, v, "dB");
            }
        }
        else
        {
            FormatValue(s.id, raw, v);
            FocusValue(c, v, UnitText(s.id, raw, true));
        }
        int y = 13;
        if(s.id == ParamId::kGlitchType)
        {
            char n[4];
            *fmt::Digits(n, static_cast<uint32_t>(raw + 1)) = '\0';
            char t[16];
            Join(t, sizeof(t), n, "OF 11", "");
            c.Text(82, y, t, kFont4x6);
            y += 7;
        }
        c.Text(82, y, line, kFont4x6);
        y += 7;
        if(s.id == ParamId::kGlitchChance)
        {
            Join(line, sizeof(line), "EACH", core::names::kLength[store_.Get(ParamId::kGlitchLength)], "");
            c.Text(82, y, line, kFont4x6, true, kWidth);
        }
        else if(s.id == ParamId::kGlitchVariation)
        {
            const int32_t t = core::SlotRaw(core::kKnobSlots[core::kK1], store_.Get(ParamId::kGlitchType), m.knob[core::kK1]);
            c.Text(82, y, kVariationDoes[t], kFont4x6, true, kWidth);
        }
        else if(s.id == ParamId::kGlitchDecay)
            c.Text(82, y, pitch ? "DECAY FULL" : "THEN PITCH", kFont4x6);

        c.Rect(0, 28, 127, 31);
        if(s.id == ParamId::kGlitchType)
        {
            // eleven cells (the ten types, then RANDOM), the type's filled
            constexpr float kCell = 127.0f / static_cast<float>(core::kTypePositions);
            for(int k = 1; k < core::kTypePositions; ++k)
                c.VLine(static_cast<int>(std::lround(static_cast<float>(k) * kCell)), 28, 31);
            const int a = static_cast<int>(std::lround(static_cast<float>(raw) * kCell)) + 1;
            const int b = static_cast<int>(std::lround(static_cast<float>(raw + 1) * kCell)) - 1;
            c.Rect(a, 29, b < 126 ? b : 126, 30, true);
            return;
        }
        const int x = 1 + static_cast<int>(std::lround(pos * 125.0f));
        const bool centre = s.offset == -0.5f;
        const int  from   = centre ? 63 : 1;
        if(x != from)
            c.Rect(x < from ? x : from, 29, x < from ? from : x, 30, true);
        if(centre || s.id == ParamId::kGlitchDecay)
            c.VLine(63, 26, 27);
    }

    // What VARIATION is for each type (the K2 touch view, TARGETS.md: one amount a type),
    // in TYPE's order, RANDOM last; 11 characters at most (the panel's width in 4x6).
    static constexpr const char* kVariationDoes[] = {"REPEAT LEN",  "ROLL SPEED", "REV LENGTH", "STOP TIME",
                                                     "RUN-UP TIME", "PITCH STEP", "SKIP JUMPS", "GRAIN SIZE",
                                                     "CHOP STEPS",  "CRUSH",      "PER TYPE"};

    // The ids an edit of `first` touches: the selected band, or all three.
    template <typename F>
    void ForBands(ParamId first, F f)
    {
        if(!(core::Def(first).flags & core::flag::kBand))
            f(first);
        else if(band_ == kBandAll)
            for(int b = 0; b < core::kNumBands; ++b)
                f(core::BandId(first, b));
        else
            f(core::BandId(first, band_));
    }

    void Turn(int steps, uint32_t now)
    {
        const Item it = CurrentItem();
        switch(it.action)
        {
            case Action::kBand: band_ = ((band_ + steps) % 4 + 4) % 4; break;
            case Action::kParam:
            {
                const core::ParamDef& d    = core::Def(it.id);
                int                   s    = steps;
                const int             span = d.max - d.min;
                if(d.curve != core::Curve::kEnum && (steps >= kFastTurn || steps <= -kFastTurn) && span > 48)
                    s *= span / 48; // acceleration: a fast turn crosses the range in ~48 detents
                if(d.curve == core::Curve::kEnum && band_ == kBandAll && (d.flags & core::flag::kBand))
                {
                    // ALL sets every band to the shown band's next value
                    const int32_t n = d.max - d.min + 1;
                    const int32_t v = ((store_.Get(core::BandId(it.id, 1)) - d.min + s) % n + n) % n + d.min;
                    ForBands(it.id, [&](ParamId id) { store_.Edit(id, v); });
                }
                else
                    ForBands(it.id, [&](ParamId id) { store_.Step(id, s); });
                break;
            }
            case Action::kSlot:
                slot_ = ((slot_ - 1 + steps) % kSlots + kSlots) % kSlots + 1; // the list wraps
                confirm_ = 0;
                break;
            case Action::kSave:
                if(slot_ <= core::kFactoryPresets)
                {
                    Notice("USER SLOTS ONLY", now);
                    confirm_ = 0;
                    break;
                }
                [[fallthrough]];
            case Action::kLoad:
            {
                confirm_ += steps;
                confirm_ = confirm_ < 0 ? 0 : confirm_ > 3 ? 3 : confirm_;
                if(confirm_ < 3)
                    break;
                confirm_ = 0;
                char tag[24], msg[24];
                SlotLine(slot_, tag, sizeof(tag), false);
                if(it.action == Action::kLoad)
                {
                    int        origin = 0;
                    const bool empty  = slot_ > core::kFactoryPresets && !host_.UserSlot(slot_, origin);
                    if(empty)
                        Join(msg, sizeof(msg), core::names::kPresetSlot[slot_], "IS EMPTY", "");
                    else if(host_.LoadPreset(slot_))
                        Join(msg, sizeof(msg), tag, "LOADED", "");
                    else
                        Join(msg, sizeof(msg), "BUSY: TRY AGAIN", "", "");
                }
                else if(host_.SavePreset(slot_))
                {
                    store_.Edit(ParamId::kUiPreset, slot_);
                    store_.Edit(ParamId::kUiEdited, 0);
                    Join(msg, sizeof(msg), core::names::kPresetSlot[slot_], "SAVED", "");
                }
                else
                    Join(msg, sizeof(msg), "SAVE FAILED", "", "");
                Notice(msg, now);
                break;
            }
            case Action::kCapture:
            {
                confirm_ += steps;
                confirm_ = confirm_ < 0 ? 0 : confirm_ > 3 ? 3 : confirm_;
                if(confirm_ < 3)
                    break;
                confirm_ = 0;
                const int32_t slot = store_.Get(ParamId::kScopeSlot), from = store_.Get(ParamId::kScopeFrom);
                const char*   tag  = core::names::kScopeSlot[slot];
                char          msg[24];
                if(host_.CaptureReference(slot, from))
                    Join(msg, sizeof(msg), tag, from == static_cast<int32_t>(core::RefFrom::kClear) ? "CLEARED" : "CAPTURED", "");
                else if(from == static_cast<int32_t>(core::RefFrom::kAverage) && scope_.frames == 0)
                    Join(msg, sizeof(msg), "NO SIGNAL YET", "", "");
                else
                    Join(msg, sizeof(msg), "SAVE FAILED", "", "");
                Notice(msg, now);
                break;
            }
            case Action::kInitAll:
                confirm_ += steps;
                confirm_ = confirm_ < 0 ? 0 : confirm_ > 3 ? 3 : confirm_;
                if(confirm_ == 3)
                {
                    confirm_ = 0;
                    host_.InitAll();
                    Notice("ALL AT DEFAULTS", now);
                }
                break;
            case Action::kVersion: break;
        }
    }

    void ResetItem()
    {
        const Item it = CurrentItem();
        if(it.action == Action::kParam)
            ForBands(it.id, [&](ParamId id) { store_.Edit(id, core::Def(id).def); });
        else if(it.action == Action::kBand)
            band_ = 1;
        confirm_ = 0;
    }

    // ---- drawing

    // The value an item shows: for a band parameter, the selected band's (the mid band's
    // under ALL).
    ParamId Shown(ParamId first) const
    {
        if(!(core::Def(first).flags & core::flag::kBand))
            return first;
        return core::BandId(first, band_ == kBandAll ? 1 : band_);
    }

    static const char* BandName(int b)
    {
        static const char* const k[] = {"LO", "MD", "HI", "ALL"};
        return k[b];
    }

    // "NAME VALUE UNIT" for the footer, in 4x6 capitals.
    void ItemSummary(const Item& it, char* out, int cap) const
    {
        char v[kValueChars];
        out[0] = '\0';
        switch(it.action)
        {
            case Action::kBand: Join(out, cap, "BAND", BandName(band_), ""); return;
            case Action::kInitAll: Join(out, cap, "INIT ALL", "", ""); return;
            case Action::kCapture: Join(out, cap, "CAPTURE", ConfirmText(confirm_), ""); return;
            case Action::kVersion: Join(out, cap, "VERSION", "", ""); return;
            case Action::kSlot: Join(out, cap, "SLOT", core::names::kPresetSlot[slot_], ""); return;
            case Action::kLoad: Join(out, cap, "LOAD", ConfirmText(0), ""); return;
            case Action::kSave: Join(out, cap, "SAVE", ConfirmText(0), ""); return;
            case Action::kParam: break;
        }
        const ParamId id  = Shown(it.id);
        const int32_t raw = store_.Get(id);
        FormatValue(id, raw, v);
        Join(out, cap, core::Def(id).name, v, UnitText(id, raw, false));
    }
    static void Join(char* out, int cap, const char* a, const char* b, const char* unit)
    {
        int n = 0;
        for(const char* s = a; *s && n < cap - 1; ++s)
            out[n++] = *s;
        if(*b && n < cap - 1)
            out[n++] = ' ';
        for(const char* s = b; *s && n < cap - 1; ++s)
            out[n++] = *s;
        for(const char* s = unit; *s && n < cap - 1; ++s)
            out[n++] = *s;
        out[n] = '\0';
    }

    void DrawEdit(Canvas& c, Page p, const core::Meters& m)
    {
        ParamId    block;
        const bool has_block = BlockParam(p, block);
        const bool on        = !has_block || store_.Get(block) != 0;
        const Item it        = CurrentItem();
        const int  n         = count_[Index(p)];

        char name[24], v[kValueChars];
        name[0] = '\0';
        switch(it.action)
        {
            case Action::kParam:
                if(core::Def(it.id).flags & core::flag::kBand)
                    Join(name, sizeof(name), BandName(band_), core::Def(it.id).name, "");
                else if(p == Page::kKnobs && KnobSlotOf(it.id) >= 0) // "K7 SAT DRIVE": the knob's BASE
                    Join(name, sizeof(name), core::kKnobSlots[KnobSlotOf(it.id)].tag,
                         core::kKnobSlots[KnobSlotOf(it.id)].label, "");
                else
                    Join(name, sizeof(name), core::Def(it.id).name, "", "");
                break;
            case Action::kBand: Join(name, sizeof(name), "BAND", "", ""); break;
            case Action::kInitAll: Join(name, sizeof(name), "INIT ALL", "", ""); break;
            case Action::kCapture: Join(name, sizeof(name), "CAPTURE", "", ""); break;
            case Action::kVersion: Join(name, sizeof(name), "VERSION", "", ""); break;
            case Action::kSlot: Join(name, sizeof(name), "SLOT", "", ""); break;
            case Action::kLoad: Join(name, sizeof(name), "LOAD", "", ""); break;
            case Action::kSave: Join(name, sizeof(name), "SAVE", "", ""); break;
        }
        Header(c, PageTag(p), name, on, PipState(), PipBeat(), glitch_.playing, PipBeats());

        switch(it.action)
        {
            case Action::kParam:
            {
                const ParamId id  = Shown(it.id);
                const int32_t raw = store_.Get(id);
                FormatValue(id, raw, v);
                FocusValue(c, v, UnitText(id, raw, true));
                break;
            }
            case Action::kBand: FocusValue(c, BandName(band_), ""); break;
            case Action::kVersion:
                FocusValue(c, POLLEN_VERSION, "");
                break;
            case Action::kSlot:
            {
                char nm[16];
                SlotName(slot_, nm, sizeof(nm));
                FocusValue(c, nm, "");
                c.Text(66, 13, core::names::kPresetSlot[slot_], kFont4x6, true, layout::kFocusRight);
                break;
            }
            case Action::kLoad:
            case Action::kSave:
            {
                FocusValue(c, ConfirmText(confirm_), "");
                const char* tag = core::names::kPresetSlot[slot_];
                char        line[16];
                if(it.action == Action::kSave && slot_ <= core::kFactoryPresets)
                {
                    c.Text(28, 13, "USER", kFont4x6, true, layout::kFocusRight);
                    c.Text(28, 19, "SLOTS ONLY", kFont4x6, true, layout::kFocusRight);
                    break;
                }
                if(confirm_ == 2)
                {
                    c.Text(28, 13, "ONE MORE", kFont4x6, true, layout::kFocusRight);
                    Join(line, sizeof(line), "TURN:", tag, "");
                }
                else
                {
                    c.Text(28, 13, "3 TURNS", kFont4x6, true, layout::kFocusRight);
                    Join(line, sizeof(line), it.action == Action::kLoad ? "LOAD" : "SAVE", tag, "");
                }
                c.Text(28, 19, line, kFont4x6, true, layout::kFocusRight);
                break;
            }
            case Action::kInitAll:
            {
                FocusValue(c, ConfirmText(confirm_), "");
                c.Text(28, 13, confirm_ == 2 ? "ONE MORE" : "3 TURNS:", kFont4x6, true, layout::kFocusRight);
                c.Text(28, 19, "INIT ALL", kFont4x6, true, layout::kFocusRight);
                break;
            }
            case Action::kCapture: FocusValue(c, ConfirmText(confirm_), ""); break; // drawn on SCOPE's edit line
        }

        char next[40];
        if(it.action == Action::kParam && band_ == kBandAll && (core::Def(it.id).flags & core::flag::kBand)
           && core::Def(it.id).curve != core::Curve::kEnum)
        {
            // ALL: the footer shows the other two bands (the big value is the mid band's)
            char lo[kValueChars], hi[kValueChars];
            const ParamId l = core::BandId(it.id, 0), h = core::BandId(it.id, 2);
            FormatValue(l, store_.Get(l), lo);
            FormatValue(h, store_.Get(h), hi);
            char a[16], b[16];
            Join(a, sizeof(a), "LO", lo, UnitText(l, store_.Get(l), false));
            Join(b, sizeof(b), "HI", hi, UnitText(h, store_.Get(h), false));
            Join(next, sizeof(next), a, b, "");
            c.Text(0, layout::kFooterY, next, kFont4x6, true, layout::kFocusRight);
        }
        else if(it.action == Action::kParam && it.id == ParamId::kClockDownbeat)
            c.Text(0, layout::kFooterY, "TURN MOVES BEAT 1", kFont4x6, true, layout::kFocusRight);
        else if(it.action == Action::kParam && core::IsAuto(it.id, store_.Get(it.id)))
        {
            // AUTO: the footer shows the value in use, `= 4.2MS` (plan C5)
            char d[16];
            fmt::Fixed(d, fmt::Round(clock_.delay_ms * 10.0f), 1, false);
            Join(next, sizeof(next), "=", d, "MS");
            Footer(c, ItemIndex(), n, next);
        }
        else
        {
            ItemSummary(items_[Index(p)][(ItemIndex() + 1) % n], next, sizeof(next));
            Footer(c, ItemIndex(), n, next);
        }

        Panel(c);
        if(!on)
            PanelOff(c);
        else if(p == Page::kComp)
            DrawCompPanel(c, m);
        else if(p == Page::kSystem)
            DrawCpuPanel(c, m);
        else if(p == Page::kSat)
            DrawSatPanel(c, m);
        else if(p == Page::kLimit)
            DrawLimitPanel(c);
        else if(p == Page::kKnobs)
            DrawKnobsPanel(c, m);
        else if(p == Page::kPresets)
            DrawPresetPanel(c);
        else if(p == Page::kClock && it.action == Action::kParam && it.id == ParamId::kClockDownbeat)
            DrawDownbeatPanel(c);
        else if(p == Page::kClock)
            DrawClockPanel(c);
        else if(p == Page::kGlitch)
            DrawGlitchPanel(c, m);
    }

    // The beat pips (UX.md, Screen anatomy): outlined while locking, else the beat filled,
    // on the internal tempo too with no clock (plan C2: the grid runs on it); in HOLD they
    // stop where they were. One a beat up to BAR LEN 8, then the beat modulo 8 (C3).
    Beat PipState() const
    {
        return clock_.state == static_cast<uint8_t>(core::ClockState::kLocking) ? Beat::kLocking : Beat::kLocked;
    }
    int PipBeats() const { return store_.Get(ParamId::kBarLen); }
    int PipBeat() const { return pip_beat_ % PipCount(PipBeats()); }

    // Where the tempo comes from (plan C1): BPM for a clock (locked or locking), INT for
    // the internal tempo, HLD when the clock stopped and the grid holds its tempo.
    const char* TempoLabel() const
    {
        switch(static_cast<core::ClockState>(clock_.state))
        {
            case core::ClockState::kNoClock: return "INT";
            case core::ClockState::kHold: return "HLD";
            default: break;
        }
        return "BPM";
    }

    // The tempo, `128.0`.
    void TempoText(char* out) const { fmt::Fixed(out, fmt::Round(clock_.bpm * 10.0f), 1, false); }

    // CLOCK: the tempo, the jitter (or what the clock is doing), and the last edges
    // scrolling left, 4 px a pulse: a stray is a short tick.
    void DrawClockPanel(Canvas& c) const
    {
        char t[16];
        TempoText(t);
        c.Text(81, 12, t, kFont6x8);
        switch(static_cast<core::ClockState>(clock_.state))
        {
            case core::ClockState::kNoClock: // the internal tempo, and how to set it
                c.Text(81, 21, "INT TEMPO", kFont4x6);
                c.Text(81, 26, "TAP ON SYNC", kFont4x6);
                return;
            case core::ClockState::kLocking: c.Text(81, 21, "LOCKING", kFont4x6); break;
            case core::ClockState::kHold: c.Text(81, 21, "HOLD", kFont4x6); break;
            case core::ClockState::kLocked:
            {
                char j[16], line[24];
                fmt::Fixed(j, fmt::Round(clock_.jitter_ms * 10.0f), 1, false);
                Join(line, sizeof(line), "JIT", j, "MS"); // JIT 0.3MS
                c.Text(81, 21, line, kFont4x6);
                break;
            }
        }
        for(int i = 0; i < clock_.edges && i < core::ClockView::kEdges; ++i)
        {
            const int x = 125 - static_cast<int>(std::lround(clock_.edge_age[i] * 4.0f));
            if(x < 80)
                continue;
            c.VLine(x, (clock_.edge_ok >> i) & 1u ? 28 : 30, 31);
        }
    }

    // DOWNBEAT (plan C4): the bar's beats as the clock counts them from its lock, the one
    // playing filled, beat 1 marked under the beat DOWNBEAT has moved it to. Big boxes
    // for bars of up to 4 beats; small ones, 8 to a row, for longer bars.
    void DrawDownbeatPanel(Canvas& c) const
    {
        const int bar  = store_.Get(ParamId::kBarLen);
        const int d    = store_.Get(ParamId::kClockDownbeat);
        const int one  = ((d % bar) + bar) % bar;              // beat 1, counted from the lock
        const int play = (clock_.beat + one) % bar;             // the beat playing, the same way
        if(bar <= 4)
        {
            for(int b = 0; b < bar; ++b)
            {
                const int x0 = 82 + b * 11;
                c.Rect(x0, 13, x0 + 8, 21, b == play);
                if(b != play)
                    c.Rect(x0 + 2, 15, x0 + 6, 19, true, false);
            }
            c.Text(82 + one * 11 + 3, 25, "1", kFont4x6);
            return;
        }
        for(int b = 0; b < bar; ++b)
        {
            const int x0 = 81 + (b % 8) * 6, y0 = 12 + (b / 8) * 9;
            c.Rect(x0, y0, x0 + 4, y0 + 4, b == play);
            if(b != play)
                c.Rect(x0 + 1, y0 + 1, x0 + 3, y0 + 3, true, false);
            if(b == one)
                c.HLine(x0, x0 + 4, y0 + 6);
        }
    }

    // PRESETS: the slots either side of the selected one, `>` on the selection.
    void DrawPresetPanel(Canvas& c) const
    {
        for(int i = 0; i < 3; ++i)
        {
            const int slot = ((slot_ - 1 + i - 1) % kSlots + kSlots) % kSlots + 1;
            char      line[24], row[26];
            SlotLine(slot, line, sizeof(line), true);
            row[0] = i == 1 ? '>' : ' ';
            Join(row + 1, static_cast<int>(sizeof(row)) - 1, line, "", "");
            c.Text(81, 12 + i * 7, row, kFont4x6, true, kWidth);
        }
    }

    // A slot's name: the factory name; for a user slot the factory preset it started from
    // and `+`, USER if it started from INIT, `-` if empty.
    void SlotName(int slot, char* out, int cap) const
    {
        if(slot <= core::kFactoryPresets)
        {
            Join(out, cap, core::kFactory[slot - 1].name, "", "");
            return;
        }
        int origin = 0;
        if(!host_.UserSlot(slot, origin))
            Join(out, cap, "-", "", "");
        else if(origin >= 1 && origin <= core::kFactoryPresets)
            Join(out, cap, core::kFactory[origin - 1].name, "", "+");
        else
            Join(out, cap, "USER", "", "");
    }
    // `F3 PUNCH`, `U2 GLUE+`, `U3 -`; with `full` false, a user slot is just its tag.
    void SlotLine(int slot, char* out, int cap, bool full) const
    {
        char nm[16];
        SlotName(slot, nm, sizeof(nm));
        if(!full && slot > core::kFactoryPresets)
            Join(out, cap, core::names::kPresetSlot[slot], "", "");
        else
            Join(out, cap, core::names::kPresetSlot[slot], nm, "");
    }

    // Per band: GR bar hanging from the top (0-12 dB), the band's character under it, a
    // line under the band(s) being edited.
    void DrawCompPanel(Canvas& c, const core::Meters& m) const
    {
        static const char* const kChar[] = {"VCA", "FET", "OPT"};
        for(int b = 0; b < core::kNumBands; ++b)
        {
            const int x  = 81 + b * 16;
            float     gr = m.band_gr_db[b];
            gr           = gr < 0.0f ? 0.0f : gr > 12.0f ? 12.0f : gr;
            const int n  = static_cast<int>(std::lround(gr / 12.0f * 11.0f));
            c.Rect(x + 2, 11, x + 10, 22);
            c.Rect(x + 2, 11, x + 10, 11 + n, true);
            c.Text(x, 24, kChar[store_.Get(core::BandId(ParamId::kCompChar, b))], kFont4x6);
            if(band_ == kBandAll || band_ == b)
                c.HLine(x, x + 11, 31);
        }
    }

    // SAT: the TYPE's curve at the DRIVE playing now (BASE plus K7), input -1..1 across,
    // output -1..1 up (dsp::sat::StaticCurve); the axes dotted.
    void DrawSatPanel(Canvas& c, const core::Meters& m) const
    {
        constexpr int x0 = 82, x1 = 126, y0 = 10, y1 = 31;
        const int32_t drive = core::KnobRaw(ParamId::kSatDrive, store_.Get(ParamId::kSatDrive), m.knob[core::kK7]);
        const float   db    = core::ToPhysical(ParamId::kSatDrive, drive);
        const auto    type  = static_cast<dsp::SatType>(store_.Get(ParamId::kSatType));
        c.HLine(x0, x1, (y0 + y1) / 2, 3);
        c.VLine((x0 + x1) / 2, y0, y1, 3);
        int px = 0, py = 0;
        for(int x = x0; x <= x1; ++x)
        {
            const float v = static_cast<float>(x - x0) / static_cast<float>(x1 - x0) * 2.0f - 1.0f;
            float       o = dsp::sat::StaticCurve(type, v, db);
            o             = o < -1.0f ? -1.0f : o > 1.0f ? 1.0f : o;
            const int y   = static_cast<int>(std::lround((y0 + y1) / 2.0f - o * static_cast<float>(y1 - y0) / 2.0f));
            if(x > x0)
                c.Line(px, py, x, y);
            px = x;
            py = y;
        }
    }

    // LIMIT: gain reduction over the last ~5 s, newest at the right, hanging from the
    // top: 0-12 dB over 20 rows, as the COMP bars.
    void DrawLimitPanel(Canvas& c) const
    {
        for(int i = 0; i < kLimHist; ++i)
        {
            float     gr = lim_hist_[(lim_head_ + 1 + i) % kLimHist];
            gr           = gr < 0.0f ? 0.0f : gr > 12.0f ? 12.0f : gr;
            const int n  = static_cast<int>(std::lround(gr / 12.0f * 19.0f));
            c.VLine(80 + i, 12, 12 + n);
        }
    }
    // Every frame, on every page: LIMIT's history goes on while the page isn't shown.
    // Each column holds the most GR of its kLimColMs.
    void TrackLimiter(const core::Meters& m, uint32_t now)
    {
        // A fixed cadence (frames of 33 ms don't divide 104), with a restart after a stall
        if(static_cast<int32_t>(now - lim_col_start_) >= static_cast<int32_t>(kLimHist * kLimColMs))
            lim_col_start_ = now - kLimColMs;
        while(static_cast<int32_t>(now - lim_col_start_) >= static_cast<int32_t>(kLimColMs))
        {
            lim_head_            = (lim_head_ + 1) % kLimHist;
            lim_hist_[lim_head_] = 0.0f;
            lim_col_start_ += kLimColMs;
        }
        lim_hist_[lim_head_] = std::fmax(lim_hist_[lim_head_], m.limiter_gr_hold);
    }

    // DEBUG (ARCHITECTURE.md, Diagnostics): each engine stage's share of the block time, now
    // and peak (DWT cycles; hold right clears the peaks), the callback's whole share, the
    // scope's, a frame's draw-and-send time and the overload level.
    //   DBG CPU 41% PK 65%  SC1.4%
    //   IN  0.4/ 0.6  GLT 0.3/ 3.1
    //   EQ  3.1/ 4.0  CMP21.0/25.2
    //   SAT 9.0/10.1  LIM 6.1/ 7.0
    //   FRM4.8MS OV0
    void DrawDebug(Canvas& c, const core::Meters& m) const
    {
        char line[40], v[16], *p;
        auto pct = [&](float share, int dp) {
            p    = fmt::Fixed(v, fmt::Round(share * (dp ? 1000.0f : 100.0f)), dp, false);
            p[0] = '\0';
            return v;
        };
        line[0] = '\0';
        Join(line, sizeof(line), "DBG CPU ", pct(m.cpu, 0), "% PK ");
        std::strncat(line, pct(m.cpu_peak, 0), sizeof(line) - std::strlen(line) - 1);
        std::strncat(line, "%  SC", sizeof(line) - std::strlen(line) - 1);
        std::strncat(line, pct(scope_.cpu, 1), sizeof(line) - std::strlen(line) - 1);
        std::strncat(line, "%", sizeof(line) - std::strlen(line) - 1);
        c.Text(0, 0, line, kFont4x6);
        c.HLine(0, 127, 6);
        static constexpr const char* kTag[kNumEngineStages] = {"IN ", "GLT", "EQ ", "CMP", "SAT", "LIM"};
        for(int st = 0; st < kNumEngineStages; ++st)
        {
            char now_s[8], pk_s[8];
            std::strcpy(now_s, pct(m.stage_cpu[st], 1));
            std::strcpy(pk_s, pct(m.stage_peak[st], 1));
            Join(line, sizeof(line), kTag[st], "", "");
            for(size_t k = std::strlen(now_s); k < 4; ++k)
                std::strncat(line, " ", sizeof(line) - std::strlen(line) - 1);
            std::strncat(line, now_s, sizeof(line) - std::strlen(line) - 1);
            std::strncat(line, "/", sizeof(line) - std::strlen(line) - 1);
            for(size_t k = std::strlen(pk_s); k < 4; ++k)
                std::strncat(line, " ", sizeof(line) - std::strlen(line) - 1);
            std::strncat(line, pk_s, sizeof(line) - std::strlen(line) - 1);
            c.Text(st % 2 == 0 ? 0 : 64, 8 + 6 * (st / 2), line, kFont4x6);
        }
        p    = fmt::Fixed(std::strcpy(v, "FRM") + 3, fmt::Round(static_cast<float>(frame_us_) * 0.01f), 1, false);
        std::strcpy(p, "MS OV");
        p    = v + std::strlen(v);
        p[0] = static_cast<char>('0' + (overload_ < 0 ? 0 : overload_ > 9 ? 9 : overload_));
        p[1] = '\0';
        c.Text(0, 26, v, kFont4x6);
    }

    void DrawCpuPanel(Canvas& c, const core::Meters& m) const
    {
        char v[16], *p;
        c.Text(82, 12, "CPU", kFont4x6);
        // the spectrum scope's own share (main loop, DWT), beside the callback's
        p = fmt::Fixed(std::strcpy(v, "SC") + 2, fmt::Round(scope_.cpu * 1000.0f), 1, false);
        p[0] = '%';
        p[1] = '\0';
        c.Text(127 - Canvas::Width(v, kFont4x6), 12, v, kFont4x6);
        p    = fmt::Fixed(v, fmt::Round(m.cpu * 100.0f), 0, false);
        p[0] = '%';
        p[1] = '\0';
        c.Text(82, 19, v, kFont7x10);
        p = fmt::Fixed(v, fmt::Round(m.cpu_peak * 100.0f), 0, false);
        std::strcpy(p, "% PK");
        c.Text(82, 26 + 0, v, kFont4x6);
    }

    // The loaded preset's label for HOME: factory name, or U1-U16; * once edited.
    void PresetLabel(char* out, int cap) const
    {
        const int32_t slot = store_.Get(ParamId::kUiPreset);
        out[0]             = '\0';
        if(slot <= 0)
            return;
        const char* name = slot <= core::kFactoryPresets ? core::kFactory[slot - 1].name
                                                         : core::Def(ParamId::kUiPreset).names[slot];
        Join(out, cap, name, "", store_.Get(ParamId::kUiEdited) ? "*" : "");
    }

    // HOME's top row: the tempo, the loaded preset, the beat pips.
    void DrawTopRow(Canvas& c) const
    {
        char t[16];
        TempoText(t);
        c.Text(0, 0, t, kFont6x8);
        c.Text(31, 1, TempoLabel(), kFont4x6);
        char label[12];
        PresetLabel(label, sizeof(label));
        c.Text(76, 1, label, kFont4x6, true, layout::kNameRight);
        c.Text(48, 0, core::names::kGrid[store_.Get(ParamId::kGlitchGrid)], kFont6x8, true, 75); // the glitch's GRID
        BeatPips(c, PipState(), PipBeat(), PipBeats());
    }

    void DrawHome(Canvas& c, const core::Meters& m, uint32_t now) const
    {
        DrawTopRow(c);

        static const char* const kRows[] = {"LO", "MD", "HI", "LM"};
        for(int i = 0; i < 4; ++i)
        {
            const int y  = 8 + i * 6;
            float     gr = i < 3 ? m.band_gr_db[i] : m.limiter_gr_db;
            gr           = gr < 0.0f ? 0.0f : gr > 12.0f ? 12.0f : gr;
            c.Text(0, y, kRows[i], kFont4x6);
            const int n = static_cast<int>(std::lround(gr / 12.0f * 48.0f));
            if(n > 0)
                c.Rect(10, y + 1, 10 + n, y + 3, true);
            c.Set(58, y + 2);
            char v[kValueChars];
            fmt::Fixed(v, fmt::Round(gr * 10.0f), 1, false);
            c.Text(62, y, v, kFont4x6, true, 78);
        }
        // IN (after TRIM, x 79-83) and OUT (x 86-90), L and R, 2 px each: -36..0 dBFS over
        // 22 px. A clip (IN: at the converter; OUT: at the jack) fills the pair to the tick
        // and holds 1 s.
        const bool in_clip  = static_cast<int32_t>(in_clip_until_ - now) > 0;
        const bool out_clip = static_cast<int32_t>(out_clip_until_ - now) > 0;
        for(int ch = 0; ch < 2; ++ch)
        {
            MeterColumn(c, 79 + ch * 3, m.trim_peak[ch], in_clip);
            MeterColumn(c, 86 + ch * 3, m.out_peak[ch], out_clip);
        }
        c.HLine(78, 90, 9, 2);
        DrawStatusBox(c, 92, 8, false);
    }

    // A 2 px level column at x, bottom at row 31.
    static void MeterColumn(Canvas& c, int x, float pk, bool clip)
    {
        int n = 0;
        if(clip)
            n = 22;
        else if(pk > 0.0f)
        {
            const float db = 20.0f * std::log10(pk);
            n              = db <= -36.0f ? 0 : static_cast<int>(std::lround((db + 36.0f) / 36.0f * 21.0f));
            n              = n > 21 ? 21 : n;
        }
        if(n > 0)
            c.Rect(x, 32 - n, x + 1, 31, true);
    }

    // ---- SCOPE (UX.md, SCOPE) ----

    static constexpr int kScopeY0 = 7, kScopeY1 = 31, kMiniY0 = 16;

    // The trace's level at column col with SCOPE's TILT about 1 kHz.
    float Tilted(float db, int col) const { return db + store_.Physical(ParamId::kScopeTilt) * oct_[col]; }
    // A reference slot's level at col (untilted, as the analyser's).
    // With NORMALISE on, level-matched to the live trace over 100 Hz-5 kHz (SCOPE.md).
    float RefDb(int slot, int col) const
    {
        return core::RefDb(scope_, slot, col) + (store_.Get(ParamId::kScopeNorm) ? norm_[slot] : 0.0f);
    }
    // dB to a row: 0 dB at y0, -range at y1.
    static int LevelRow(float db, float range, int y0, int y1)
    {
        const int y = y0 + static_cast<int>(std::lround(-db / range * static_cast<float>(y1 - y0)));
        return y < y0 ? y0 : y > y1 ? y1 : y;
    }
    bool HasRef() const { return scope_.ref_valid[store_.Get(ParamId::kScopeSlot)]; }

    // The live trace minus the reference, averaged over each compressor band's columns:
    // `L+1.5 M-0.5 H-2.0`. Empty without a reference or a frame.
    void BandDiffs(char* out, int cap) const
    {
        out[0] = '\0';
        if(!HasRef() || scope_.frames == 0)
            return;
        const int slot = store_.Get(ParamId::kScopeSlot);
        float     diff[3];
        core::BandDiffs(scope_, slot, scope_.live, store_.Get(ParamId::kScopeNorm) ? norm_[slot] : 0.0f,
                        store_.Physical(ParamId::kXoverLo), store_.Physical(ParamId::kXoverHi), diff);
        static const char kTag[3] = {'L', 'M', 'H'};
        char*             p       = out;
        for(int b = 0; b < 3 && p + 8 < out + cap; ++b)
        {
            if(b)
                *p++ = ' ';
            *p++ = kTag[b];
            const int32_t v = fmt::Round(diff[b] * 10.0f);
            if(v == 0)
                *p++ = '+';
            p = fmt::Fixed(p, v, 1, true);
        }
    }

    // `IN`, `OUT L`, `IN SIDE`: the source and channel, unless OUT MONO.
    void SourceTag(char* out, int cap) const
    {
        const int32_t src = store_.Get(ParamId::kScopeSource), ch = store_.Get(ParamId::kScopeChannel);
        out[0]            = '\0';
        if(src == 0 && ch == 0)
            return;
        Join(out, cap, core::names::kScopeSrc[src], ch ? core::names::kScopeChan[ch] : "", "");
    }

    // The live (or, on AVG, the average) trace: a solid line with a 1 px cleared halo.
    void TraceLine(Canvas& c, const float* tr, float range, int y0, int y1) const
    {
        int pts[kWidth];
        for(int col = 0; col < kWidth; ++col)
            pts[col] = LevelRow(Tilted(tr[col], col), range, y0, y1);
        for(int pass = 0; pass < 2; ++pass)
            for(int col = 0; col < kWidth; ++col)
            {
                int a = pts[col], b = col ? pts[col - 1] : pts[col];
                if(a > b)
                {
                    const int t = a;
                    a           = b;
                    b           = t;
                }
                if(pass == 0)
                {
                    for(int y = a - 1; y <= b + 1; ++y)
                        if(y >= y0 && y <= y1)
                            c.Set(col, y, false);
                }
                else
                    c.VLine(col, a, b);
            }
    }

    // The header (`R1 OVR  L+1.5 M-0.5 H-2.0`, the source at the right, FROZEN) or, for 2 s
    // after the right encoder moves, the edit line `>TILT 4.5DB/OCT  5/9` over a solid rule.
    void DrawScopeHeader(Canvas& c, uint32_t now) const
    {
        char line[40];
        if(Editing(now) && CurrentItem().action == Action::kCapture)
        {
            // `>CAPTURE AVG>R2  >>` (three turns), `ONE MORE` at the second
            const int32_t slot = store_.Get(ParamId::kScopeSlot), from = store_.Get(ParamId::kScopeFrom);
            char          what[16], idx[8];
            Join(what, sizeof(what), core::names::kScopeFrom[from], "", ">");
            std::strncat(what, core::names::kScopeSlot[slot], sizeof(what) - std::strlen(what) - 1);
            Join(line, sizeof(line), ">CAPTURE", what, "  ");
            std::strncat(line, confirm_ == 2 ? "ONE MORE" : ConfirmText(confirm_), sizeof(line) - std::strlen(line) - 1);
            c.Text(0, 0, line, kFont4x6);
            char* p = fmt::Fixed(idx, ItemIndex() + 1, 0, false);
            *p++    = '/';
            fmt::Fixed(p, count_[Index(Page::kScope)], 0, false);
            c.Text(kWidth - Canvas::Width(idx, kFont4x6), 0, idx, kFont4x6);
            c.HLine(0, kWidth - 1, 6);
            return;
        }
        if(Editing(now))
        {
            const Item    it = CurrentItem();
            const int32_t raw = store_.Get(it.id);
            char          v[kValueChars], idx[8];
            Join(line, sizeof(line), ">", "", core::Def(it.id).name);
            const int x = c.Text(0, 0, line, kFont4x6) + 4; // the value one space after the name
            FormatValue(it.id, raw, v);
            Join(line, sizeof(line), v, "", UnitText(it.id, raw, false));
            c.Text(x, 0, line, kFont4x6);
            char* p = fmt::Fixed(idx, ItemIndex() + 1, 0, false);
            *p++    = '/';
            fmt::Fixed(p, count_[Index(Page::kScope)], 0, false);
            c.Text(kWidth - Canvas::Width(idx, kFont4x6), 0, idx, kFont4x6);
            c.HLine(0, kWidth - 1, 6);
            return;
        }
        static const char* const kView[] = {"OVR", "DIFF", "AVG"};
        char                     diffs[24];
        BandDiffs(diffs, sizeof(diffs));
        Join(line, sizeof(line), core::names::kScopeSlot[store_.Get(ParamId::kScopeSlot)],
             kView[store_.Get(ParamId::kScopeView)], *diffs ? "  " : "");
        std::strncat(line, diffs, sizeof(line) - std::strlen(line) - 1);
        c.Text(0, 0, line, kFont4x6);
        if(frozen_)
            c.InvText(kWidth - Canvas::Width("FROZEN", kFont4x6) - 2, 0, "FROZEN", kFont4x6);
        else
        {
            SourceTag(line, sizeof(line));
            c.Text(kWidth - Canvas::Width(line, kFont4x6), 0, line, kFont4x6);
        }
    }

    // SCOPE: 20 Hz-20 kHz over 128 columns, 0 dB at the top, -RANGE at the bottom.
    // OVERLAY: the reference a 50% dither area, the live trace over it. DIFF: live minus
    // the reference about a dotted centre line, +-RANGE/4. AVG: OVERLAY with the average.
    // The crossovers tick the top.
    void DrawScope(Canvas& c, uint32_t now) const
    {
        const int32_t view  = store_.Get(ParamId::kScopeView);
        const int32_t slot  = store_.Get(ParamId::kScopeSlot);
        const float   range = store_.Physical(ParamId::kScopeRange);
        const bool    ref = HasRef(), trace = scope_.frames > 0;
        if(view == 1)
        {
            const int mid = (kScopeY0 + kScopeY1) / 2, half = (kScopeY1 - kScopeY0) / 2;
            c.HLine(0, kWidth - 1, mid, 2);
            if(ref && trace)
                for(int col = 0; col < kWidth; ++col)
                {
                    float d = (scope_.live[col] - RefDb(slot, col)) / (range * 0.25f);
                    d       = d < -1.0f ? -1.0f : d > 1.0f ? 1.0f : d;
                    const int n = static_cast<int>(std::lround(d * static_cast<float>(half)));
                    c.VLine(col, n > 0 ? mid - n : mid, n > 0 ? mid : mid - n);
                }
        }
        else
        {
            if(ref)
                for(int col = 0; col < kWidth; ++col)
                    for(int y = LevelRow(Tilted(RefDb(slot, col), col), range, kScopeY0, kScopeY1); y <= kScopeY1;
                        ++y)
                        if((col + y) % 2 == 0)
                            c.Set(col, y);
            if(trace)
                TraceLine(c, view == 2 ? scope_.avg : scope_.live, range, kScopeY0, kScopeY1);
        }
        if(!ref && view == 1)
        {
            char line[16];
            Join(line, sizeof(line), core::names::kScopeSlot[slot], "EMPTY", "");
            const int w = Canvas::Width(line, kFont4x6);
            c.Rect(62 - w / 2, 14, 66 + w / 2, 22, true, false);
            c.Text(64 - w / 2, 16, line, kFont4x6);
        }
        for(const ParamId xo : {ParamId::kXoverLo, ParamId::kXoverHi})
            c.VLine(HzColumn(store_.Physical(xo)), kScopeY0, kScopeY0 + 1);
        DrawScopeHeader(c, now);
    }

    // HOME, SCOPE MINI: HOME's top row, the band differences (or the source), and the live
    // trace at half height, filled 50% under the line.
    void DrawHomeScope(Canvas& c) const
    {
        DrawTopRow(c);

        char line[40], tag[16];
        BandDiffs(line, sizeof(line));
        c.Text(0, 9, line, kFont4x6);
        if(frozen_)
            c.InvText(kWidth - Canvas::Width("FROZEN", kFont4x6) - 2, 8, "FROZEN", kFont4x6);
        else
        {
            SourceTag(tag, sizeof(tag));
            c.Text(kWidth - Canvas::Width(tag, kFont4x6), 9, tag, kFont4x6);
        }
        if(scope_.frames == 0)
            return;
        const float range = store_.Physical(ParamId::kScopeRange);
        for(int col = 0; col < kWidth; ++col)
            for(int y = LevelRow(Tilted(scope_.live[col], col), range, kMiniY0, kScopeY1) + 1; y <= kScopeY1; ++y)
                if((col + y) % 2 == 0)
                    c.Set(col, y);
        TraceLine(c, scope_.live, range, kMiniY0, kScopeY1);
    }

    void DrawHomeBig(Canvas& c) const
    {
        // the whole BPM big, ending before x 34; the tenth small beside it
        const int32_t tenths = fmt::Round(clock_.bpm * 10.0f);
        char          whole[8], tenth[4];
        fmt::Fixed(whole, tenths / 10, 0, false);
        tenth[0] = '.';
        tenth[1] = static_cast<char>('0' + tenths % 10);
        tenth[2] = '\0';
        c.Text(33 - Canvas::Width(whole, kFont11x18), 0, whole, kFont11x18);
        c.Text(34, 2, tenth, kFont6x8);
        c.Text(34, 11, TempoLabel(), kFont4x6);
        c.Text(0, 21, core::names::kGrid[store_.Get(ParamId::kGlitchGrid)], kFont7x10, true, 58);
        BeatPips(c, PipState(), PipBeat(), PipBeats());
        DrawStatusBox(c, 60, 8, true);
    }

    // The right box: BYP when bypassed; a glitch playing, filled with its type and repeat
    // count (`ROLL` / `x3`); a FREEZE press waiting for QUANTISE's line, outlined with the
    // type, WAIT and a bar filling to the line (G11); else outlined with `--`.
    void DrawStatusBox(Canvas& c, int x0, int y0, bool big) const
    {
        if(store_.Get(ParamId::kBypass))
        {
            c.Rect(x0, y0, 127, 31, true);
            if(big)
                c.Text(x0 + 3, y0 + 2, "BYP", kFont11x18, false);
            else
                c.Text(x0 + 6, y0 + 7, "BYP", kFont6x8, false);
            return;
        }
        if(glitch_.playing)
        {
            const char* t = core::names::kGlitchType[glitch_.type % dsp::glitch::kNumTypes];
            char        n[8] = "x";
            *fmt::Digits(n + 1, glitch_.repeat) = '\0';
            c.Rect(x0, y0, 127, 31, true);
            if(big)
            {
                // the count small in the bottom corner, the type as big as fits beside it
                const int   w = Canvas::Width(n, kFont6x8);
                const Font& f = Canvas::Width(t, kFont11x18) <= 125 - w - x0 - 5 ? kFont11x18 : kFont7x10;
                c.Text(x0 + 3, y0 + 2, t, f, false);
                c.Text(125 - w, 23, n, kFont6x8, false);
            }
            else
            {
                const Font& f = Canvas::Width(t, kFont6x8) <= 127 - x0 - 2 ? kFont6x8 : kFont4x6;
                c.Text(x0 + 2, y0 + 2, t, f, false);
                c.Text(x0 + 4, y0 + 12, n, kFont7x10, false);
            }
            return;
        }
        c.Rect(x0, y0, 127, 31);
        if(glitch_.waiting)
        {
            const int32_t t  = store_.Get(ParamId::kGlitchType);
            const char*   tn = core::names::kGlitchType[t];
            const Font&   f  = Canvas::Width(tn, kFont6x8) <= 127 - x0 - 5 ? kFont6x8 : kFont4x6;
            c.Text(x0 + 5, y0 + 3, tn, f);
            c.Text(x0 + 5, y0 + 12, "WAIT", kFont4x6);
            c.Rect(x0 + 3, 27, 124, 29);
            const int fill = static_cast<int>(std::lround(glitch_.wait * static_cast<float>(124 - x0 - 5)));
            if(fill > 0)
                c.Rect(x0 + 4, 28, x0 + 4 + fill - 1, 28, true);
            return;
        }
        c.Text((x0 + 127) / 2 - 5, y0 + 8, "--", kFont6x8);
    }

    // GLITCH (M6): the panel shows what the item does. GRID: a bar with the grid's lines;
    // LENGTH: how many repeats a glitch holds; QUANTISE: where a press waits until (live
    // while one waits); otherwise the repeat shape of the type (the BASE plus K3, or the
    // one playing, with its repeat count).
    void DrawGlitchPanel(Canvas& c, const core::Meters& m) const
    {
        const Item    it   = CurrentItem();
        const ParamId id   = it.action == Action::kParam ? it.id : ParamId::kCount;
        const int     bar  = store_.Get(ParamId::kBarLen);
        const double  grid = core::GridBeats(store_.Get(ParamId::kGlitchGrid), bar);
        const char*   gname = core::names::kGrid[store_.Get(ParamId::kGlitchGrid)];
        if(id == ParamId::kGlitchGrid)
        {
            // four beats, 12 px each: a beat's line tall, the grid's lines short
            const int per = grid < 1.0 ? static_cast<int>(std::lround(1.0 / grid)) : 1;
            const int every = grid > 1.0 ? static_cast<int>(std::lround(grid)) : 1;
            for(int b = 0; b < 4; ++b)
            {
                const int x0 = 81 + b * 12;
                c.VLine(x0, b % every == 0 ? 12 : 27, 31);
                for(int k = 1; k < per; ++k)
                    c.VLine(x0 + static_cast<int>(std::lround(12.0 * k / per)), 27, 31);
            }
            c.VLine(127, 12, 31);
            return;
        }
        if(id == ParamId::kGlitchLength)
        {
            const double L = core::LengthBeats(store_.Get(ParamId::kGlitchLength), bar);
            const long   n = std::lround(L / grid);
            char         t[24], num[8];
            *fmt::Digits(num, static_cast<uint32_t>(n < 1 ? 1 : n > 999 ? 999 : n)) = '\0';
            Join(t, sizeof(t), num, "X", "");
            std::strncat(t, " ", sizeof(t) - std::strlen(t) - 1);
            std::strncat(t, gname, sizeof(t) - std::strlen(t) - 1);
            c.Text(82, 12, t, kFont4x6, true, kWidth);
            c.HLine(81, 126, 19, 2);
            if(n >= 1 && n <= 8)
            {
                const int cell = 44 / static_cast<int>(n);
                for(int k = 0; k < n; ++k)
                    c.Rect(82 + k * cell, 21, 82 + k * cell + cell - 2, 31, true);
            }
            else if(n > 8)
                for(int k = 0; k < n && k < 44; ++k) // one line a repeat, as many as fit
                    c.VLine(82 + static_cast<int>(static_cast<long>(k) * 44 / (n < 44 ? n : 44)), 21, 31);
            return;
        }
        if(id == ParamId::kGlitchQuantise)
        {
            const int32_t q = store_.Get(ParamId::kGlitchQuantise);
            if(q == 0)
            {
                c.Text(82, 12, "STARTS ON", kFont4x6);
                c.Text(82, 19, "THE PRESS", kFont4x6);
                return;
            }
            char t[16];
            Join(t, sizeof(t), "NEXT", q == 1 ? gname : q == 2 ? "BEAT" : "BAR", "");
            c.Text(82, 12, "WAIT FOR", kFont4x6);
            c.Text(82, 19, t, kFont4x6);
            c.VLine(82, 26, 31);
            c.HLine(82, 126, 31);
            c.VLine(126, 26, 31);
            const int to = glitch_.waiting ? 82 + static_cast<int>(std::lround(glitch_.wait * 44.0f)) : 100;
            for(int x = 82; x <= to; ++x)
                c.VLine(x, 28, 30);
            return;
        }
        int32_t type = glitch_.playing ? glitch_.type % dsp::glitch::kNumTypes
                                       : core::SlotRaw(core::kKnobSlots[core::kK1], store_.Get(ParamId::kGlitchType), m.knob[core::kK1]);
        type = type % dsp::glitch::kNumTypes; // RANDOM shows REPEAT's shape until a press draws one
        GlitchShape(c, type, store_.Physical(ParamId::kGlitchDecay), gname);
        if(glitch_.playing)
        {
            char n[8] = "x";
            *fmt::Digits(n + 1, glitch_.repeat) = '\0';
            const int w = Canvas::Width(n, kFont4x6);
            c.Rect(126 - w, 11, 127, 17, true, false);
            c.Text(127 - w, 12, n, kFont4x6);
        }
    }

    // Each type's repeat shape (docs/plans/M6.md, The ten types; tools/ux_mock.py draws the same).
    static void GlitchShape(Canvas& c, int type, float decay, const char* grid)
    {
        constexpr double kPi = 3.14159265358979323846;
        auto rnd = [](double v) { return static_cast<int>(std::lround(v)); };
        // a wave from x0 to x1 about y_mid, joined by lines (STOP and START)
        auto wave = [&](bool stop) {
            int px = -1, py = 0;
            for(int x = 81; x <= 126; ++x)
            {
                const double u   = stop ? (x - 81) / 46.0 : (126 - x) / 46.0;
                const double amp = 9.0 * (1.0 - u * u * u);
                const double ph  = 2.2 * std::sqrt(stop ? static_cast<double>(x - 81) : static_cast<double>(126 - x)) * 1.6;
                const int    y   = rnd(21.0 - amp * std::sin(ph));
                if(px >= 0)
                    c.Line(px, py, x, y);
                px = x;
                py = y;
            }
        };
        switch(static_cast<dsp::glitch::Type>(type))
        {
            case dsp::glitch::Type::kRepeat:
            {
                // three repeats, each DECAY's 12 dB a repeat under the last
                const double g = std::exp2(-2.0 * static_cast<double>(decay));
                double       h = 19.0;
                for(int i = 0, x = 81; i < 3; ++i, x += 16)
                {
                    const int hi = rnd(h);
                    if(hi > 0)
                        c.Rect(x, 31 - hi, x + 13, 31, true);
                    h = static_cast<double>(hi) * g;
                }
                break;
            }
            case dsp::glitch::Type::kRoll:
                for(int x = 81, w = 16, h = 20; x < 127 && w >= 1;)
                {
                    c.Rect(x, 31 - h, x + w - 2 < 126 ? x + w - 2 : 126, 31, true);
                    x += w;
                    w = w / 2 > 1 ? w / 2 : 1;
                    h = static_cast<int>(h * 0.8) > 3 ? static_cast<int>(h * 0.8) : 3;
                }
                break;
            case dsp::glitch::Type::kReverse:
                for(int i = 0; i < 3; ++i)
                {
                    const int x0 = 81 + i * 16;
                    for(int k = 0; k < 14; ++k)
                    {
                        const int top = 12 + rnd(k / 13.0 * 19.0);
                        if(k % 2 == 0)
                            c.VLine(x0 + k, top, 31);
                        else
                            c.Set(x0 + k, top);
                    }
                    c.VLine(x0, 12, 31);
                }
                break;
            case dsp::glitch::Type::kStop:
            case dsp::glitch::Type::kStart:
                c.HLine(81, 126, 21, 3);
                wave(static_cast<dsp::glitch::Type>(type) == dsp::glitch::Type::kStop);
                break;
            case dsp::glitch::Type::kPitch:
                for(int i = 0; i < 3; ++i)
                {
                    const int x0 = 81 + i * 16, h = 19 - i * 3, step = 2 + i;
                    for(int x = x0; x < x0 + 14; x += step)
                        c.VLine(x, 31 - h, 31);
                    c.HLine(x0, x0 + 13, 31 - h);
                }
                break;
            case dsp::glitch::Type::kSkip:
            {
                const char* seq = "123234";
                for(int i = 0; i < 6; ++i)
                {
                    const char ch[2] = {seq[i], '\0'};
                    c.Text(82 + i * 8, 13, ch, kFont4x6);
                }
                c.HLine(91, 102, 22);
                c.VLine(102, 20, 22);
                c.Line(91, 22, 93, 20);
                c.Line(91, 22, 93, 24);
                char t[16];
                Join(t, sizeof(t), "BACK", grid, "");
                c.Text(82, 26, t, kFont4x6, true, kWidth);
                break;
            }
            case dsp::glitch::Type::kGrain:
            {
                static constexpr int kH[] = {7, 11, 9, 13, 10, 12, 8, 11, 9};
                for(int i = 0; i < 9; ++i)
                    for(int k = 0; k < 9; ++k)
                        c.Set(81 + i * 5 + k, 31 - rnd(kH[i] * std::sin(kPi * k / 8.0)));
                c.HLine(81, 126, 31);
                break;
            }
            case dsp::glitch::Type::kChop:
            {
                static constexpr int kW[] = {4, 2, 4, 6, 2, 2, 8, 4, 4, 2, 6};
                for(int i = 0, x = 81; i < 11; x += kW[i], ++i)
                    if(i % 2 == 0)
                        c.Rect(x, 13, x + kW[i] - 1 < 126 ? x + kW[i] - 1 : 126, 31, true);
                c.HLine(81, 126, 31);
                break;
            }
            case dsp::glitch::Type::kCrush:
            {
                int py = -1;
                for(int x = 81; x <= 126; ++x)
                {
                    const double v = std::sin((x - 81) / 46.0 * 2.0 * kPi * 1.5);
                    const double q = static_cast<double>(rnd(v * 3.0)) / 3.0;
                    const int    y = rnd(21.0 - 9.0 * q);
                    if(py >= 0 && py != y)
                        c.VLine(x, py < y ? py : y, py < y ? y : py);
                    c.Set(x, y);
                    py = y;
                }
                break;
            }
        }
    }

    core::ClockView  clock_;        // the clock, as the meters last brought it
    core::GlitchView glitch_;       // the glitch, likewise
    uint8_t         pip_beat_ = 0; // the beat the pips show (held in HOLD)
    core::ParamStore& store_;
    UiHost&           host_;
    Item              items_[core::kNumPages][kMaxItems];
    int               count_[core::kNumPages] = {};
    int               item_[core::kNumPages]  = {};
    int               band_                   = 1;
    int               confirm_                = 0;
    char              notice_[24]             = {};
    uint32_t          notice_until_           = 0;
    static constexpr int kSlots = core::kFactoryPresets + 16; // F1-F8, U1-U16
    int               slot_                   = 1;              // PRESETS: the selected slot
    uint32_t          last_in_clips_          = 0;
    uint32_t          last_out_clips_         = 0;
    uint32_t          in_clip_until_          = 0;
    uint32_t          out_clip_until_         = 0;
    KnobWatch<core::Meters::kKnobs> watch_;
    core::ParamSet    plot_set_;
    static constexpr int      kLimHist  = 48;  // columns x 80-127
    static constexpr uint32_t kLimColMs = 104; // 48 columns: 5 s
    float             lim_hist_[kLimHist] = {};
    uint32_t          last_input_         = 0;
    uint32_t          frame_us_           = 0;
    float             norm_[core::ScopeData::kSlots] = {};
    int               overload_           = 0;
    int               lim_head_           = 0;
    uint32_t          lim_col_start_      = 0;
    int               touch_knob_             = 0;
    uint32_t          touch_until_            = 0;
    uint32_t          nav_until_              = 0;
    core::ScopeData   scope_;
    float             oct_[kWidth] = {}; // octaves from 1 kHz, per column
    bool              frozen_      = false;
    uint32_t          edit_until_  = 0;
};

} // namespace pollen::ui
