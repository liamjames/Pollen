// MIDI (core/midi.h, core/clock_source.h; ROADMAP M7 part 2): the parser, a CC's value on every
// parameter, the default and learnt maps, saving them, program change, MIDI clock and the
// song's place, and a dense CC stream through the engine.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
#include <vector>
#include "core/boot.h"
#include "core/clock_source.h"
#include "core/engine_map.h"
#include "core/midi.h"
#include "core/settings.h"
#include "fake_flash.h"
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen;
using namespace pollen::core;
using midi::Message;
using test::FakeFlash;

namespace
{
constexpr double kFs = 48000.0;

std::vector<Message> Parse(const std::vector<int>& bytes)
{
    midi::Parser         p;
    std::vector<Message> out;
    Message              m;
    for(const int b : bytes)
        if(p.Byte(static_cast<uint8_t>(b), m))
            out.push_back(m);
    return out;
}
bool Is(const Message& m, int s, int a, int b) { return m.status == s && m.a == a && m.b == b; }

ParamStore& Store()
{
    static ParamStore s;
    s.Defaults();
    return s;
}
Message Cc(int channel, int cc, int v)
{
    return Message{static_cast<uint8_t>(0xB0 | (channel - 1)), static_cast<uint8_t>(cc), static_cast<uint8_t>(v)};
}
} // namespace

TEST(midi_parser_reads_streams)
{
    // running status; a clock inside a message and between running-status messages
    auto m = Parse({0xB0, 21, 100, 21, 101, 0xF8, 22, 0xF8, 5});
    CHECK(m.size() == 5 && Is(m[0], 0xB0, 21, 100) && Is(m[1], 0xB0, 21, 101) && m[2].status == 0xF8 && m[3].status == 0xF8
          && Is(m[4], 0xB0, 22, 5));
    // one data byte; the running status carries
    m = Parse({0xC3, 7, 8, 0xD3, 60});
    CHECK(m.size() == 3 && Is(m[0], 0xC3, 7, 0) && Is(m[1], 0xC3, 8, 0) && Is(m[2], 0xD3, 60, 0));
    // SysEx skipped, its data too, with a clock inside; the running status doesn't survive it
    m = Parse({0xB0, 21, 1, 0xF0, 0x7E, 21, 0xF8, 99, 0xF7, 21, 2, 0xB0, 21, 3});
    CHECK(m.size() == 3 && Is(m[0], 0xB0, 21, 1) && m[1].status == 0xF8 && Is(m[2], 0xB0, 21, 3));
    // SysEx cut off by a new status (a cable pulled); a stream joined half-way
    m = Parse({0xF0, 1, 2, 0x91, 60, 127});
    CHECK(m.size() == 1 && Is(m[0], 0x91, 60, 127));
    m = Parse({64, 12, 0xB1, 1, 2});
    CHECK(m.size() == 1 && Is(m[0], 0xB1, 1, 2));
    // the song position, and nothing running on after it
    m = Parse({0xF2, 16, 1, 16, 1, 0xFB, 0xFA, 0xFC});
    CHECK(m.size() == 4 && Is(m[0], 0xF2, 16, 1) && m[1].status == 0xFB && m[2].status == 0xFA && m[3].status == 0xFC);
    // a message cut short by another
    m = Parse({0xB0, 21, 0xB0, 22, 9});
    CHECK(m.size() == 1 && Is(m[0], 0xB0, 22, 9));

    // a million random bytes: only whole messages, their data always 7-bit
    std::mt19937 rng(1);
    midi::Parser p;
    Message      x;
    int          n = 0, bad = 0;
    for(int i = 0; i < 1000000; ++i)
        if(p.Byte(static_cast<uint8_t>(rng() & 255u), x))
        {
            ++n;
            bad += x.status < 0x80 || x.a > 127 || x.b > 127 ? 1 : 0;
        }
    METRIC("a million random bytes: %d messages, %d malformed", n, bad);
    CHECK(bad == 0);
}

