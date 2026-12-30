// Pollen host: every page drawn by the real ui/ code, to PNG.
//
//   screens [out_dir]      (default build/screens)
//
// Each screen is reached the way a player would get there: input events into ui::Ui,
// with illustrative meter values. Writes one PNG per screen (5x, the OLED's look, as the
// mock-ups in docs/ux) and all.png with every screen and its caption.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "core/params.h"
#include "host/png.h"
#include "ui/ui.h"

using namespace pollen;
using ui::Ev;

namespace
{
constexpr int     kScale = 5;
constexpr uint8_t kOn[3] = {236, 244, 255}, kOff[3] = {14, 16, 22}, kGap[3] = {6, 7, 10},
                  kBg[3] = {30, 32, 38}, kCaption[3] = {200, 204, 212};

struct NullHost : ui::UiHost
{
    void InitAll() override {}
    int  learnt = 0; // MIDI learn
    bool LearnCc(int, int, core::ParamId) override { return ++learnt > 0; }
    void ClearLearnt() override { learnt = 0; }
    int  LearntCount() const override { return learnt; }
    bool LoadPreset(int, int) override { return true; }
    bool SavePreset(int) override { return true; }
    // U2 started from F2 GLUE; the other user slots are empty
    bool UserSlot(int slot, int& origin) const override
    {
        origin = 2;
        return slot == core::kFactoryPresets + 2;
    }
};

host::Image Panel(const ui::Canvas& c)
{
    host::Image img((ui::kWidth + 2) * kScale, (ui::kHeight + 2) * kScale, kGap[0], kGap[1], kGap[2]);
    for(int y = 0; y < ui::kHeight; ++y)
        for(int x = 0; x < ui::kWidth; ++x)
        {
            const int x0 = (x + 1) * kScale, y0 = (y + 1) * kScale;
            img.Fill(x0, y0, x0 + kScale - 2, y0 + kScale - 2, c.Get(x, y) ? kOn : kOff);
        }
    return img;
}

void Blit(host::Image& dst, const host::Image& src, int x0, int y0)
{
    for(int y = 0; y < src.h; ++y)
        for(int x = 0; x < src.w; ++x)
            dst.Put(x0 + x, y0 + y, &src.rgb[(size_t(y) * size_t(src.w) + size_t(x)) * 3]);
}

// Caption text in the 6x8 font, 2x.
void Caption(host::Image& img, int x, int y, const char* s)
{
    const ui::Font& f = ui::kFont6x8;
    for(; *s; ++s, x += f.width * 2)
    {
        const int c = static_cast<unsigned char>(*s);
        if(c < 32 || c > 126)
            continue;
        const uint16_t* g = f.data + (c - 32) * f.height;
        for(int i = 0; i < f.height; ++i)
            for(int j = 0; j < f.width; ++j)
                if((g[i] << j) & 0x8000)
                    img.Fill(x + j * 2, y + i * 2, x + j * 2 + 1, y + i * 2 + 1, kCaption);
    }
}

struct Screen
{
    std::string name, caption;
    ui::Canvas  canvas;
};

class Rig
{
  public:
    Rig() : ui_(store_, host_)
    {
        store_.Defaults();
        store_.Set(core::ParamId::kDetail, 1); // every setting on the pages; DETAIL off has its own shots
        meters_.band_gr_db[0] = 4.5f;
        meters_.band_gr_db[1] = 2.0f;
        meters_.band_gr_db[2] = 6.0f;
        meters_.limiter_gr_db = 1.5f;
        meters_.trim_peak[0]  = 0.25f;
        meters_.trim_peak[1]  = 0.21f;
        meters_.out_peak[0]   = 0.5f;
        meters_.out_peak[1]   = 0.42f;
        meters_.cpu           = 0.41f;
        meters_.cpu_peak      = 0.56f;
    }

