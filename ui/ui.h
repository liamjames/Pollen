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
#include "core/match.h"
#include "core/meters.h"
#include "core/midi.h"
#include "core/params.h"
#include "core/presets.h"
#include "core/scope.h"
#include "ui/canvas.h"
#include "ui/format.h"
#include "ui/input.h"
#include "ui/saver.h"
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
    // Loads what TAKE says (kTakeAll: the sound and its target; kTakeSound: the sound, the
    // target kept; kTakeTarget: the target, the sound kept); the sound as one Command.
    // False if a user slot is empty or the queue is full.
    static constexpr int kTakeAll = 0, kTakeSound = 1, kTakeTarget = 2;
    virtual bool LoadPreset(int slot, int take) = 0;
    // The preset in `slot` carries a target (TAKE TARGET needs one).
    virtual bool PresetHasTarget(int slot) const { return slot < 0; }
    // Saves the current sound into user slot `slot` (9-24); false if the write failed.
    virtual bool SavePreset(int slot) = 0;
    // User slot `slot` (9-24): in use, and the factory preset it started from (1-8, 0 INIT).
    virtual bool UserSlot(int slot, int& origin) const = 0;
    // DEBUG: clears the CPU peaks (the callback's and each stage's) at the next block.
    virtual void ResetCpuPeaks() {}
    // MATCH -> TARGET: built-in reference target `ref` (core/ref_targets.h) becomes the
    // target, keeping the preset's gain reduction for COMP; -1 none. False if it can't.
    virtual bool ChooseTarget(int ref) { return ref < -1; }
    // MIDI -> LEARN: (channel 0-15, cc) drives `id` from now on; false if the map is full.
    virtual bool LearnCc(int channel, int cc, ParamId id) { return channel < 0 && cc < 0 && id == ParamId::kCount; }
    virtual void ClearLearnt() {}
    virtual int  LearntCount() const { return 0; }
    // LEARN has its parameter and waits for a CC: until it's off again, CCs move nothing.
    virtual void LearnWaiting(bool) {}

  protected:
    ~UiHost() = default;
};

enum class Action : uint8_t
{
    kParam,
    kBand,
    kInitAll,
    kVersion,
    kSlot, // PRESETS: browse F1-F8, U1-U16
    kLoad, // PRESETS: three turns
    kSave, // PRESETS: three turns, user slots only
    kTarget,   // MATCH: the target in use; a turn picks a built-in reference target (or NONE)
    kMatch,    // MATCH: three turns set the BASEs onto the targets; one back within 10 s undoes
    kTakeWhat, // PRESETS: what LOAD takes, ALL / SOUND / TARGET
    kOut,      // CV: which out (1-6) SOURCE, POLARITY and OFFSET show
    kLearn,      // MIDI: LEARN, off by itself once a CC is learnt
    kClearLearn, // MIDI: three turns forget every learnt CC
};

struct Item
{
    Action  action = Action::kParam;
    ParamId id     = ParamId::kCount;
};

// The ring (TARGETS.md, The ring): MATCH (Page::kScope) and TONE (Page::kEq) renamed,
// PRESETS after the sound pages, the rig's pages last. GLITCH is gone: the glitch is all
// on the knobs.
inline constexpr Page kRing[] = {Page::kHome,  Page::kScope,   Page::kClock, Page::kEq,     Page::kComp,
                                 Page::kSat,   Page::kLimit,   Page::kPresets, Page::kCv,   Page::kMidi,
                                 Page::kKnobs, Page::kSystem,  Page::kDebug};
constexpr int kRingSize = static_cast<int>(sizeof(kRing) / sizeof(kRing[0]));

// The header's tag.
inline const char* PageTag(Page p)
{
    switch(p)
    {
        case Page::kScope: return "MAT";
        case Page::kClock: return "CLK";
        case Page::kEq: return "TONE";
        case Page::kComp: return "CMP";
        case Page::kSat: return "SAT";
        case Page::kLimit: return "LIM";
        case Page::kCv: return "CV";
        case Page::kMidi: return "MID";
        case Page::kKnobs: return "KNB";
        case Page::kPresets: return "PRE";
        case Page::kSystem: return "SYS";
        case Page::kDebug: return "DBG";
        default: break;
    }
    return "";
}
// The tab strip's three letters.
inline const char* TabTag(Page p)
{
    switch(p)
    {
        case Page::kHome: return "HOM";
        case Page::kScope: return "MAT";
        case Page::kEq: return "TON";
        default: break;
    }
    return PageTag(p);
}