TEST(midi_cc_spans_every_parameter)
{
    int controlled = 0, wrong = 0;
    for(int i = 0; i < kNumParams; ++i)
    {
        const auto      id = static_cast<ParamId>(i);
        const ParamDef& d  = Def(id);
        if(!MidiControls(id))
            continue;
        ++controlled;
        bool ok = CcRaw(id, 0) == d.min && CcRaw(id, 127) == d.max;
        for(int v = 1; v < 128; ++v)
            ok = ok && CcRaw(id, v) >= CcRaw(id, v - 1);
        if(d.curve == Curve::kEnum) // every choice can be reached
        {
            std::vector<bool> hit(static_cast<size_t>(d.max - d.min + 1));
            for(int v = 0; v < 128; ++v)
                hit[static_cast<size_t>(CcRaw(id, v) - d.min)] = true;
            ok = ok && std::find(hit.begin(), hit.end(), false) == hit.end();
        }
        else
            ok = ok && CcRaw(id, 64) == d.min + (d.max - d.min) / 2;
        wrong += ok ? 0 : 1;
        CHECK_MSG(ok, "%s", d.name);
    }
    CHECK(CcRaw(ParamId::kLowGain, 64) == 0 && CcRaw(ParamId::kWidth, 64) == 100); // the centre is the centre
    CHECK(CcRaw(ParamId::kBypass, 63) == 0 && CcRaw(ParamId::kBypass, 64) == 1);
    METRIC("CC 0-127 spans %d parameters end to end, rising, 64 the middle; %d wrong", controlled, wrong);
}

TEST(midi_default_map)
{
    int  dup = 0;
    bool seen[128] = {};
    for(const CcDefault& d : kDefaultCc)
    {
        dup += seen[d.cc] ? 1 : 0;
        seen[d.cc] = true;
        CHECK(MidiControls(d.id) && DefaultCc(d.cc) == d.id);
    }
    CHECK(dup == 0);
    // CC 21-30: the knobs, in panel order
    for(int k = 0; k < kNumKnobSlots; ++k)
        CHECK(kDefaultCc[k].cc == 21 + k && kDefaultCc[k].id == kKnobSlots[k].id);
    // the reserved ones: bank select, data entry, sustain, RPN / NRPN, channel mode
    for(const int cc : {0, 6, 32, 38, 64, 96, 97, 98, 99, 100, 101})
        CHECK(!seen[cc]);
    for(int cc = 120; cc < 128; ++cc)
        CHECK(!seen[cc]);
    // every setting a preset holds that a page or knob shows has a CC of its own
    int missing = 0;
    for(int i = 0; i < kNumParams; ++i)
        if((Def(i).flags & flag::kPreset) && MidiControls(static_cast<ParamId>(i)))
        {
            bool has = false;
            for(const CcDefault& d : kDefaultCc)
                has = has || d.id == static_cast<ParamId>(i);
            missing += has ? 0 : 1;
        }
    METRIC("default map: %d CCs, %d clashes; %d preset settings without one", kNumDefaultCc, dup, missing);
    CHECK(missing == 0);
    // numbers controllers are set up against: never move them
    CHECK(DefaultCc(27) == ParamId::kSatDrive && DefaultCc(42) == ParamId::kEqOn && DefaultCc(50) == ParamId::kCompOn
          && DefaultCc(86) == ParamId::kSatMix && DefaultCc(103) == ParamId::kBypass && DefaultCc(110) == ParamId::kDebugPage);
}

TEST(midi_learnt_map)
{
    static MidiMap m;
    CHECK(m.Count() == 0 && m.Find(0, 21) == ParamId::kCount);
    CHECK(m.Learn(0, 21, ParamId::kSatDrive) && m.Learn(0, 22, ParamId::kSatDrive)); // two CCs, one parameter
    CHECK(m.Learn(1, 21, ParamId::kTilt));                                           // the same CC on another channel
    CHECK(m.Find(0, 21) == ParamId::kSatDrive && m.Find(0, 22) == ParamId::kSatDrive && m.Find(1, 21) == ParamId::kTilt
          && m.Count() == 3);
    CHECK(m.Learn(0, 21, ParamId::kHpf) && m.Find(0, 21) == ParamId::kHpf && m.Count() == 3); // learnt again: moved
    // what can't be learnt: channel mode, UI state, MIDI's own settings
    CHECK(!m.Learn(0, 120, ParamId::kHpf) && !m.Learn(0, 5, ParamId::kUiPage) && !m.Learn(0, 5, ParamId::kMidiChannel)
          && !m.Learn(0, 5, ParamId::kCount) && m.Count() == 3);
    // every parameter MIDI may drive can be learnt, 64 at a time; then full, but moving still works
    int learnt = 0, want = 0;
    m.Clear();
    for(int i = 0; i < kNumParams; ++i)
        if(MidiControls(static_cast<ParamId>(i)))
        {
            if(m.Count() == MidiMap::kSize)
                m.Clear();
            ++want;
            learnt += m.Learn(15, want % 120, static_cast<ParamId>(i)) && m.Find(15, want % 120) == static_cast<ParamId>(i);
        }
    m.Clear();
    for(int k = 0; k < MidiMap::kSize; ++k)
        CHECK(m.Learn(3, k, ParamId::kHpf));
    CHECK(!m.Learn(3, 100, ParamId::kHpf) && m.Learn(3, 63, ParamId::kTilt) && m.Count() == MidiMap::kSize);
    METRIC("learn: %d of %d parameters; the map holds %d", learnt, want, m.Count());
    CHECK(learnt == want);
    m.Clear();
    CHECK(m.Count() == 0);
}