    void Do(Ev type, int steps = 0) { ui_.Input({type, steps}, now_ += 10); }
    // SHIFT + a left turn: HOME.
    void Home()
    {
        ui_.Shift(true);
        Do(Ev::kTurnLeft, 1);
        ui_.Shift(false);
    }
    // The page's block on or off (its first item, ON).
    void Block()
    {
        core::ParamId b;
        if(ui::BlockParam(ui_.CurrentPage(), b))
            store_.Edit(b, store_.Get(b) ? 0 : 1);
    }
    // Slow detents, one at a time (no acceleration).
    void Turn(int detents)
    {
        for(int i = 0; i < (detents > 0 ? detents : -detents); ++i)
            Do(Ev::kTurnRight, detents > 0 ? 1 : -1);
    }
    // Goes to page p and waits for the tab strip to go.
    void Page(core::Page p)
    {
        Turning(p);
        Wait(ui::Ui::kNavMs);
    }
    // Goes to page p with the left encoder, from HOME: the tab strip is up.
    void Turning(core::Page p)
    {
        Home();
        for(int i = 0; i < 20 && ui_.CurrentPage() != p; ++i)
            Do(Ev::kTurnLeft, 1);
    }
    // Clicks right until the item shows the parameter (any band) or action.
    void Item(ui::Action a, core::ParamId id = core::ParamId::kCount)
    {
        for(int i = 0; i < 20; ++i)
        {
            const ui::Item it = ui_.CurrentItem();
            if(it.action == a && (a != ui::Action::kParam || it.id == id))
                return;
            Do(Ev::kClickRight);
        }
    }
    void Band(int b)
    {
        Item(ui::Action::kBand);
        while(ui_.Band() != b)
            Do(Ev::kTurnRight, 1);
    }
    // 48 columns of LIMIT's history (5 s), as the mock-up draws them.
    void LimiterHistory()
    {
        for(int i = 0; i < 48; ++i)
        {
            const double sn         = std::sin(i * 0.55);
            meters_.limiter_gr_hold = static_cast<float>(1.2 + 3.0 * std::pow(sn, 8) + (i % 12 == 3 || i % 12 == 4 ? 2.5 : 0.0));
            ui::Canvas c;
            ui_.Draw(c, meters_, now_ += 104);
        }
    }
    void Knobs() { ui_.Knobs(meters_.knob, now_ += 33); }
    // Illustrative rolling targets (core::match::Targets), in each control's units.
    void Targets(bool on)
    {
        namespace mt = core::match;
        mt::Targets t;
        auto set = [&](int id, float v, bool measuring = false, bool reachable = true) {
            t.t[id].has       = on;
            t.t[id].value     = v;
            t.t[id].measuring = measuring;
            t.t[id].reachable = reachable;
        };
        set(mt::kTargetLow, -1.5f);
        set(mt::kTargetMid, 0.2f);
        set(mt::kTargetHigh, 2.0f);
        set(mt::kTargetTilt, -1.4f);
        set(mt::kTargetComp, 4.0f);
        set(mt::kTargetBalance, 1.0f, true);
        set(mt::kTargetLimit, 4.5f);
        set(mt::kTargetWidth, 1.25f);
        set(mt::kTargetIn, -6.0f);
        ui_.Targets(t);
    }
    void Wait(uint32_t ms) { now_ += ms; }
    // A spectrum, an average and a reference in R2, drawn at TILT 4.5 dB/oct and RANGE
    // 36 dB as tools/ux_mock.py's scope_live() and scope_ref() (0..1 of the plot height).
    void ScopeFrames(bool on)
    {
        static core::ScopeData d;
        for(int col = 0; col < core::ScopeData::kColumns; ++col)
        {
            const double f   = col / 127.0;
            const double oct = std::log2(core::ScopeColumnHz(col) / 1000.0);
            const double live = 0.62 + 0.25 * std::exp(-std::pow((f - 0.18) / 0.10, 2)) - 0.18 * f
                              + 0.035 * std::sin(col * 0.31) + 0.02 * std::sin(col * 0.77);
            const double avg = 0.62 + 0.25 * std::exp(-std::pow((f - 0.18) / 0.10, 2)) - 0.18 * f;
            const double ref = 0.60 + 0.20 * std::exp(-std::pow((f - 0.2) / 0.12, 2)) - 0.10 * f;
            d.live[col]      = static_cast<float>((live - 1.0) * 36.0 - 4.5 * oct);
            d.avg[col]       = static_cast<float>((avg - 1.0) * 36.0 - 4.5 * oct);
            d.ref[0][col]    = static_cast<int8_t>(std::lround(((ref - 1.0) * 36.0 - 4.5 * oct) * 2.0));
        }
        d.ref_valid[0] = on; // the target's spectrum: the scope's slot 0
        d.frames       = on ? 100 : 0;
        ui_.Scope(d);
    }
    void Shot(const char* name, const char* caption)
    {
        Screen s;
        s.name    = name;
        s.caption = caption;
        ui_.Draw(s.canvas, meters_, now_);
        shots_.push_back(s);
    }
    void BootShot(const char* name, uint32_t ms, const char* caption)
    {
        Screen s;
        s.name    = name;
        s.caption = caption;
        ui::Ui::DrawBoot(s.canvas, ms);
        shots_.push_back(s);
    }
    void SaverShot(const char* name, uint32_t ms, const char* caption)
    {
        Screen s;
        s.name    = name;
        s.caption = caption;
        ui::saver::Draw(s.canvas, ms);
        shots_.push_back(s);
    }