// The block a page switches: its first item, ON (TARGETS.md: the left click is SHIFT now).
inline bool BlockParam(Page p, ParamId& id)
{
    switch(p)
    {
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
// Encoder acceleration (plan U11): on numbers with more than kAccelSpan steps, a detent
    // within kFastMs of the last one the same way moves 4 steps, within kFastestMs 10. The
    // first detent, and any slow one, always moves one.
    static constexpr int      kAccelSpan = 100;
    static constexpr uint32_t kFastMs = 30, kFastestMs = 15;
    static constexpr uint32_t kNavMs     = 1500; // the page tab strip, after the last left turn

    Ui(core::ParamStore& store, UiHost& host) : store_(store), host_(host)
    {
        BuildItems();
        for(int col = 0; col < kWidth; ++col)
            oct_[col] = static_cast<float>(std::log2(ColumnHz(col) / 1000.0));
    }

    // The analyser's latest frame (the main loop, after each one): TONE's spectrum and
    // target, SYSTEM's CPU figure.
    void Scope(const core::ScopeData& d)
    {
        std::memcpy(scope_.live, d.live, sizeof(scope_.live));
        std::memcpy(scope_.avg, d.avg, sizeof(scope_.avg));
        scope_.frames = d.frames;
        std::memcpy(scope_.ref, d.ref, sizeof(scope_.ref));
        std::memcpy(scope_.ref_level, d.ref_level, sizeof(scope_.ref_level));
        std::memcpy(scope_.ref_valid, d.ref_valid, sizeof(scope_.ref_valid));
        for(int s = 0; s < core::ScopeData::kSlots; ++s) // NORMALISE: each slot at the live level
            norm_[s] = scope_.ref_valid[s] && scope_.frames > 0 ? core::NormOffset(scope_, s, scope_.live) : 0.0f;
        scope_.cpu = d.cpu;
    }
    const core::ScopeData& ScopeShown() const { return scope_; }

    Page CurrentPage() const
    {
        const Page p = static_cast<Page>(store_.Get(ParamId::kUiPage));
        return Enabled(p) ? p : Page::kHome;
    }
    int  ItemIndex() const { return item_[Index(CurrentPage())]; }
    int  ItemCount(Page p) const { return count_[Index(p)]; }
    Item CurrentItem() const { return items_[Index(CurrentPage())][ItemIndex()]; }
    int  Band() const { return band_; }
    int  Out() const { return out_; }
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
        std::memcpy(knob_pos_, pos, sizeof(knob_pos_)); // for MATCH
        const int k = watch_.Update(now, pos);
        if(k < 0)
            return;
        saving_ = false; // a knob wakes the saver; it has moved the sound, so its touch view shows
        awake_  = now;
        const bool shifted = shift_ && core::kKnobSlots[k].shift != ParamId::kCount;
        LearnThis(shifted ? core::kKnobSlots[k].shift : core::kKnobSlots[k].id);
        switch(store_.Get(ParamId::kKnobPop))
        {
            case 0: // TOUCH
                touch_knob_  = k;
                touch_shift_ = shifted;
                touch_until_ = now + kTouchMs;
                nav_until_   = now;
                break;
            case 1: Reveal(shifted ? core::kKnobSlots[k].shift : core::kKnobSlots[k].id);
                break; // PAGE
            default: break;                                // OFF
        }
    }
    bool Touching(uint32_t now) const { return static_cast<int32_t>(touch_until_ - now) > 0; }
    // SHIFT (the left encoder held, core::ShiftLayer::Active), as often as the main loop runs:
    // the header shows it, a knob's touch view shows its shift parameter, a left turn goes HOME.
    void Shift(bool on) { shift_ = on; }
    bool Shifted() const { return shift_; }
    // The rolling targets (core::match::Rolling), from the main loop a few times a second:
    // the touch views' ticks, HOME's MATCH view, TONE's targets' curve.
    void Targets(const core::match::Targets& t) { targets_ = t; }
    const core::match::Targets& TargetsShown() const { return targets_; }

    // ---- MIDI (docs/plans/M7.md, U8-U10)

    // A channel message as it came in, from the main loop: the MIDI page's list, and the CC
    // LEARN waits for.
    void MidiMessage(const core::midi::Message& m, uint32_t now)
    {
        const bool again = midi_n_ > 0 && midi_log_[0].status == m.status
                           && (midi_log_[0].a == m.a || m.Type() >= core::midi::kProgram); // the same control: its line follows it
        if(!again)
        {
            for(int i = kMidiLines - 1; i > 0; --i)
                midi_log_[i] = midi_log_[i - 1];
            midi_n_ = midi_n_ < kMidiLines ? midi_n_ + 1 : kMidiLines;
        }
        midi_log_[0] = m;
        if(!learn_ || learn_id_ == ParamId::kCount || m.Type() != core::midi::kCc || m.a >= 120)
            return;
        char msg[40], *q = CcTag(msg, m); // CC23 CH1 > LOW
        q[0] = ' ';
        q[1] = '>';
        q[2] = ' ';
        LearnName(learn_id_, q + 3, static_cast<int>(sizeof(msg) - static_cast<size_t>(q + 3 - msg)));
        Notice(host_.LearnCc(m.Channel(), m.a, learn_id_) ? msg : "LEARN IS FULL (64)", now);
        StopLearning();
    }
    // A program change (0-127): F1-F8, then U1-U16, sound and target, at once.
    void Program(int pc, uint32_t now)
    {
        if(pc >= 0 && pc < kSlots)
            Load(pc + 1, UiHost::kTakeAll, now);
    }
    bool Learning() const { return learn_; }

    // MATCH's undo: for this long after a MATCH, one turn back puts the BASEs back.
    static constexpr uint32_t kUndoMs = 10000;
    // The page tab strip shows (UX.md, Navigation).
    bool Navigating(uint32_t now) const { return static_cast<int32_t>(nav_until_ - now) > 0; }

    void Input(const Event& e, uint32_t now)
    {
        if(waking_ || saving_) // the touch that woke the saver does nothing else
        {
            saving_ = false;
            awake_  = now;
            return;
        }
        awake_ = now;
        Refresh();
        touch_until_ = now; // the encoders work on the page: show it
        last_input_  = now;
        if(e.type != Ev::kClickLeft && e.type != Ev::kHoldLeft) // the left press is SHIFT: no change
            nav_until_ = e.type == Ev::kTurnLeft ? now + kNavMs : now;
        const Page p = CurrentPage();
        switch(e.type)
        {
            case Ev::kTurnLeft:
                if(learn_ && learn_id_ != ParamId::kCount) // before a setting is touched, the turn is the way to it
                {
                    StopLearning();
                    Notice("LEARN OFF", now);
                }
                GoTo(shift_ ? Page::kHome : Step(p, e.steps)); // SHIFT + turn: HOME
                break;
            case Ev::kHoldLeft:
            case Ev::kClickLeft: break; // SHIFT (core::ShiftLayer), nothing else
            case Ev::kTurnRight:
                if(p == Page::kDebug)
                    break; // nothing to edit
                if(p == Page::kHome)
                    store_.Step(ParamId::kUiHomeView, e.steps > 0 ? 1 : -1);
                else
                    Turn(e.steps, now);
                break;
            case Ev::kClickRight:
                if(p == Page::kDebug)
                    break;
                if(p != Page::kHome && count_[Index(p)] > 0)
                    SetItem(p, (ItemIndex() + 1) % count_[Index(p)]);
                break;
            case Ev::kHoldRight:
                if(p == Page::kDebug)
                {
                    host_.ResetCpuPeaks();
                    Notice("PEAKS RESET", now);
                }
                else if(p != Page::kHome)
                    ResetItem();
                break;
            case Ev::kBothHold: break; // bound to nothing (UPDATE was removed)
        }
    }

    // The screen saver (UX.md, Live-use details; ui/saver.h): after SAVER minutes with no
    // encoder or knob touched, a field of grass and daisies with petals on the wind, at a
    // third of BRIGHTNESS. Any encoder turn or press wakes it, and that touch does nothing
    // else: its events are dropped until both encoders have been let go and kWakeMs has
    // passed. A knob turned by hand wakes it too, and shows its touch view (the knob has
    // already moved the sound). Notices still show over it.
    static constexpr uint32_t kWakeMs = 400;
    // The encoders' raw state, every poll before its events go to Input().
    void Wake(bool down, bool turned, uint32_t now)
    {
        const bool active = down || turned;
        if(active)
        {
            if(saving_)
            {
                saving_ = false;
                waking_ = true;
                woke_   = now;
            }
            awake_ = now;
        }
        else if(waking_ && quiet_ && now - woke_ >= kWakeMs) // quiet for two polls: a release's click is dropped
            waking_ = false;
        quiet_ = !active;
    }
    bool Saving() const { return saving_; }
    // The BRIGHTNESS level the screen should have now: a third while the saver runs.
    int32_t Brightness() const
    {
        const int32_t b = store_.Get(ParamId::kBrightness);
        const int32_t d = (b + 1) / 3;
        return saving_ ? (d < 1 ? 1 : d) : b;
    }

    // Screen pacing (fix list F3): every frame's I2C traffic reaches the audio input, so the
    // screen is only sent as often as it needs to be. A page with a live spectrum (SCOPE,
    // the EQ plot, HOME's SCOPE view) keeps the scope's rate, as do the touch view and the
    // second after an encoder moves, and CLOCK (its pulses scroll); anything else idles at
    // 10 frames a second (the beat pips move at most a few times a second). Meters hold
    // their peaks (20 dB/s fall), so a peak between frames still shows.
    static constexpr uint32_t kHomeShiftMs = 5 * 60 * 1000; // HOME's pixel shift
    static constexpr uint32_t kFastFrameMs = 33, kIdleFrameMs = 100, kBusyMs = 1000;
    uint32_t FrameMs(uint32_t now) const
    {
        if(saving_)
            return saver::kFrameMs;
        const Page p    = CurrentPage();
        const bool live = p == Page::kEq || p == Page::kClock
                          || glitch_.playing || glitch_.waiting; // the box, the marker, WAIT's bar
        const bool busy = static_cast<int32_t>(now - last_input_) < static_cast<int32_t>(kBusyMs);
        return live || busy || Touching(now) || Navigating(now) ? kFastFrameMs : kIdleFrameMs;
    }

    // What has to run on every tick of the main loop, whether or not a frame is drawn.
    void Track(const core::Meters& m, uint32_t now)
    {
        TrackSaver(now);
        TrackLimiter(m, now);
        glitch_ = m.glitch;
        const bool stopped = clock_.state == static_cast<uint8_t>(core::ClockState::kLocked)
                             && m.clock.state == static_cast<uint8_t>(core::ClockState::kHold)
                             && m.clock.midi == clock_.midi; // not a change of source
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
        Refresh();
        c.Clear();
        Track(m, now);
        if(saving_)
        {
            saver::Draw(c, now - saver_start_);
            if(static_cast<int32_t>(notice_until_ - now) > 0)
                ::pollen::ui::Notice(c, notice_);
            return;
        }
        const Page p = CurrentPage();
        if(Touching(now))
            DrawTouch(c, m);
        else if(p == Page::kHome)
        {
            // against burn-in: the layout a pixel right, down, back left, up, one every 5 min
            const uint32_t step = now / kHomeShiftMs % 4;
            home_dx_            = step == 1 || step == 2 ? 1 : 0;
            home_dy_            = step >= 2 ? 1 : 0;
            const int32_t view = store_.Get(ParamId::kUiHomeView);
            if(view == 1)
                DrawHomeBig(c);
            else if(view == 2)
                DrawHomeMatch(c, m);
            else
                DrawHome(c, m, now);
            c.Shift(home_dx_, home_dy_);
        }
        else if(p == Page::kEq)
            DrawEqPlot(c, m);
        else if(p == Page::kDebug)
            DrawDebug(c, m);
        else
            DrawEdit(c, p, m);
        if(Navigating(now) && !Touching(now))
            DrawTabs(c, p);
        if(learn_ && !Navigating(now))
            LearnMark(c, p == Page::kEq && !Touching(now));
        if(learn_ && learn_id_ != ParamId::kCount && !Touching(now) && (p == Page::kHome || p == Page::kEq || p == Page::kDebug))
        {
            char line[24]; // the pages without a footer
            c.Rect(0, 23, 127, 31, true, false);
            c.Text(0, layout::kFooterY, LearnPrompt(line, sizeof(line)), kFont4x6);
        }
        if(shift_ && !(Touching(now) && touch_shift_))
            ShiftMark(c, p == Page::kHome && !Touching(now));
        if(static_cast<int32_t>(notice_until_ - now) > 0)
            ::pollen::ui::Notice(c, notice_);
    }

    // The power-up splash (ui/splash.h), `ms` after it started: a flower, its pollen blown
    // into POLLEN, the version. splash::kDurationMs long; later times keep it moving.
    static void DrawBoot(Canvas& c, uint32_t ms) { splash::Draw(c, ms, "V" POLLEN_VERSION); }

  private:
    static int Index(Page p) { return static_cast<int>(p); }

    // The saver starts SAVER minutes after the last touch, and stays on until a touch (the
    // flag, not the clock, so it outlasts the millisecond counter's wrap).
    void TrackSaver(uint32_t now)
    {
        const int32_t minutes = store_.Get(ParamId::kSaver);
        if(minutes <= 0)
            saving_ = false;
        else if(!saving_ && now - awake_ >= static_cast<uint32_t>(minutes) * 60000u)
        {
            saving_      = true;
            saver_start_ = now;
        }
    }

    // SHIFT in the header, outlined, over the page's name (on HOME over the preset's).
    static void ShiftMark(Canvas& c, bool home)
    {
        const int x0 = home ? 74 : 40;
        c.Rect(x0, 0, layout::kNameRight, 8, true, false);
        c.Rect(x0 + 1, 0, x0 + 1 + Canvas::Width("SHIFT", kFont4x6) + 3, 8);
        c.Text(x0 + 3, 2, "SHIFT", kFont4x6);
    }

    // LRN in the header, outlined, while LEARN is on; on TONE's plot, whose header holds the
    // value, over the item's position under the pips.
    static void LearnMark(Canvas& c, bool plot)
    {
        if(plot)
        {
            c.Rect(108, 10, 127, 19, true, false);
            c.Rect(112, 10, 126, 18);
            c.Text(114, 12, "LRN", kFont4x6);
            return;
        }
        c.Rect(87, 0, layout::kNameRight, 9, true, false);
        c.Rect(88, 0, 102, 8);
        c.Text(90, 2, "LRN", kFont4x6);
    }
    // LEARN's setting: the last one edited or turned while it's on.
    void LearnThis(ParamId id)
    {
        if(!learn_ || !core::MidiControls(id))
            return;
        learn_id_ = id;
        host_.LearnWaiting(true);
    }
    void StopLearning()
    {
        learn_    = false;
        learn_id_ = ParamId::kCount;
        host_.LearnWaiting(false);
    }
    // "CC23 CH1", returning its end.
    static char* CcTag(char* out, const core::midi::Message& m)
    {
        std::strcpy(out, "CC");
        char* p = fmt::Digits(out + 2, m.a);
        std::strcpy(p, " CH");
        return fmt::Digits(p + 3, static_cast<uint32_t>(m.Channel() + 1));
    }
    // A setting's name where its page doesn't say which it is: a knob's label, the band or out
    // in front, the page's tag before a BLOCK.
    static void LearnName(ParamId id, char* out, int cap)
    {
        const core::ParamDef& d = core::Def(id);
        for(const core::KnobSlot& s : core::kKnobSlots)
            if(s.id == id || s.shift == id)
            {
                Join(out, cap, s.id == id ? s.label : s.shift_label, "", "");
                return;
            }
        ParamId block;
        if(BlockParam(d.page, block) && block == id)
            Join(out, cap, PageTag(d.page), d.name, "");
        else if(d.flags & (core::flag::kBand | core::flag::kOut))
        {
            const uint16_t f  = d.flags & core::flag::kBand ? core::flag::kBand : core::flag::kOut;
            int            at = 0;
            for(int i = core::Index(id) - 1; i >= 0 && (core::Def(i).flags & f) && core::Def(i).order == d.order; --i)
                ++at;
            Join(out, cap, f == core::flag::kBand ? BandName(at) : OutName(at), d.name, "");
        }
        else
            Join(out, cap, d.name, "", "");
    }
    const char* LearnPrompt(char* out, int cap) const
    {
        if(learn_id_ == ParamId::kCount)
        {
            Join(out, cap, "TOUCH A SETTING", "", "");
            return out;
        }
        char nm[16];
        LearnName(learn_id_, nm, sizeof(nm));
        Join(out, cap, "SEND CC:", nm, "");
        return out;
    }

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
                tags[n++] = TabTag(q);
            }
        ParamId block;
        const bool on = !BlockParam(p, block) || store_.Get(block) != 0;
        TabStrip(c, tags, n, at, on, p != Page::kHome);
    }

    // DETAIL changed (from the SYSTEM page, a preset of the rig, INIT ALL): the pages' lists
    // again, each page staying on the item it showed if that's still listed.
    void Refresh()
    {
        if((store_.Get(ParamId::kDetail) != 0) == detail_)
            return;
        Item was[core::kNumPages];
        for(int pi = 0; pi < core::kNumPages; ++pi)
            was[pi] = count_[pi] > 0 ? items_[pi][item_[pi]] : Item{};
        BuildItems();
        for(int pi = 0; pi < core::kNumPages; ++pi)
            for(int i = 0; i < count_[pi]; ++i)
                if(items_[pi][i].action == was[pi].action && items_[pi][i].id == was[pi].id)
                    item_[pi] = i;
    }

    void BuildItems()
    {
        detail_ = store_.Get(ParamId::kDetail) != 0;
        for(int pi = 0; pi < core::kNumPages; ++pi)
        {
            const Page p = static_cast<Page>(pi);
            int        n = 0;
            ParamId    block      = ParamId::kCount;
            const bool has_block  = BlockParam(p, block);
            if(has_block)
                items_[pi][n++] = {Action::kParam, block}; // ON first
            if(p == Page::kComp)
                items_[pi][n++] = {Action::kBand, ParamId::kCount};
            if(p == Page::kCv)
                items_[pi][n++] = {Action::kOut, ParamId::kCount};
            if(p == Page::kScope) // MATCH: the target (a list), MATCH; the analyser's settings with DETAIL
            {
                items_[pi][n++] = {Action::kTarget, ParamId::kCount};
                items_[pi][n++] = {Action::kMatch, ParamId::kCount};
            }
            if(p == Page::kMidi)
            {
                items_[pi][n++] = {Action::kParam, ParamId::kMidiChannel};
                items_[pi][n++] = {Action::kLearn, ParamId::kCount};
                items_[pi][n++] = {Action::kClearLearn, ParamId::kCount};
                items_[pi][n++] = {Action::kParam, ParamId::kMidiProgram};
            }
            if(p == Page::kKnobs) // CV BASE: every knob's BASE, wherever its own page is
                for(const int k : core::kKnobPanel)
                    if(detail_ || !(core::Def(core::kKnobSlots[k].id).flags & core::flag::kDetail))
                        items_[pi][n++] = {Action::kParam, core::kKnobSlots[k].id}; // the mastering BASEs: DETAIL
            for(int order = 0; order < 32; ++order)
                for(int i = 0; i < core::kNumParams && n < kMaxItems; ++i)
                {
                    const core::ParamDef& d = core::Def(i);
                    if(d.page != p || d.order != order || p == Page::kHome || p == Page::kNone || p == Page::kMidi)
                        continue;
                    if(has_block && block == d.id)
                        continue; // already first
                    if((d.flags & core::flag::kDetail) && !detail_)
                        continue; // a trim: only with DETAIL on (TARGETS.md)
                    if(p == Page::kKnobs && KnobSlotOf(d.id) >= 0)
                        continue; // already there, in knob order
                    if((d.flags & core::flag::kBand) && (core::Def(i - 1).flags & core::flag::kBand)
                       && core::Def(i - 1).order == d.order)
                        continue; // bands 1 and 2: shown through BAND
                    if((d.flags & core::flag::kOut) && (core::Def(i - 1).flags & core::flag::kOut)
                       && core::Def(i - 1).order == d.order)
                        continue; // outs 2-6: shown through OUT
                    items_[pi][n++] = {Action::kParam, d.id};
                }
            if(p == Page::kPresets)
            {
                items_[pi][n++] = {Action::kSlot, ParamId::kCount};
                items_[pi][n++] = {Action::kTakeWhat, ParamId::kCount};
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
        Header(c, "TONE", id != ParamId::kCount ? core::Def(id).name : "", on, PipState(), PipBeat(), false, PipBeats());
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
            const int32_t slot  = kTargetSlot;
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
        { // the targets' curve, dotted: the gap to the solid curve is what LOW, MID, HIGH and TILT ask for
          // (drawn first: the solid curve and its halo win where they meet)
            namespace mt = core::match;
            const mt::KnobTarget* t = targets_.t;
            if(t[mt::kTargetLow].has || t[mt::kTargetMid].has || t[mt::kTargetHigh].has || t[mt::kTargetTilt].has)
            {
                dsp::EqSettings q = e.eq;
                q.low_db  = t[mt::kTargetLow].has ? t[mt::kTargetLow].value : q.low_db;
                q.bell_db = t[mt::kTargetMid].has ? t[mt::kTargetMid].value : q.bell_db;
                q.high_db = t[mt::kTargetHigh].has ? t[mt::kTargetHigh].value : q.high_db;
                q.tilt_db = t[mt::kTargetTilt].has ? t[mt::kTargetTilt].value : q.tilt_db;
                for(int col = 1; col < kWidth; col += 2) // a dot every other column, cleared round
                {
                    const int y = DbRow(EqDb(q, ColumnHz(col)));
                    if(y < kPlotY0 || y > kPlotY1)
                        continue;
                    for(int yy = y - 1; yy <= y + 1; ++yy)
                        for(int xx = col - 1; xx <= col + 1; ++xx)
                            if(yy >= kPlotY0 && yy <= kPlotY1)
                                c.Set(xx, yy, false);
                    c.Set(col, y);
                }
            }
        }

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
    // ---- targets (TARGETS.md, Targets and the knobs; MATCH.md, Touch view with a target)

    // The target a knob's touch view shows: its primary's, or with SHIFT its shift
    // parameter's; -1 for a knob with none (the glitch, SAT, the sweeps).
    // A targeted knob with nothing to show: no target picked (MATCH -> TARGET), or none for
    // this knob yet (still listening; COMP and BALANCE with a song's target and a preset
    // without gain reduction).
    const char* NoTargetText() const { return store_.Get(ParamId::kUiTarget) == 0 ? "NO TARGET" : "TGT --"; }
    static int TargetOf(int knob, bool shifted)
    {
        namespace mt = core::match;
        switch(knob)
        {
            case core::kK3: return shifted ? -1 : mt::kTargetLow;
            case core::kK4: return shifted ? -1 : mt::kTargetMid;
            case core::kK5: return shifted ? mt::kTargetTilt : mt::kTargetHigh;
            case core::kK6: return shifted ? mt::kTargetBalance : mt::kTargetComp;
            case core::kK8: return shifted ? -1 : mt::kTargetWidth;
            case core::kMiniL: return shifted ? -1 : mt::kTargetIn;
            case core::kMiniR: return shifted ? -1 : mt::kTargetLimit;
            default: return -1;
        }
    }
    // Within this of its target a control reads MATCH, in its own units.
    static float Tolerance(int target)
    {
        namespace mt = core::match;
        switch(target)
        {
            case mt::kTargetComp:
            case mt::kTargetBalance:
            case mt::kTargetIn: return 1.0f;
            case mt::kTargetWidth: return 0.05f;
            default: return 0.5f; // the tone, LIMIT
        }
    }

    // A target against a knob: where on the knob's travel it is (outside 0..1 past an end),
    // the value now and the target's, in the control's units.
    struct TargetSpot
    {
        bool  show = false, measuring = false, match = false;
        float pos = 0.0f, now = 0.0f, value = 0.0f, past = 0.0f; // past: the BASE move an end needs
        int   id = -1;
    };
    TargetSpot Spot(int knob, bool shifted, float knob_pos) const
    {
        TargetSpot t;
        t.id = TargetOf(knob, shifted);
        if(t.id < 0 || !targets_.t[t.id].has)
            return t;
        const core::match::KnobTarget& k = targets_.t[t.id];
        const core::KnobSlot&          s = core::kKnobSlots[knob];
        t.show      = true;
        t.measuring = k.measuring;
        t.value     = k.value;
        if(shifted)
        {
            // a shift parameter's BASE is its value: the spot is its place in its range
            const core::ParamDef& d    = core::Def(s.shift);
            const float           span = static_cast<float>(d.max - d.min);
            t.now = core::ToPhysical(s.shift, store_.Get(s.shift));
            t.pos = span > 0.0f ? (k.value / d.a - static_cast<float>(d.min)) / span : 0.0f;
        }
        else if(s.id == ParamId::kInTrim)
        {
            // IN: mini L's taper on IN TRIM's BASE (TARGETS.md)
            const float base = core::ToPhysical(ParamId::kInTrim, store_.Get(ParamId::kInTrim));
            const float want = k.value - base;
            t.now            = core::InDb(store_.Get(ParamId::kInTrim), knob_pos);
            t.pos            = want > 12.0f ? 1.0f + (want - 12.0f) / 60.0f
                             : want < -48.0f ? -(-48.0f - want) / 60.0f
                                             : core::InTaperPos(want);
            t.past = want > 12.0f ? want - 12.0f : want < -48.0f ? want + 48.0f : 0.0f;
        }
        else
        {
            const core::ParamDef& d    = core::Def(s.id);
            const int32_t         base = store_.Get(s.id);
            t.now = core::ToPhysical(s.id, core::SlotRaw(s, base, knob_pos));
            t.pos = (k.value / d.a - static_cast<float>(base)) / static_cast<float>(d.knob_range) - s.offset;
            if(t.pos < 0.0f || t.pos > 1.0f) // the BASE move that puts it at that end
            {
                const float end = core::ToPhysical(s.id, core::KnobRaw(s.id, base, (t.pos < 0.0f ? 0.0f : 1.0f) + s.offset));
                t.past          = k.value - end;
            }
        }
        t.match = !t.measuring && std::fabs(t.value - t.now) <= Tolerance(t.id);
        return t;
    }

    // "4.5DB" / "25%": a target's distance (or value) in 4x6, with or without a sign.
    static void TargetAmount(char* out, int target, float v, bool sign)
    {
        if(target == core::match::kTargetWidth)
        {
            char* p = fmt::Fixed(out, fmt::Round(v * 100.0f), 0, sign);
            *p++    = '%';
            *p      = '\0';
            return;
        }
        char* p = fmt::Fixed(out, fmt::Round(v * 10.0f), 1, sign);
        *p++    = 'D';
        *p++    = 'B';
        *p      = '\0';
    }

    // The two lines beside the big value: the target, then which way and how far (or MATCH,
    // MEASURING, or the BASE an end of the knob needs).
    void TargetLines(Canvas& c, const TargetSpot& t, int x, bool one_line) const
    {
        char v[16], line[24];
        if(!one_line)
        {
            TargetAmount(v, t.id, t.value, t.id <= core::match::kTargetTilt || t.id == core::match::kTargetBalance
                                               || t.id == core::match::kTargetIn);
            Join(line, sizeof(line), "TGT", v, "");
            c.Text(x, t.match ? 11 : 12, line, kFont4x6);
        }
        const int y = one_line ? 22 : 19;
        if(t.match)
        {
            if(one_line)
                c.Text(x, y, "MATCH", kFont4x6);
            else
                c.InvText(x, 18, "MATCH", kFont6x8);
            return;
        }
        if(t.measuring)
        {
            c.Text(x, y, "MEASURING", kFont4x6);
            return;
        }
        if(t.past != 0.0f)
        {
            TargetAmount(v, t.id, t.past, true);
            Join(line, sizeof(line), "BASE", v, "");
        }
        else
        {
            const float d = t.value - t.now;
            TargetAmount(v, t.id, std::fabs(d), false);
            Join(line, sizeof(line), d > 0.0f ? "UP" : "DOWN", v, "");
        }
        c.Text(x, y, line, kFont4x6);
    }

    static int BarX(float pos) { return 1 + static_cast<int>(std::lround((pos < 0.0f ? 0.0f : pos > 1.0f ? 1.0f : pos) * 125.0f)); }

    // The target on the bar: a tick with a 3 px cap on row 26 and a 1 px cleared halo, the
    // stretch from the knob dithered (the distance to go); hollow while measuring; past an
    // end of the travel, an arrowhead at that end.
    static void TargetTick(Canvas& c, const TargetSpot& t, int knob_x)
    {
        if(t.pos < 0.0f || t.pos > 1.0f)
        {
            const int x = t.pos < 0.0f ? 3 : 124, d = t.pos < 0.0f ? -1 : 1;
            for(int i = 0; i < 3; ++i)
            {
                c.VLine(x + d * i, 25 + i, 31 - i);
                if(i)
                    c.Set(x + d * i - d, 25 + i, false);
            }
            return;
        }
        const int x = BarX(t.pos);
        if(!t.measuring)
        {
            const int a = knob_x < x ? knob_x : x, b = knob_x < x ? x : knob_x;
            for(int xx = a + 1; xx < b; ++xx)
                for(int y = 29; y <= 30; ++y)
                    c.Set(xx, y, (xx + y) % 2 == 0);
        }
        for(int y = 26; y <= 31; ++y)
        {
            c.Set(x - 1, y, false);
            c.Set(x + 1, y, false);
        }
        if(t.measuring)
            for(int y = 26; y <= 31; ++y)
                c.Set(x, y, y % 2 == 0);
        else
        {
            c.VLine(x, 26, 31);
            c.Set(x - 1, 26);
            c.Set(x + 1, 26);
        }
        c.VLine(0, 28, 31); // the frame's ends
        c.VLine(127, 28, 31);
    }

    // SHIFT's touch view: the shift parameter as it is (SHIFT moves it relatively, from its
    // value), its place in its range on the bar.
    void DrawShiftTouch(Canvas& c) const
    {
        const core::KnobSlot&  s   = core::kKnobSlots[touch_knob_];
        const ParamId          id  = s.shift;
        const core::ParamDef&  d   = core::Def(id);
        const int32_t          raw = store_.Get(id);
        char                   v[kValueChars];
        const char*            label = s.shift_label;
        const char*            unit  = UnitText(id, raw, true);
        if(id == ParamId::kGlitchDecay && raw > 100)
        {
            // DECAY full, then PITCH down (core::ToGlitch)
            label = "PITCH";
            fmt::Fixed(v, fmt::Round(-1.2f * static_cast<float>(raw - 100)), 1, true); // tenths of a semitone
            unit = "ST";
        }
        else if(id == ParamId::kGlitchTone)
        {
            // the GLITCH FILTER: LP left, HP right, off centred
            *fmt::Digits(v, static_cast<uint32_t>(raw < 0 ? -raw : raw)) = '\0';
            unit = raw < 0 ? "% LP" : raw > 0 ? "% HP" : "";
            if(raw == 0)
                Join(v, sizeof(v), "OFF", "", "");
        }
        else
            FormatValue(id, raw, v);
        Header(c, s.tag, label, true, PipState(), PipBeat(), glitch_.playing, PipBeats());
        FocusValue(c, v, unit);
        c.Rect(82, 12, 82 + Canvas::Width("SHIFT", kFont4x6) + 3, 20);
        c.Text(84, 14, "SHIFT", kFont4x6);
        if(id == ParamId::kGlitchDecay)
            c.Text(82, 22, raw > 100 ? "DECAY FULL" : "THEN PITCH", kFont4x6);
        const TargetSpot t = Spot(touch_knob_, true, 0.0f);
        if(t.show)
            TargetLines(c, t, 82, true);
        else if(TargetOf(touch_knob_, true) >= 0)
            c.Text(82, 22, NoTargetText(), kFont4x6);
        c.Rect(0, 28, 127, 31);
        const float span = static_cast<float>(d.max - d.min);
        const float f    = span > 0.0f ? static_cast<float>(raw - d.min) / span : 0.0f;
        const int   x    = 1 + static_cast<int>(std::lround(f * 125.0f));
        const bool  centre = d.min == -d.max;
        const int   from   = centre ? 63 : 1;
        if(x != from)
            c.Rect(x < from ? x : from, 29, x < from ? from : x, 30, true);
        if(centre || id == ParamId::kGlitchDecay)
            c.VLine(63, 26, 27);
        if(t.show)
            TargetTick(c, t, x);
    }

    void DrawTouch(Canvas& c, const core::Meters& m) const
    {
        if(touch_shift_)
        {
            DrawShiftTouch(c);
            return;
        }
        const core::KnobSlot& s   = core::kKnobSlots[touch_knob_];
        float                 pos = m.knob[touch_knob_];
        pos                       = pos < 0.0f ? 0.0f : pos > 1.0f ? 1.0f : pos;
        const int32_t base        = store_.Get(s.id);
        const int32_t raw         = core::SlotRaw(s, base, pos);
        char          v[kValueChars], pct[8], line[24];
        *fmt::Digits(pct, static_cast<uint32_t>(std::lround(pos * 100.0f))) = '\0';
        Join(line, sizeof(line), "KNOB", pct, "%");
        Header(c, s.tag, s.label, true, PipState(), PipBeat(), glitch_.playing, PipBeats());
        if(s.id == ParamId::kInTrim)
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
        const TargetSpot t = Spot(touch_knob_, false, pos);
        int              y = 13;
        if(t.show)
            TargetLines(c, t, 82, false);
        else if(s.id == ParamId::kGlitchType)
        {
            char n[4];
            *fmt::Digits(n, static_cast<uint32_t>(raw + 1)) = '\0';
            char of[16];
            Join(of, sizeof(of), n, "OF 11", "");
            c.Text(82, y, of, kFont4x6);
            y += 7;
        }
        if(!t.show)
            c.Text(82, y, line, kFont4x6);
        y += 7;
        // a knob that takes a target, without one (not IN: its target needs no pick, only input)
        if(!t.show && TargetOf(touch_knob_, false) >= 0 && touch_knob_ != core::kMiniL)
            c.Text(82, y, NoTargetText(), kFont4x6);
        if(s.id == ParamId::kGlitchVariation)
        {
            const int32_t ty = core::SlotRaw(core::kKnobSlots[core::kK1], store_.Get(ParamId::kGlitchType), m.knob[core::kK1]);
            c.Text(82, y, kVariationDoes[ty], kFont4x6, true, kWidth);
        }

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
        if(centre)
            c.VLine(63, 26, 27);
        if(t.show)
            TargetTick(c, t, x);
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
        if(core::Def(first).flags & core::flag::kOut)
            f(core::OutId(first, out_));
        else if(!(core::Def(first).flags & core::flag::kBand))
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
            case Action::kOut: out_ = ((out_ + steps) % core::kNumCvOuts + core::kNumCvOuts) % core::kNumCvOuts; break;
            case Action::kParam:
            {
                const core::ParamDef& d    = core::Def(it.id);
                int                   s    = steps;
                const int             span = d.max - d.min;
                const uint32_t        dets = static_cast<uint32_t>(steps < 0 ? -steps : steps); // several in one poll
                const uint32_t        dt   = now - turn_at_;
                if(d.curve != core::Curve::kEnum && span > kAccelSpan && it.id == turn_id_ && (steps > 0) == turn_up_)
                    s *= dt <= kFastestMs * dets ? 10 : dt <= kFastMs * dets ? 4 : 1;
                turn_at_ = now;
                turn_id_ = it.id;
                turn_up_ = steps > 0;
                if(d.curve == core::Curve::kEnum && band_ == kBandAll && (d.flags & core::flag::kBand))
                {
                    // ALL sets every band to the shown band's next value
                    const int32_t n = d.max - d.min + 1;
                    const int32_t v = ((store_.Get(core::BandId(it.id, 1)) - d.min + s) % n + n) % n + d.min;
                    ForBands(it.id, [&](ParamId id) { store_.Edit(id, v); });
                }
                else
                    ForBands(it.id, [&](ParamId id) { store_.Step(id, s); });
                LearnThis(Shown(it.id));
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
                if(it.action == Action::kLoad)
                {
                    Load(slot_, take_what_, now);
                    break;
                }
                char msg[24];
                if(host_.SavePreset(slot_))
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
            case Action::kMatch:
            {
                if(steps < 0)
                {
                    if(undo_n_ > 0 && static_cast<int32_t>(undo_until_ - now) > 0)
                    {
                        for(int i = undo_n_ - 1; i >= 0; --i)
                            store_.Edit(undo_[i].id, undo_[i].raw);
                        undo_n_ = 0;
                        Notice("UNDONE", now);
                    }
                    confirm_ = 0;
                    break;
                }
                confirm_ += steps;
                confirm_ = confirm_ > 3 ? 3 : confirm_;
                if(confirm_ < 3)
                    break;
                confirm_ = 0;
                if(store_.Get(ParamId::kUiTarget) == 0)
                    Notice("NO TARGET", now);
                else
                    Notice(ApplyMatch(now) > 0 ? "MATCHED" : "STILL MEASURING", now);
                break;
            }
            case Action::kTakeWhat: take_what_ = ((take_what_ + steps) % 3 + 3) % 3; break;
            case Action::kTarget:
            {
                // the list: NONE, then the built-in reference targets, wrapping; a preset's
                // own target sits before the first (right: the first, left: NONE)
                const int n   = core::kNumRefTargets + 1;
                const int cur = TargetChoice();
                const int to  = cur < 0 ? (steps > 0 ? 1 : 0) : ((cur + steps) % n + n) % n;
                if(!host_.ChooseTarget(to - 1))
                    Notice("BUSY: TRY AGAIN", now);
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
            case Action::kLearn:
                if(steps < 0)
                    StopLearning();
                else
                    learn_ = true;
                break;
            case Action::kClearLearn:
                confirm_ += steps;
                confirm_ = confirm_ < 0 ? 0 : confirm_ > 3 ? 3 : confirm_;
                if(confirm_ == 3)
                {
                    confirm_ = 0;
                    host_.ClearLearnt();
                    Notice("LEARN CLEARED", now);
                }
                break;
        }
    }

    // Loads a slot, or says why not: PRESETS -> LOAD, and MIDI's program change.
    void Load(int slot, int take, uint32_t now)
    {
        char tag[24], msg[24];
        SlotLine(slot, tag, sizeof(tag), false);
        int         origin   = 0;
        const bool  empty    = slot > core::kFactoryPresets && !host_.UserSlot(slot, origin);
        const char* slot_tag = core::names::kPresetSlot[slot];
        if(empty)
            Join(msg, sizeof(msg), slot_tag, "IS EMPTY", "");
        else if(take == UiHost::kTakeTarget && !host_.PresetHasTarget(slot))
            Join(msg, sizeof(msg), "NO TARGET IN", slot_tag, "");
        else if(host_.LoadPreset(slot, take))
            Join(msg, sizeof(msg), take == UiHost::kTakeAll ? tag : slot_tag,
                 take == UiHost::kTakeSound    ? "SOUND"
                 : take == UiHost::kTakeTarget ? "TARGET"
                                               : "LOADED",
                 "");
        else
            Join(msg, sizeof(msg), "BUSY: TRY AGAIN", "", "");
        Notice(msg, now);
    }

    // MATCH (TARGETS.md, Rolling targets; MATCH.md, Automation): each targeted control's
    // BASE set so that the knob, where it sits, lands on its target; TILT and BALANCE (their
    // BASE is the value) onto theirs. Not IN, whose ends are fixed. Targets still measuring
    // are left. Keeps what it changed for the undo; returns how many it set.
    int ApplyMatch(uint32_t now)
    {
        namespace mt = core::match;
        struct M
        {
            int  target, knob;
            bool shift;
        };
        static constexpr M kM[] = {{mt::kTargetLow, core::kK3, false},     {mt::kTargetMid, core::kK4, false},
                                   {mt::kTargetHigh, core::kK5, false},    {mt::kTargetTilt, core::kK5, true},
                                   {mt::kTargetComp, core::kK6, false},    {mt::kTargetBalance, core::kK6, true},
                                   {mt::kTargetWidth, core::kK8, false},   {mt::kTargetLimit, core::kMiniR, false}};
        undo_n_ = 0;
        for(const M& x : kM)
        {
            const mt::KnobTarget& k = targets_.t[x.target];
            if(!k.has || k.measuring)
                continue;
            const core::KnobSlot& s  = core::kKnobSlots[x.knob];
            const ParamId         id = x.shift ? s.shift : s.id;
            const core::ParamDef& d  = core::Def(id);
            int32_t               b  = static_cast<int32_t>(std::lround(k.value / d.a));
            if(!x.shift)
                b -= static_cast<int32_t>(std::lround(static_cast<float>(d.knob_range) * (knob_pos_[x.knob] + s.offset)));
            undo_[undo_n_++] = {id, store_.Get(id)};
            store_.Edit(id, core::Clamp(id, b));
        }
        undo_until_ = now + kUndoMs;
        return undo_n_;
    }

    // Where TARGET's list stands: 0 NONE, 1-N built-in reference k-1; -1 a preset's own
    // target (or an old take's), which isn't in the list.
    int TargetChoice() const
    {
        const int32_t t = store_.Get(ParamId::kUiTarget);
        if(t == 0)
            return 0;
        if(t >= core::kTargetRef0 && t < core::kTargetRef0 + core::kNumRefTargets)
            return t - core::kTargetRef0 + 1;
        return -1;
    }
    // A list entry's name: `NONE`, `CHASE`.
    static const char* ChoiceName(int choice)
    {
        return choice >= 1 && choice <= core::kNumRefTargets ? core::kRefTargets[choice - 1].name : "NONE";
    }
    // Whose target is in use: a reference's name, a preset's `F3 PUNCH`, `TAKE`, `NONE`.
    void TargetName(char* out, int cap) const
    {
        const int32_t t = store_.Get(ParamId::kUiTarget);
        if(t >= 1 && t <= kSlots)
            SlotLine(t, out, cap, true);
        else if(t == core::kTargetTakeIn || t == core::kTargetTakeOut)
            Join(out, cap, "TAKE", "", "");
        else
            Join(out, cap, ChoiceName(TargetChoice()), "", "");
    }
    void ResetItem()
    {
        const Item it = CurrentItem();
        if(it.action == Action::kParam)
            ForBands(it.id, [&](ParamId id) { store_.Edit(id, core::Def(id).def); });
        else if(it.action == Action::kBand)
            band_ = 1;
        else if(it.action == Action::kOut)
            out_ = 0;
        else if(it.action == Action::kLearn)
            StopLearning();
        confirm_ = 0;
    }

    // ---- drawing

    // The value an item shows: for a band parameter, the selected band's (the mid band's
    // under ALL).
    ParamId Shown(ParamId first) const
    {
        if(core::Def(first).flags & core::flag::kOut)
            return core::OutId(first, out_);
        if(!(core::Def(first).flags & core::flag::kBand))
            return first;
        return core::BandId(first, band_ == kBandAll ? 1 : band_);
    }

    static const char* OutName(int o)
    {
        static const char* const k[] = {"1", "2", "3", "4", "5", "6"};
        return k[o];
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
            case Action::kOut: Join(out, cap, "OUT", OutName(out_), ""); return;
            case Action::kInitAll: Join(out, cap, "INIT ALL", "", ""); return;
            case Action::kTarget:
            {
                char nm[20];
                TargetName(nm, sizeof(nm));
                Join(out, cap, "TARGET", nm, "");
                return;
            }
            case Action::kMatch: Join(out, cap, "MATCH", ConfirmText(confirm_), ""); return;
            case Action::kTakeWhat:
            {
                static const char* const kWhat[] = {"ALL", "SOUND", "TARGET"};
                Join(out, cap, "TAKE", kWhat[take_what_], "");
                return;
            }
            case Action::kVersion: Join(out, cap, "VERSION", "", ""); return;
            case Action::kLearn: Join(out, cap, "LEARN", learn_ ? "ON" : "OFF", ""); return;
            case Action::kClearLearn: Join(out, cap, "CLEAR LEARN", "", ""); return;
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
                else if(core::Def(it.id).flags & core::flag::kOut) // "3 SOURCE": out 3's
                    Join(name, sizeof(name), OutName(out_), core::Def(it.id).name, "");
                else if(p == Page::kKnobs && KnobSlotOf(it.id) >= 0) // "K7 SAT DRIVE": the knob's BASE
                    Join(name, sizeof(name), core::kKnobSlots[KnobSlotOf(it.id)].tag,
                         core::kKnobSlots[KnobSlotOf(it.id)].label, "");
                else
                    Join(name, sizeof(name), core::Def(it.id).name, "", "");
                break;
            case Action::kBand: Join(name, sizeof(name), "BAND", "", ""); break;
            case Action::kOut: Join(name, sizeof(name), "OUT", "", ""); break;
            case Action::kInitAll: Join(name, sizeof(name), "INIT ALL", "", ""); break;
            case Action::kVersion: Join(name, sizeof(name), "VERSION", "", ""); break;
            case Action::kSlot: Join(name, sizeof(name), "SLOT", "", ""); break;
            case Action::kLoad: Join(name, sizeof(name), "LOAD", "", ""); break;
            case Action::kSave: Join(name, sizeof(name), "SAVE", "", ""); break;
            case Action::kTarget: Join(name, sizeof(name), "TARGET", "", ""); break;
            case Action::kMatch: Join(name, sizeof(name), "MATCH", "", ""); break;
            case Action::kTakeWhat: Join(name, sizeof(name), "TAKE", "", ""); break;
            case Action::kLearn: Join(name, sizeof(name), "LEARN", "", ""); break;
            case Action::kClearLearn: Join(name, sizeof(name), "CLEAR LEARN", "", ""); break;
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
            case Action::kOut: FocusValue(c, OutName(out_), ""); break;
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
            case Action::kTarget:
            {
                // the name large if it fits, else in 7x10 (up to core::kRefNameMax)
                char nm[24];
                TargetName(nm, sizeof(nm));
                if(Canvas::Width(nm, kFont11x18) <= layout::kFocusRight)
                    FocusValue(c, nm, "");
                else
                    c.Text(0, 13, nm, kFont7x10, true, layout::kFocusRight);
                break;
            }
            case Action::kMatch:
            {
                FocusValue(c, ConfirmText(confirm_), "");
                const bool undo = undo_n_ > 0 && static_cast<int32_t>(undo_until_ - last_input_) > 0;
                c.Text(34, 13, confirm_ == 2 ? "ONE MORE" : undo ? "TURN BACK" : "3 TURNS:", kFont4x6, true,
                       layout::kFocusRight);
                c.Text(34, 19, undo && confirm_ == 0 ? "TO UNDO" : "SETS KNOBS", kFont4x6, true, layout::kFocusRight);
                break;
            }
            case Action::kTakeWhat:
            {
                // PRESETS -> TAKE: what LOAD brings
                static const char* const kWhat[] = {"ALL", "SOUND", "TARGET"};
                FocusValue(c, kWhat[take_what_], ""); // LOAD's notice says what it took
                break;
            }
            case Action::kLearn: FocusValue(c, learn_ ? "ON" : "OFF", ""); break;
            case Action::kClearLearn:
                FocusValue(c, ConfirmText(confirm_), "");
                c.Text(28, 13, confirm_ == 2 ? "ONE MORE" : "3 TURNS:", kFont4x6, true, layout::kFocusRight);
                c.Text(28, 19, "FORGET CCS", kFont4x6, true, layout::kFocusRight);
                break;
        }

        char next[40];
        if(learn_ && (learn_id_ != ParamId::kCount || it.action == Action::kLearn))
            c.Text(0, layout::kFooterY, LearnPrompt(next, sizeof(next)), kFont4x6, true, layout::kFocusRight);
        else if(it.action == Action::kParam && band_ == kBandAll && (core::Def(it.id).flags & core::flag::kBand)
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
        else if(it.action == Action::kParam && core::IsAuto(it.id, store_.Get(Shown(it.id))))
        {
            // AUTO: the footer shows the value in use, `= 4.2MS` (plan C5); MAKEUP AUTO what
            // it follows (each band's own average gain reduction)
            char d[16];
            fmt::Fixed(d, fmt::Round(clock_.delay_ms * 10.0f), 1, false);
            if(it.id == ParamId::kClockDelay)
                Join(next, sizeof(next), "=", d, "MS");
            else
                Join(next, sizeof(next), "= AVG GR", "", "");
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
        else if(p == Page::kCv)
            DrawCvPanel(c, m);
        else if(p == Page::kMidi)
            DrawMidiPanel(c, it);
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
        else if(p == Page::kScope)
            DrawTargetPanel(c);
        else if(p == Page::kClock && it.action == Action::kParam && it.id == ParamId::kClockDownbeat)
            DrawDownbeatPanel(c);
        else if(p == Page::kClock && it.action == Action::kParam && it.id == ParamId::kClockSource)
            DrawClockSourcePanel(c);
        else if(p == Page::kClock)
            DrawClockPanel(c);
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

    // SOURCE (U7): the three clocks, `>` at the one the grid follows with its tempo; for the
    // others whether pulses arrive (ON or --), and the internal tempo.
    void DrawClockSourcePanel(Canvas& c) const
    {
        const bool  internal = clock_.state == static_cast<uint8_t>(core::ClockState::kNoClock);
        const int   used     = internal ? 2 : clock_.midi ? 1 : 0;
        const char* names[3] = {"SYNC", "MIDI", "INT"};
        for(int i = 0; i < 3; ++i)
        {
            char v[16];
            if(i == used)
                TempoText(v);
            else if(i == 2)
                fmt::Fixed(v, fmt::Round(clock_.int_bpm * 10.0f), 1, false);
            else
                std::strcpy(v, (i == 0 ? clock_.sync_on : clock_.midi_on) ? "ON" : "--");
            const int y = 12 + i * 7;
            if(i == used)
                c.Text(80, y, ">", kFont4x6);
            c.Text(85, y, names[i], kFont4x6);
            c.Text(127 - Canvas::Width(v, kFont4x6), y, v, kFont4x6);
        }
    }

    // MIDI: the last messages in, newest first (`CC21 1 100`: number, channel, value), and the
    // tempo while MIDI clock arrives. On CLEAR LEARN how many CCs are learnt; on PRG CHANGE
    // what the programs load.
    void DrawMidiPanel(Canvas& c, const Item& it) const
    {
        if(it.action == Action::kClearLearn)
        {
            char n[4];
            *fmt::Digits(n, static_cast<uint32_t>(host_.LearntCount())) = '\0';
            c.Text(82, 12, n, kFont7x10);
            c.Text(82, 24, "CCS LEARNT", kFont4x6);
            return;
        }
        int row = 0;
        if(it.action == Action::kParam && it.id == ParamId::kMidiProgram)
        {
            c.Text(81, 12, "1-8   F1-8", kFont4x6);
            c.Text(81, 19, "9-24  U1-16", kFont4x6);
            row = 2;
        }
        const int lines = clock_.midi_on ? 2 : 3;
        for(int i = 0; i < midi_n_ && row < lines; ++i, ++row)
        {
            char line[24];
            MidiLine(midi_log_[i], line);
            c.Text(80, 12 + row * 7, line, kFont4x6);
        }
        if(clock_.midi_on)
        {
            char t[16], line[24];
            TempoText(t);
            Join(line, sizeof(line), "CLOCK", clock_.midi ? t : "ON", "");
            c.Text(80, 26, line, kFont4x6);
        }
        else if(row == 0)
            c.Text(81, 19, "NOTHING IN", kFont4x6);
    }
    // At most 12 characters, the panel's width in 4x6. Programs from 1, as controllers show them.
    static void MidiLine(const core::midi::Message& m, char* out)
    {
        using namespace core::midi;
        const char* n     = "";
        int         a     = m.a, b = m.b;
        switch(m.Type())
        {
            case kCc: n = "CC"; break;
            case kProgram: n = "PC", a = m.a + 1, b = -1; break;
            case kNoteOn: n = "N"; break;
            case kNoteOff: n = "N", b = 0; break;
            case kPolyTouch: n = "PT"; break;
            case kTouch: n = "TOUCH", a = -1, b = -1; break;
            case kBend: n = "BEND", a = -1, b = -1; break;
            default: break;
        }
        std::strcpy(out, n);
        char* p = out + std::strlen(n);
        if(a >= 0)
            p = fmt::Digits(p, static_cast<uint32_t>(a));
        *p++ = ' ';
        p    = fmt::Digits(p, static_cast<uint32_t>(m.Channel() + 1));
        if(b >= 0)
        {
            *p++ = ' ';
            p    = fmt::Digits(p, static_cast<uint32_t>(b));
        }
        *p = '\0';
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

    // MATCH: TARGET's list around the target in use (NONE, then the references), the one in
    // use inverse; a preset's own target isn't in the list, so nothing is marked then.
    void DrawTargetPanel(Canvas& c) const
    {
        const int n   = core::kNumRefTargets + 1;
        const int cur = TargetChoice();
        for(int i = 0; i < 3; ++i)
        {
            const int at = ((cur < 0 ? 0 : cur) + i - 1 + n) % n;
            if(i == 1 && cur >= 0) // the one in use, inverse (names fill the panel: no room for '>')
                c.InvText(80, 11 + i * 7, ChoiceName(at), kFont4x6);
            else
                c.Text(81, 12 + i * 7, ChoiceName(at), kFont4x6, true, kWidth);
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
    // CV: the six outs' voltages, -5..+5 V about the dotted 0 V line, the selected out
    // underlined.
    void DrawCvPanel(Canvas& c, const core::Meters& m) const
    {
        constexpr int kMid = 16; // +5 V reaches row 10, -5 V row 22
        c.HLine(80, 127, kMid, 3);
        for(int o = 0; o < core::kNumCvOuts; ++o)
        {
            const int x = 81 + o * 8;
            float     v = m.cv_volts[o];
            v           = v < -5.0f ? -5.0f : v > 5.0f ? 5.0f : v;
            const int h = static_cast<int>(std::lround(v / 5.0f * 6.0f));
            if(h != 0)
                c.Rect(x + 1, h > 0 ? kMid - h : kMid, x + 4, h > 0 ? kMid : kMid - h, true);
            c.Text(x + 1, 24, OutName(o), kFont4x6);
            if(o == out_)
                c.HLine(x, x + 5, 31);
        }
    }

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

    static constexpr int kScopeY0 = 7, kScopeY1 = 31;
    // The target's spectrum is the scope's reference slot 0 (the firmware puts it there).
    static constexpr int kTargetSlot = 0;

    // The trace's level at column col with SCOPE's TILT about 1 kHz.
    float Tilted(float db, int col) const { return db + store_.Physical(ParamId::kScopeTilt) * oct_[col]; }
    // A reference slot's level at col (untilted, as the analyser's).
    // With NORMALISE on, level-matched to the live trace over 100 Hz-5 kHz (SCOPE.md).
    float RefDb(int slot, int col) const
    {
        return core::RefDb(scope_, slot, col) + norm_[slot]; // NORMALISE, always (MATCH.md)
    }
    // dB to a row: 0 dB at y0, -range at y1.
    static int LevelRow(float db, float range, int y0, int y1)
    {
        const int y = y0 + static_cast<int>(std::lround(-db / range * static_cast<float>(y1 - y0)));
        return y < y0 ? y0 : y > y1 ? y1 : y;
    }
    bool HasRef() const { return scope_.ref_valid[kTargetSlot]; }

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


    // HOME, MATCH (TARGETS.md, Rolling targets): the eight targets in two columns, the tone
    // on the left (LOW, MID, HIGH, TILT), the dynamics and width on the right (COMP, BALANCE,
    // LIMIT, WIDTH); IN's is on its touch view. Each a centre-zero bar of how far its target
    // is in the knob's travel, filled the way to turn (dotted while measuring), and the
    // distance in the control's units; OK with a box at the centre when matched, -- with none.
    void DrawHomeMatch(Canvas& c, const core::Meters& m) const
    {
        DrawTopRow(c);
        struct Row
        {
            const char* label;
            int         knob;
            bool        shift;
        };
        static constexpr Row kRows[8] = {{"LOW", core::kK3, false}, {"MID", core::kK4, false},
                                         {"HI", core::kK5, false},  {"TLT", core::kK5, true},
                                         {"CMP", core::kK6, false}, {"BAL", core::kK6, true},
                                         {"LIM", core::kMiniR, false}, {"WID", core::kK8, false}};
        for(int i = 0; i < 8; ++i)
        {
            const Row& r  = kRows[i];
            const int  x0 = i < 4 ? 0 : 66, y = 8 + 6 * (i % 4);
            const int  b0 = x0 + 14, xc = x0 + 28, b1 = x0 + 42;
            c.Text(x0, y, r.label, kFont4x6);
            for(int x = b0; x <= b1; x += 4)
                c.Set(x, y + 2);
            c.VLine(xc, y, y + 4);
            float           pos = m.knob[r.knob];
            pos                 = pos < 0.0f ? 0.0f : pos > 1.0f ? 1.0f : pos;
            const TargetSpot t  = Spot(r.knob, r.shift, pos);
            char             v[12];
            if(!t.show)
            {
                c.Text(x0 + 62 - Canvas::Width("--", kFont4x6), y, "--", kFont4x6);
                continue;
            }
            if(t.match)
            {
                c.Rect(xc - 2, y, xc + 2, y + 4);
                c.Text(x0 + 62 - Canvas::Width("OK", kFont4x6), y, "OK", kFont4x6);
                continue;
            }
            float now = pos;
            if(r.shift)
            {
                const core::ParamDef& d    = core::Def(core::kKnobSlots[r.knob].shift);
                const float           span = static_cast<float>(d.max - d.min);
                now = span > 0.0f ? static_cast<float>(store_.Get(d.id) - d.min) / span : 0.0f;
            }
            float off = t.pos - now;
            off       = off < -1.0f ? -1.0f : off > 1.0f ? 1.0f : off;
            const int n = static_cast<int>(std::lround(off * static_cast<float>(xc - b0)));
            const int a = n < 0 ? xc + n : xc, b = n < 0 ? xc : xc + n;
            for(int x = a; x <= b; ++x)
                for(int yy = y + 1; yy <= y + 3; ++yy)
                    if(!t.measuring || (x + yy) % 2 == 0)
                        c.Set(x, yy);
            if(n != 0)
                c.Set(n > 0 ? b + 1 : a - 1, y + 2);
            const float d = t.value - t.now;
            if(t.id == core::match::kTargetWidth)
                *fmt::Fixed(v, fmt::Round(d * 100.0f), 0, true) = '\0';
            else if(std::fabs(d) < 9.95f)
                fmt::Fixed(v, fmt::Round(d * 10.0f), 1, true);
            else
                fmt::Fixed(v, fmt::Round(d), 0, true);
            c.Text(x0 + 62 - Canvas::Width(v, kFont4x6), y, v, kFont4x6);
        }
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
        c.Rect(x0, y0, 127 - home_dx_, 31 - home_dy_); // its edges stay on the screen when HOME shifts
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

    core::ClockView  clock_;        // the clock, as the meters last brought it
    core::match::Targets targets_;  // the rolling targets, as the main loop last solved them
    float            knob_pos_[core::Meters::kKnobs] = {}; // as Knobs() last brought them
    int              take_what_ = 0;    // PRESETS -> TAKE: UiHost::kTakeAll / kTakeSound / kTakeTarget
    struct Undo
    {
        ParamId id;
        int32_t raw;
    };
    Undo             undo_[8] = {};
    int              undo_n_  = 0;
    uint32_t         undo_until_ = 0;
    core::GlitchView glitch_;       // the glitch, likewise
    uint8_t         pip_beat_ = 0; // the beat the pips show (held in HOLD)
    core::ParamStore& store_;
    UiHost&           host_;
    Item              items_[core::kNumPages][kMaxItems];
    int               count_[core::kNumPages] = {};
    int               item_[core::kNumPages]  = {};
    int               band_                   = 1;
    int               out_                    = 0; // CV: the out shown, 0-5
    int               confirm_                = 0;
    char              notice_[32]             = {};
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
    int               home_dx_ = 0, home_dy_ = 0; // HOME's pixel shift
    uint32_t          turn_at_            = 0;     // the last detent on a parameter: when, which, which way
    ParamId           turn_id_            = ParamId::kCount;
    bool              turn_up_            = false;
    int               lim_head_           = 0;
    uint32_t          lim_col_start_      = 0;
    int               touch_knob_             = 0;
    uint32_t          touch_until_            = 0;
    uint32_t          nav_until_              = 0;
    core::ScopeData   scope_;
    float             oct_[kWidth] = {}; // octaves from 1 kHz, per column
    bool              shift_       = false; // SHIFT held
    bool              detail_      = false; // the lists were built with DETAIL on
    bool              touch_shift_ = false; // the touch view shows the knob's shift parameter
    uint32_t          awake_       = 0;     // the last touch: the saver counts from here
    uint32_t          saver_start_ = 0;
    uint32_t          woke_        = 0;     // when a touch woke the saver
    bool              saving_      = false;
    bool              waking_      = false; // dropping the touch that woke it
    static constexpr int kMidiLines = 3;
    core::midi::Message midi_log_[kMidiLines]; // MIDI's last messages, newest first
    int               midi_n_      = 0;
    bool              learn_       = false; // MIDI -> LEARN
    ParamId           learn_id_    = ParamId::kCount; // the setting it waits to bind
    bool              quiet_       = true;  // nothing down or turned at the last Wake()
};

} // namespace pollen::ui