TEST(midi_messages_drive_the_store)
{
    ParamStore&   s = Store();
    static MidiIn in;
    in.map.Clear();
    in.Handle(Cc(1, 27, 127), s); // K7's CC: DRIVE's BASE, as an edit
    CHECK(s.Get(ParamId::kSatDrive) == Def(ParamId::kSatDrive).max && s.Get(ParamId::kUiEdited) == 1 && s.Edits() == 1);
    in.Handle(Cc(2, 27, 0), s); // another channel
    CHECK(s.Get(ParamId::kSatDrive) == Def(ParamId::kSatDrive).max);
    s.Set(ParamId::kMidiChannel, MidiIn::kOmni);
    in.Handle(Cc(2, 27, 0), s);
    CHECK(s.Get(ParamId::kSatDrive) == 0);
    s.Set(ParamId::kMidiChannel, 0);
    // learnt: on its own channel whatever CHANNEL says, instead of the default
    in.map.Learn(8, 27, ParamId::kTilt);
    in.map.Learn(0, 23, ParamId::kSatMix);
    in.Handle(Cc(9, 27, 127), s);
    in.Handle(Cc(1, 23, 0), s);
    CHECK(s.Get(ParamId::kTilt) == 120 && s.Get(ParamId::kSatMix) == 0 && s.Get(ParamId::kLowGain) == 0);
    // while learn waits, CCs move nothing but still show
    Message m;
    while(in.Next(m)) {}
    in.Learning(true);
    in.Handle(Cc(9, 27, 0), s);
    CHECK(s.Get(ParamId::kTilt) == 120 && in.Next(m) && Is(m, 0xB8, 27, 0) && !in.Next(m));
    in.Learning(false);
    // all-notes-off and friends (CC 120-127) are nobody's
    const uint32_t edits = s.Edits();
    for(int cc = 120; cc < 128; ++cc)
        in.Handle(Cc(1, cc, 0), s);
    in.Handle(Message{0x90, 60, 100}, s);
    CHECK(s.Edits() == edits);
    // program change: on the channel, with PROG CHANGE on; the last one counts, once
    CHECK(in.TakeProgram() == -1);
    in.Handle(Message{0xC1, 4, 0}, s);
    CHECK(in.TakeProgram() == -1);
    in.Handle(Message{0xC0, 4, 0}, s);
    in.Handle(Message{0xC0, 2, 0}, s);
    CHECK(in.TakeProgram() == 2 && in.TakeProgram() == -1);
    s.Set(ParamId::kMidiProgram, 0);
    in.Handle(Message{0xC0, 4, 0}, s);
    CHECK(in.TakeProgram() == -1);
}