    core::ParamStore     store_;
    core::Meters         meters_;
    NullHost             host_;
    ui::Ui               ui_;
    uint32_t             now_ = 100000;
    std::vector<Screen>  shots_;
};
} // namespace

int main(int argc, char** argv)
{
    const std::string out = argc > 1 ? argv[1] : "build/screens";
    static Rig        r;
    using P = core::ParamId;

    r.store_.Set(P::kUiPreset, 3); // F3 PUNCH, edited
    r.store_.Set(P::kUiEdited, 1);
    // A clock on SYNC, as the mock-ups have it: 128 BPM, locked, beat 3 of the bar, the
    // last 12 pulses one each 4 px on CLOCK's panel.
    {
        core::ClockView& k = r.meters_.clock;
        k.state            = static_cast<uint8_t>(core::ClockState::kLocked);
        k.bpm              = 128.0f;
        k.beat             = 2;
        k.jitter_ms        = 0.3f;
        k.edges            = core::ClockView::kEdges;
        k.edge_ok          = 0xFFF;
        for(int i = 0; i < k.edges; ++i)
            k.edge_age[i] = static_cast<float>(i);
    }
    r.BootShot("splash-grow", 700, "Power-up splash, 0.7 s: the flower and the grass grow");
    r.BootShot("splash-gust", 1400, "Splash, 1.4 s: a gust, the pollen leaves the flower");
    r.BootShot("splash-word", 1870, "Splash, 1.87 s: the grains settle into POLLEN");
    r.BootShot("boot", ui::splash::kDurationMs, "Splash, 3.6 s: the last frame, then the page you left");
    r.SaverShot("saver", 21000, "Screen saver (SYSTEM SAVER): petals over a field of grass and daisies, panning");
    r.SaverShot("saver-gust", 13000, "Screen saver at a gust: the petals speed up, the grass leans over");
    r.Shot("home", "HOME, METERS (the glitch arrives in M6)");
    r.Do(Ev::kTurnRight, 1);
    r.Shot("home-big", "HOME, BIG view");
    r.Do(Ev::kTurnRight, 1);
    r.Targets(false);
    r.Shot("home-match-none", "HOME, MATCH view with no target: every row --");
    r.Targets(true);
    r.store_.Set(P::kTilt, -15); // TILT -1.5 dB: within 0.5 dB of its target
    r.Shot("home-match", "HOME, MATCH: how far each knob is from its target (tone left, dynamics and width right)");
    r.Targets(false);
    r.store_.Set(P::kTilt, 0);
    r.Do(Ev::kTurnRight, -2);
    r.ScopeFrames(true);

    r.Page(core::Page::kScope);
    r.store_.Set(P::kUiTarget, core::kTargetRef0 + 5); // the sixth built-in reference
    r.Shot("match-target", "MATCH: TARGET, a list of the built-in reference targets (the songs); a turn picks one");
    r.store_.Set(P::kUiTarget, 3);
    r.Shot("match-target-preset", "MATCH: TARGET from the loaded preset (F3 PUNCH's), outside the list");
    r.Item(ui::Action::kMatch);
    r.Do(Ev::kTurnRight, 2);
    r.Shot("match-match", "MATCH: MATCH, two turns of three (sets every BASE onto its target; one back undoes for 10 s)");
    r.Do(Ev::kTurnRight, -1);
    r.store_.Set(P::kUiTarget, 0);
    r.Item(ui::Action::kTarget);
    r.ScopeFrames(false); // the EQ shots before eq-scope are M3's, without the spectrum
    r.store_.Set(P::kBypass, 1);
    r.Shot("home-bypass", "HOME with BYPASS on");
    r.store_.Set(P::kBypass, 0);

    r.store_.Set(core::BandId(P::kCompChar, 1), 1); // MD FET
    r.store_.Set(core::BandId(P::kCompChar, 2), 2); // HI OPTO
    r.Page(core::Page::kComp);
    r.Band(1);
    r.Item(ui::Action::kParam, P::kCompThresh);
    r.Turn(-60); // -12 -> -18 dB
    r.meters_.band_gr_db[0] = 4.0f;
    r.meters_.band_gr_db[1] = 7.0f;
    r.meters_.band_gr_db[2] = 2.0f;
    r.Shot("comp", "COMP: mid band threshold; GR and character per band");
    r.Band(0);
    r.Item(ui::Action::kParam, P::kCompThresh);
    r.Turn(-100); // LO -22 dB
    r.Item(ui::Action::kParam, P::kCompChar);
    r.Do(Ev::kTurnRight, 2); // LO: VCA -> OPTO
    r.Shot("comp-char", "COMP: low band CHARACTER set to OPTO");
    r.store_.Set(core::BandId(P::kCompChar, 0), 0); // LO back to VCA
    const float attack[3] = {20.0f, 12.0f, 5.0f};
    for(int b = 0; b < 3; ++b)
        r.store_.Set(core::BandId(P::kCompAttack, b), core::ToRaw(core::BandId(P::kCompAttack, b), attack[b]));
    r.Band(3);
    r.Item(ui::Action::kParam, P::kCompAttack);
    r.Shot("comp-all", "COMP: BAND = ALL moves every band together");
    r.Block();
    r.Shot("comp-off", "COMP switched off (its first item, ON)");
    r.Block();

    r.Page(core::Page::kEq);
    r.store_.Set(P::kHpf, 38);       // 30 Hz
    r.store_.Set(P::kBellGain, -40); // -4 dB at 1 kHz
    r.store_.Set(P::kHighGain, 30);  // +3 dB at 7.9 kHz
    r.Item(ui::Action::kParam, P::kLowGain);
    r.Turn(35); // +3.5 dB at 100 Hz
    r.Shot("eq-plot", "EQ: the response, band handles (LOW edited) and the compressor's splits");
    r.Block();
    r.Shot("eq-plot-off", "EQ switched off: tag outlined, the response dotted");
    r.Block();
    r.ScopeFrames(true);
    r.Shot("eq-scope", "EQ over SCOPE's live spectrum (25% dither)");
    r.Targets(true);
    r.Shot("eq-targets", "TONE with targets: the target's spectrum dashed, the curve LOW/MID/HIGH/TILT ask for dotted");
    r.Targets(false);
    r.ScopeFrames(false);

    r.Page(core::Page::kSat);
    r.Item(ui::Action::kParam, P::kSatDrive);
    r.Do(Ev::kTurnRight, 3); // a fast turn: accelerated, 3 detents x 10 steps (0..48 dB)
    r.Turn(90);               // then slowly, to 12 dB
    r.Shot("sat-tape", "SAT: TAPE at 12 dB, its curve in the panel");
    r.store_.Set(P::kSatType, 1);
    r.Shot("sat-xfmr", "SAT: TRANSFORMER at 12 dB (asymmetric: even harmonics)");
    r.store_.Set(P::kSatType, 2);
    r.Shot("sat-tube", "SAT: TUBE at 12 dB");
    r.store_.Set(P::kSatType, 0);
    r.Block();
    r.Shot("sat-off", "SAT switched off: tag outlined, OFF in the panel");
    r.Block();

    r.Page(core::Page::kLimit);
    r.Item(ui::Action::kParam, P::kCeiling);
    r.LimiterHistory();
    r.Shot("limit-hist", "LIMIT: ceiling; the last 5 s of gain reduction in the panel");

    r.Page(core::Page::kCv);
    r.Item(ui::Action::kOut);
    r.Turn(2); // out 3
    r.Item(ui::Action::kParam, P::kCvSource);
    {
        // outs 1-4 gain reduction, 5 the glitch envelope, 6 random (the defaults)
        const float v[] = {1.8f, 3.2f, 0.9f, 2.4f, 0.0f, -2.1f};
        for(int o = 0; o < core::kNumCvOuts; ++o)
            r.meters_.cv_volts[o] = v[o];
    }
    r.Shot("cv", "CV: out 3's SOURCE; the six outs' voltages in the panel, the edited one underlined");
    for(float& v : r.meters_.cv_volts)
        v = 0.0f;

    // MIDI, and a CC learnt for K3's LOW
    {
        const auto cc = [&](int ch, int n, int v) {
            r.ui_.MidiMessage({static_cast<uint8_t>(0xB0 + ch - 1), static_cast<uint8_t>(n), static_cast<uint8_t>(v)}, r.now_);
        };
        core::ClockView&      k  = r.meters_.clock;
        const core::ClockView k0 = k;
        r.Page(core::Page::kMidi);
        k.midi = k.midi_on = true;
        cc(1, 23, 64);
        cc(1, 21, 101);
        r.Shot("midi", "MIDI: the channel; the last messages in the panel, and MIDI clock arriving");
        r.Item(ui::Action::kLearn);
        r.Do(Ev::kTurnRight, 1);
        r.Shot("midi-learn-on", "MIDI: LEARN on, waiting for a setting; LRN in every header");
        r.Page(core::Page::kEq);
        r.Item(ui::Action::kParam, P::kLowGain);
        const int32_t low = r.store_.Get(P::kLowGain);
        r.Do(Ev::kTurnRight, 1);
        r.store_.Set(P::kLowGain, low);
        r.Wait(ui::Ui::kNavMs);
        r.Shot("midi-learn", "MIDI learn: LOW touched on TONE, waiting for a CC");
        cc(1, 23, 64);
        r.Shot("midi-learned", "MIDI learn: the CC bound");
        r.Wait(ui::Ui::kNoticeMs);
        r.host_.learnt = 3;
        r.Page(core::Page::kMidi);
        r.Item(ui::Action::kClearLearn);
        r.Do(Ev::kTurnRight, 2);
        r.Shot("midi-clear", "MIDI: CLEAR LEARN, two turns of three");
        r.Do(Ev::kTurnRight, -2);
        r.Item(ui::Action::kParam, P::kMidiProgram);
        r.Shot("midi-pc", "MIDI: PRG CHANGE, what each program number loads");
        r.Page(core::Page::kClock);
        r.Item(ui::Action::kParam, P::kClockSource);
        r.Shot("clock-source", "CLOCK: SOURCE AUTO, following MIDI clock");
        k = k0;
        r.ui_.Track(r.meters_, r.now_);
    }

    r.Page(core::Page::kKnobs);
    r.Item(ui::Action::kParam, P::kSatDrive);
    {
        // panel order (core::kKnobSlots): K1-K8, L, R
        const float pos[] = {0.66f, 0.6f, 0.35f, 0.5f, 0.7f, 0.3f, 0.55f, 0.8f, 0.65f, 0.2f};
        static_assert(sizeof(pos) / sizeof(pos[0]) == core::Meters::kKnobs, "a position a knob");
        for(int k = 0; k < core::Meters::kKnobs; ++k)
            r.meters_.knob[k] = pos[k];
    }
    r.Shot("knobs", "KNOBS: K7's BASE; all ten knobs in the panel (G12), the edited one underlined");
    {
        const core::Meters defaults;
        for(int k = 0; k < core::Meters::kKnobs; ++k)
            r.meters_.knob[k] = defaults.knob[k];
    }

    r.Page(core::Page::kPresets);
    r.Item(ui::Action::kSlot);
    r.Shot("preset-load", "PRESETS: slot F3, the current preset");
    r.Item(ui::Action::kTakeWhat);
    r.Do(Ev::kTurnRight, 2);
    r.Shot("preset-take", "PRESETS: TAKE TARGET, LOAD brings only the preset's target");
    r.Do(Ev::kTurnRight, 1);
    r.Item(ui::Action::kSlot);
    r.Turn(8); // F3 -> U3
    r.Item(ui::Action::kSave);
    r.Do(Ev::kTurnRight, 2);
    r.Shot("preset-save", "PRESETS: SAVE to U3, two turns of three");
    r.Do(Ev::kTurnRight, -2);

    r.Page(core::Page::kClock);
    r.Item(ui::Action::kParam, P::kClockPpqn);
    r.store_.Set(P::kClockPpqn, 4); // 24
    r.meters_.clock.beat = 0;
    r.Shot("clock", "CLOCK: PPQN; the tempo, the jitter and the last pulses");
    r.meters_.clock.state = static_cast<uint8_t>(core::ClockState::kHold);
    r.meters_.clock.edges = 0;
    r.Item(ui::Action::kParam, P::kClockOut);
    r.Shot("clock-hold", "CLOCK in HOLD (no pulse for 2 s): the last tempo, the pips stopped; CLK OUT");
    r.Wait(ui::Ui::kNoticeMs); // CLOCK STOPPED (plan C6) went up with it
    r.meters_.clock.state = static_cast<uint8_t>(core::ClockState::kLocked);
    r.meters_.clock.edges = core::ClockView::kEdges;
    // the follow-ups to M5 (docs/plans/M5.md, C1-C6)
    r.Item(ui::Action::kParam, P::kBarLen);
    r.store_.Set(P::kBarLen, 7);
    r.meters_.clock.beat = 5;
    r.Shot("clock-barlen7", "CLOCK: BAR LEN 7, its beats on two rows of pips (beat 6 playing)");
    r.store_.Set(P::kBarLen, 4);
    r.meters_.clock.beat = 3;
    r.meters_.clock.delay_ms = 4.2f;
    r.Item(ui::Action::kParam, P::kClockDelay);
    r.Shot("clock-delay", "CLOCK: OUT DELAY AUTO, the audio's latency in use in the footer");
    r.Item(ui::Action::kParam, P::kClockDownbeat);
    r.store_.Set(P::kClockDownbeat, 1);
    r.meters_.clock.beat = 1;
    r.Shot("clock-downbeat", "CLOCK: DOWNBEAT +1, beat 1 a beat later than the lock put it; the lock's beat 3 playing");
    r.store_.Set(P::kClockDownbeat, 0);
    r.meters_.clock.state = static_cast<uint8_t>(core::ClockState::kNoClock);
    r.meters_.clock.bpm   = 120.0f;
    r.meters_.clock.beat  = 1;
    r.Item(ui::Action::kParam, P::kIntBpm);
    r.Shot("clock-int", "CLOCK with nothing patched: the internal tempo runs the grid, and the pips");
    r.Page(core::Page::kHome);
    const int32_t view = r.store_.Get(P::kUiHomeView);
    r.store_.Set(P::kUiHomeView, 0);
    r.Shot("home-int", "HOME on the internal tempo: INT beside it, the pips moving");
    r.meters_.clock.state = static_cast<uint8_t>(core::ClockState::kLocked);
    r.meters_.clock.bpm   = 128.0f;
    r.meters_.clock.beat  = 2;
    r.ui_.Track(r.meters_, r.now_);
    r.meters_.clock.state = static_cast<uint8_t>(core::ClockState::kHold);
    r.Shot("notice-clock", "The clock stopped: a notice, once; HOME's tempo reads HLD");
    r.Wait(ui::Ui::kNoticeMs);
    r.store_.Set(P::kUiHomeView, view);
    r.meters_.clock.state = static_cast<uint8_t>(core::ClockState::kLocked);
    r.store_.Set(P::kClockPpqn, 2);

    r.meters_.clock.beat = 1;

    // HOME's glitch box: playing, waiting; and the BIG view
    r.Page(core::Page::kHome);
    {
        const int32_t hv = r.store_.Get(P::kUiHomeView);
        r.store_.Set(P::kUiHomeView, 0);
        r.meters_.clock.beat     = 2;
        r.meters_.glitch.playing = true;
        r.meters_.glitch.type    = 1;
        r.meters_.glitch.repeat  = 3;
        r.Shot("home-glitch", "HOME while a ROLL plays: the box filled, its type and repeat count");
        r.meters_.glitch         = core::GlitchView{};
        r.meters_.glitch.waiting = true;
        r.meters_.glitch.wait    = 0.45f;
        r.store_.Set(P::kGlitchType, 1);
        r.Shot("home-waiting", "HOME: a FREEZE press waiting for QUANTISE's line (G11)");
        r.meters_.glitch         = core::GlitchView{};
        r.meters_.glitch.playing = true;
        r.meters_.glitch.type    = 1;
        r.meters_.glitch.repeat  = 3;
        r.store_.Set(P::kUiHomeView, 1);
        r.meters_.clock.beat = 3;
        r.Shot("home-big-glitch", "HOME, BIG view, a ROLL playing: tempo, GRID and the glitch from across a stage");
        r.meters_.glitch = core::GlitchView{};
        r.store_.Set(P::kGlitchType, 0);
        r.store_.Set(P::kUiHomeView, hv);
    }

    // the glitch knobs' touch views (K1, K2) and IN's (mini L)
    r.store_.Set(P::kUiHomeView, 0);
    r.meters_.clock.beat = 1;
    {
        struct Touch
        {
            int         slot;
            float       pos;
            const char *name, *caption;
        };
        const Touch touches[] = {
            {core::kK1, 0.66f, "touch-type", "Touch view: K1 scans the ten types; the bar cut into ten"},
            {core::kK2, 0.6f, "touch-variation", "Touch view: K2 VARIATION, what it does to the type (G6)"},
            {core::kMiniL, 0.5f, "touch-in", "Touch view: mini L, IN at -18.5 dB (unity at 80%, OFF at the bottom)"},
        };
        for(const Touch& t : touches)
        {
            r.Knobs();
            r.meters_.knob[t.slot] = t.pos;
            r.Knobs();
            r.Shot(t.name, t.caption);
            r.Do(Ev::kClickRight); // an encoder ends it
            r.meters_.knob[t.slot] = core::kNeutral[t.slot];
            r.Knobs();
            r.Do(Ev::kClickRight);
        }
    }
    r.store_.Set(P::kUiHomeView, 0);

    r.Page(core::Page::kSystem);
    r.Item(ui::Action::kParam, P::kBrightness);
    r.Shot("system", "SYSTEM: brightness; CPU now and peak in the panel");
    r.Item(ui::Action::kInitAll);
    r.Do(Ev::kTurnRight, 2);
    r.Shot("system-init", "SYSTEM: INIT ALL, two turns of three");
    r.Do(Ev::kTurnRight, -2);
    r.Item(ui::Action::kVersion);
    r.Shot("system-version", "SYSTEM: version");

    r.Page(core::Page::kHome);
    r.store_.Set(P::kSatDrive, 0); // BASE 0 dB (the SAT shot left it at 12)
    r.Knobs();
    r.meters_.knob[core::kK7] = 0.55f; // K7 by hand
    r.Knobs();
    r.Shot("touch-knob", "Touch view: K7 turned to 55% (SAT DRIVE's BASE 0 dB)");
    r.Do(Ev::kClickRight); // an encoder ends it
    r.meters_.knob[core::kK7] = core::kNeutral[core::kK7];
    r.Knobs();
    r.Wait(ui::Ui::kTouchMs);

    // SHIFT (the left encoder held, TARGETS.md): the header, then SHIFT + K3's touch view
    r.ui_.Shift(true);
    r.Shot("shift-home", "SHIFT held on HOME: outlined in the header, in the preset's place");
    r.Knobs();
    r.store_.Set(P::kHpf, 38); // where the shift layer takes HPF as K3 turns
    r.meters_.knob[core::kK3] = 0.62f;
    r.Knobs();
    r.Shot("shift-touch", "SHIFT + K3: the touch view shows HPF, the shift parameter (30 Hz)");
    r.ui_.Shift(false);
    r.Do(Ev::kClickRight);
    r.meters_.knob[core::kK3] = core::kNeutral[core::kK3];
    r.Knobs();
    r.Do(Ev::kClickRight);
    r.store_.Set(P::kHpf, core::Def(P::kHpf).def);

    // the touch views with a target (MATCH.md, Touch view with a target)
    {
        struct Touch
        {
            int         slot;
            float       pos;
            bool        shift;
            const char *name, *caption;
        };
        const Touch touches[] = {
            {core::kMiniR, 0.05f, false, "touch-limit", "Mini R LIMIT with a target: the tick, the way to go dithered"},
            {core::kK3, 0.6f, false, "touch-low", "K3 LOW at +5.9 dB: its target -1.5 dB, left of the knob"},
            {core::kK6, 0.2f, false, "touch-comp", "K6 COMP: 3.2 dB less drive gives the preset's gain reduction"},
            {core::kK8, 0.55f, false, "touch-width", "K8 WIDTH: the target's side-to-mid as a width"},
            {core::kK5, 0.6f, true, "touch-tilt-match", "SHIFT + K5 TILT: on its target, MATCH"},
            {core::kK6, 0.3f, true, "touch-measuring", "SHIFT + K6 BALANCE: still measuring, the tick hollow"},
        };
        r.Targets(true);
        for(const Touch& t : touches)
        {
            r.ui_.Shift(t.shift);
            r.Knobs();
            r.meters_.knob[t.slot] = t.pos;
            r.Knobs();
            r.Shot(t.name, t.caption);
            r.Do(Ev::kClickRight); // an encoder ends it
            r.meters_.knob[t.slot] = core::kNeutral[t.slot];
            r.Knobs();
            r.Do(Ev::kClickRight);
            r.ui_.Shift(false);
        }
        // a target past the knob's travel: LIMIT's BASE already above it
        r.store_.Set(P::kLimDrive, 110);
        r.Knobs();
        r.meters_.knob[core::kMiniR] = 0.1f;
        r.Knobs();
        r.Shot("touch-under-base", "Mini R: the target under the knob's reach (BASE 11 dB): the BASE it needs");
        r.Do(Ev::kClickRight);
        r.meters_.knob[core::kMiniR] = core::kNeutral[core::kMiniR];
        r.Knobs();
        r.Do(Ev::kClickRight);
        r.store_.Set(P::kLimDrive, core::Def(P::kLimDrive).def);
        r.Targets(false);
    }

    r.ui_.Notice("U3 SAVED", r.now_);
    r.Shot("notice", "A notice over HOME");
    r.Wait(ui::Ui::kNoticeMs);

    // the page tab strip, for 1.5 s after the left encoder turns
    r.Turning(core::Page::kComp);
    r.Shot("tabs-comp", "Turning the left encoder: the ring in the header, a dot per page on row 9 (COMP, 5 of 10)");
    r.Do(Ev::kTurnLeft, 1);
    r.Block();
    r.Shot("tabs-sat-off", "One turn on, SAT switched off: its tag outlined in the strip too");
    r.Block();
    r.Turning(core::Page::kEq);
    r.Shot("tabs-eq", "The strip over EQ; the item position (3/10) in the plot's corner");
    r.Turning(core::Page::kScope);
    r.Shot("tabs-scope", "The strip over MATCH's header");
    r.store_.Set(P::kUiHomeView, 0);
    r.Do(Ev::kTurnLeft, -1);
    r.Shot("tabs-home", "Back on HOME: the strip on its top row, no rule (the meters start at row 8); SYS before it");
    r.Wait(ui::Ui::kNavMs);

    r.store_.Set(P::kDebugPage, 1);
    r.Page(core::Page::kDebug);
    r.meters_.cpu      = 0.41f;
    r.meters_.cpu_peak = 0.65f;
    {
        const float now[5] = {0.004f, 0.031f, 0.210f, 0.090f, 0.061f}, pk[5] = {0.006f, 0.040f, 0.252f, 0.101f, 0.070f};
        for(int i = 0; i < 5; ++i)
        {
            r.meters_.stage_cpu[i]  = now[i];
            r.meters_.stage_peak[i] = pk[i];
        }
    }
    r.ui_.SetDebug(4800, 0);
    r.Wait(2000); // past the notice
    r.Shot("debug", "DEBUG (SYSTEM -> DEBUG PAGE ON): each stage's CPU now / peak, frame time, overload level");

    // DETAIL off (the default, TARGETS.md): COMP lists what you'd choose, 7 items. Last, as
    // DETAIL moves each page's item
    r.store_.Set(P::kDetail, 0);
    r.Page(core::Page::kComp);
    r.Band(1);
    r.Item(ui::Action::kParam, P::kCompRatio);
    r.Shot("comp-creative", "COMP with DETAIL off: ON, BAND, CHAR, RATIO, ATTACK, RELEASE, STEREO (RATIO 4 of 7)");

    const int   cell_w = (ui::kWidth + 2) * kScale + 20, cell_h = (ui::kHeight + 2) * kScale + 40;
    const int   rows   = int(r.shots_.size() + 1) / 2;
    host::Image all(2 * cell_w + 20, rows * cell_h + 20, kBg[0], kBg[1], kBg[2]);
    int written        = 0;
    for(size_t i = 0; i < r.shots_.size(); ++i)
    {
        const Screen& s   = r.shots_[i];
        host::Image   img = Panel(s.canvas);
        written += host::WritePng((out + "/" + s.name + ".png").c_str(), img) ? 1 : 0;
        const int x = 20 + int(i % 2) * cell_w, y = 20 + int(i / 2) * cell_h;
        Blit(all, img, x, y);
        Caption(all, x, y + img.h + 6, s.caption.c_str());
    }
    written += host::WritePng((out + "/all.png").c_str(), all) ? 1 : 0;
    std::printf("wrote %d screens to %s\n", written, out.c_str());
    return written == int(r.shots_.size()) + 1 ? 0 : 1;
}