TEST(midi_map_is_saved_with_the_rig)
{
    static FakeFlash f;
    static MidiMap   a, b;
    f = FakeFlash();
    ParamSet p;
    p.Defaults();
    a.Learn(0, 7, ParamId::kOutput);
    a.Learn(9, 74, BandId(ParamId::kCompThresh, 2));
    {
        static Storage<FakeFlash> s(f);
        ParamSet                  cur;
        s.Boot(cur, nullptr, &b);
        CHECK(b.Count() == 0);
        CHECK(s.SaveSettings(p, nullptr, &a) && s.SavePreset(3, p, 0));
    }
    f.PowerUp();
    Storage<FakeFlash> s(f);
    ParamSet           cur;
    CHECK(PowerUp(s, false, cur, nullptr, &b).from == BootFrom::kLast);
    CHECK(b.Count() == 2 && b.Find(0, 7) == ParamId::kOutput && b.Find(9, 74) == BandId(ParamId::kCompThresh, 2));
    CHECK(s.LoadPreset(3, cur) && b.Count() == 2); // a preset leaves it alone
    // full, with a target: it fits, and comes back
    b.Clear();
    for(int k = 0; k < MidiMap::kSize; ++k)
        b.Learn(k % 16, k, ParamId::kHpf);
    Target t;
    t.valid = true;
    CHECK(s.SaveSettings(p, &t, &b));
    f.PowerUp();
    Storage<FakeFlash> s2(f);
    CHECK(s2.Boot(cur, &t, &a) == BootState::kRestored && a.Count() == MidiMap::kSize && t.valid);
    int same = 0;
    for(int k = 0; k < MidiMap::kSize; ++k)
        same += a.Word(k) == b.Word(k) ? 1 : 0;
    CHECK(same == MidiMap::kSize);
    // a reader that doesn't ask for it (v0.4) still gets the settings
    CHECK(s2.Boot(cur, &t) == BootState::kRestored);
    // an entry for a parameter this firmware hasn't got (saved by a later one) is dropped
    a.Load(0, 0x80150000u | 5000u);
    CHECK(a.Word(0) == 0);
    // safe boot: none; one saved without a map: none
    CHECK(PowerUp(s2, true, cur, nullptr, &a).from == BootFrom::kSafe && a.Count() == 0);
    CHECK(s2.SaveSettings(p) && s2.Boot(cur, nullptr, &b) == BootState::kRestored && b.Count() == 0);
}

TEST(midi_autosave_under_an_endless_stream)
{
    // edits that never pause for 3 s: a save every 5 minutes all the same
    Autosave a;
    a.Reset(0);
    int saves = 0;
    for(uint32_t ms = 0; ms < 3600000; ms += 10)
        if(a.Tick(ms, ms / 10 + 1))
        {
            ++saves;
            a.Saved();
        }
    METRIC("an hour of CCs every 10 ms: %d saves", saves);
    CHECK(saves >= 11 && saves <= 12);
}

// ---- clock

namespace
{
// Runs MIDI clock (and SYNC pulses) through ClockInput: every event in time order, Advance
// once a 48-sample block.
struct Ev
{
    double t;
    int    kind; // a status byte, 0 a SYNC rise, or 1000 + a song position
};
struct ClockRig
{
    ClockInput       in;
    ClockOut         out;
    std::vector<Ev>  ev;
    size_t           at  = 0;
    double           now = 0;
    bool             gate = false;
    std::vector<double> rises; // Clock L at 1/4
    ClockRig() { in.Init(kFs, 120.0, 4); }

    // MIDI clocks at bpm from `from` to `to` seconds, each up to jitter ms late.
    void Clocks(double bpm, double from, double to, double jitter_ms = 0.0, unsigned seed = 1)
    {
        std::mt19937                           rng(seed);
        std::uniform_real_distribution<double> u(0.0, jitter_ms * 48.0);
        for(double t = from * kFs; t < to * kFs; t += 60.0 * kFs / (bpm * 24.0))
            ev.push_back({t + (jitter_ms > 0 ? u(rng) : 0.0), midi::kClock});
    }
    void Pulses(double bpm, double from, double to)
    {
        for(double t = from * kFs; t < to * kFs; t += 60.0 * kFs / (bpm * 4.0))
            ev.push_back({t, 0});
    }
    void To(double seconds)
    {
        std::stable_sort(ev.begin() + static_cast<long>(at), ev.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });
        for(; now < seconds * kFs; now += 48.0)
        {
            for(; at < ev.size() && ev[at].t <= now; ++at)
                switch(ev[at].kind)
                {
                    case 0: in.Sync(ev[at].t); break;
                    case midi::kClock: in.MidiClock(ev[at].t); break;
                    case midi::kStart: in.MidiStart(); break;
                    case midi::kContinue: in.MidiContinue(); break;
                    case midi::kStop: in.MidiStop(); break;
                    default: in.MidiSongPosition(ev[at].kind - 1000); break;
                }
            in.Advance(now);
            const bool g = out.Process(in.tracker, now, ClockDiv::kQuarter, 4, 0.0);
            if(g && !gate)
                rises.push_back(now / kFs);
            gate = g;
        }
    }
    double Beat(double seconds) const { return in.tracker.BarBeatAt(seconds * kFs); }
};
} // namespace

TEST(midi_clock_locks_and_start_places_the_bar)
{
    ClockRig r;
    // a DAW: clocks always running (1 ms of USB jitter), Start at 5 s just before a clock
    // that isn't on the beat the lock counted from
    const double p = 60.0 / (128.0 * 24.0);
    r.Clocks(128.0, 0.1, 30.0, 1.0);
    double lock = -1;
    for(double t = 0.0; t < 4.0; t += 0.001)
    {
        r.To(t);
        if(lock < 0 && r.in.tracker.State() == ClockState::kLocked)
            lock = t - 0.1;
    }
    CHECK(r.in.OnMidi() && r.in.MidiArriving(r.now) && !r.in.SyncArriving(r.now));
    const double t0 = 0.1 + 251 * p; // the song's first clock: 251 = 10 beats and 11 clocks
    r.ev.push_back({(t0 - 0.004) * kFs, midi::kStart});
    r.To(20.0);
    const double off = r.Beat(t0) - std::round(r.Beat(t0) / 4) * 4;
    const double bpm = r.in.tracker.Bpm();
    METRIC("MIDI clock, 128 BPM, 1 ms jitter: locked in %.0f ms (%.2f beats), %.2f BPM; Start's first clock is beat %.3f "
           "of the bar 15 s on (%.2f ms off), strays %u",
           lock * 1000, lock * 128 / 60, bpm, off, off * 60000 / 128, r.in.tracker.Strays());
    CHECK(lock > 0 && lock * 128 / 60 < 2.0);
    CHECK(std::fabs(off) * 60000 / 128 < 1.5 && std::fabs(bpm - 128.0) < 0.2);
    // Clock L at 1/4 fires on that clock and once a beat from it
    int  n = 0;
    bool on_start = false;
    for(const double x : r.rises)
    {
        on_start = on_start || std::fabs(x - t0) < 0.003;
        n += x > t0 - 0.003 && x < t0 + 60.0 / 128.0 * 8 - 0.01 ? 1 : 0;
    }
    CHECK(on_start && n == 8);
}

TEST(midi_clock_stop_continue_and_song_position)
{
    ClockRig     r;
    const double p = 60.0 / (100.0 * 24.0);
    // clocks only while playing: Start at 1 s, Stop after 60 clocks (2.5 beats)
    r.ev.push_back({(1.0 - 0.001) * kFs, midi::kStart});
    r.Clocks(100.0, 1.0, 1.0 + 59.5 * p);
    r.ev.push_back({(1.0 + 59.7 * p) * kFs, midi::kStop});
    r.To(2.4);
    CHECK(r.in.tracker.State() == ClockState::kLocked);
    CHECK(std::fabs(r.Beat(1.0 + 48 * p) - 2.0) < 0.01);
    r.To(8.0);
    CHECK(r.in.tracker.State() == ClockState::kHold && std::fabs(r.in.tracker.Bpm() - 100.0) < 0.1); // the tempo holds
    // Continue at 9 s: the next clock is the 61st, beat 2.5
    r.ev.push_back({9.0 * kFs, midi::kContinue});
    r.Clocks(100.0, 9.01, 12.0);
    r.To(11.0);
    const double cont = r.Beat(9.01);
    // a DAW started at bar 9, beat 2 (a song position of 132 sixteenths): beat 33 of the song
    r.ev.push_back({12.1 * kFs, midi::kStop});
    r.ev.push_back({12.2 * kFs, 1000 + 132});
    r.ev.push_back({12.3 * kFs, midi::kContinue});
    r.Clocks(100.0, 12.31, 16.0);
    r.To(15.0);
    const double spp = r.Beat(12.31);
    METRIC("MIDI Continue after 60 clocks: the next is beat %.3f (2.5); a song position of 132: beat %.3f (33)", cont, spp);
    CHECK(std::fabs(cont - 2.5) < 0.02 && std::fabs(spp - 33.0) < 0.02);
    CHECK(r.in.tracker.BeatInBar(12.4 * kFs, 4) == 1); // bar 9, beat 2
}

TEST(midi_clock_and_sync_share_the_tracker)
{
    // AUTO: SYNC at 4 PPQN and 120 BPM, then MIDI clock at 140 arrives too and is followed;
    // it stops, and SYNC takes over again 2 s later. No tap or stray in between.
    ClockRig r;
    r.Pulses(120.0, 0.1, 40.0);
    r.Clocks(140.0, 10.0, 20.0);
    r.To(9.0);
    CHECK(!r.in.OnMidi() && std::fabs(r.in.tracker.Bpm() - 120.0) < 0.1);
    r.To(10.5);
    CHECK(r.in.OnMidi() && r.in.tracker.State() == ClockState::kLocked);
    r.To(19.0);
    CHECK(std::fabs(r.in.tracker.Bpm() - 140.0) < 0.1 && r.in.SyncArriving(r.now));
    double back = -1;
    for(double t = 20.0; t < 30.0; t += 0.01)
    {
        r.To(t);
        if(back < 0 && !r.in.OnMidi() && r.in.tracker.State() == ClockState::kLocked)
            back = t - 20.0;
    }
    METRIC("AUTO: MIDI clock stops with a clock on SYNC: locked to SYNC %.2f s later at %.1f BPM", back, r.in.tracker.Bpm());
    CHECK(back > 1.9 && back < 3.5 && std::fabs(r.in.tracker.Bpm() - 120.0) < 0.1 && r.in.tracker.Taps() == 0);

    // SOURCE SYNC ignores MIDI, SOURCE MIDI ignores SYNC
    for(const bool midi_only : {false, true})
    {
        ClockRig q;
        q.in.SetSource(midi_only ? ClockSource::kMidi : ClockSource::kSync);
        q.Pulses(120.0, 0.1, 8.0);
        q.Clocks(140.0, 0.1, 8.0);
        q.To(7.0);
        CHECK(q.in.OnMidi() == midi_only && std::fabs(q.in.tracker.Bpm() - (midi_only ? 140.0 : 120.0)) < 0.1);
    }
    // MIDI clock gone, taps on SYNC set the tempo again
    ClockRig q;
    q.Clocks(140.0, 0.1, 4.0);
    for(int k = 0; k < 5; ++k)
        q.ev.push_back({(8.0 + 0.6 * k) * kFs, 0});
    q.To(10.5);
    CHECK(q.in.tracker.Taps() > 0 && std::fabs(q.in.tracker.Bpm() - 100.0) < 0.5);
}

TEST(midi_dense_cc_stream_is_click_free)
{
    // A CC a millisecond (all the wire can carry), each sweeping up and down 4 times a second,
    // through MidiIn, the engine map and the engine, on a 300 Hz tone. The residual above
    // 6 kHz against the same setting held at each end.
    static ParamStore s;
    static MidiIn     in;
    const ParamId     ids[] = {ParamId::kLowGain, ParamId::kBellFreq, ParamId::kHighGain, ParamId::kHpf,    ParamId::kTilt,
                               ParamId::kCompDrive, BandId(ParamId::kCompThresh, 1), ParamId::kWidth, ParamId::kOutput};
    auto play = [&](ParamId id, int cc, int mode) { // 0 held at the bottom, 1 at the top, 2 swept
        s.Defaults();
        s.Set(ParamId::kMidiChannel, 0);
        s.Set(ParamId::kSatMix, 0);
        s.Set(id, CcRaw(id, mode == 1 ? 127 : 0));
        static Engine e;
        e.Init();
        ParamSet   p;
        KnobInputs k;
        s.Snapshot(p);
        e.Set(ToEngine(p, k));
        e.Snap();
        std::vector<float> l = run::SoftTone(300, 0.2, 48000), r = run::SoftTone(300, 0.17, 48000);
        EngineMeters       m;
        for(int b = 0; b < 1000; ++b)
        {
            if(mode == 2 && b >= 100)
            {
                const int x = (b - 100) % 254;
                in.Handle(Cc(1, cc, x < 127 ? x : 254 - x), s);
                s.Snapshot(p);
                e.Set(ToEngine(p, k));
            }
            float*       io[2]  = {&l[static_cast<size_t>(b) * 48], &r[static_cast<size_t>(b) * 48]};
            const float* cio[2] = {io[0], io[1]};
            e.Process(cio, io, 48, m);
        }
        return 20.0 * std::log10(measure::Peak(run::ClickResidual(l), 4800) / 0.2 + 1e-12);
    };
    double worst = -300;
    for(const ParamId id : ids)
    {
        int cc = 0;
        for(const CcDefault& d : kDefaultCc)
            if(d.id == id)
                cc = d.cc;
        const double still = std::fmax(play(id, cc, 0), play(id, cc, 1)), moved = play(id, cc, 2);
        METRIC("CC %3d %-10s swept: residual %6.1f dB (still %6.1f)", cc, Def(id).name, moved, still);
        CHECK_MSG(cc != 0 && moved < std::fmax(still, -80.0) + 1.0, "%s: %.1f dB", Def(id).name, moved);
        worst = std::fmax(worst, moved);
    }
}
