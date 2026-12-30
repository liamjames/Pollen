// Pollen core: MIDI input (docs/plans/M7.md, MIDI; U5-U10). Platform-free.
//
//   Parser      bytes -> messages: running status, real-time bytes inside other messages,
//               SysEx skipped, data without a status ignored
//   CcRaw       a CC's 0..127 -> a parameter's raw steps
//   kDefaultCc  the map a controller finds with nothing learnt (D8)
//   MidiMap     the learnt CCs: up to 64 of (channel, CC) -> parameter. The rig's: saved with
//               the settings (core/settings.h), never in a preset
//   MidiIn      the callback's side (a message in, the parameter edited in the same block)
//               and the main loop's (the messages for the screen and for learn, program change)
//
// A CC edits its parameter as a page edit does: on a knob's parameter it sets the BASE; it is
// clamped, smoothed by the engine, saved, and marks the preset edited. It is applied in the
// audio callback, so it reaches the engine within a block (1 ms) of its last byte. MIDI's
// own speed bounds the work: a CC takes at least two bytes, 0.64 ms, so a block never has
// more than two, however dense the stream.
#pragma once
#include <atomic>
#include <cstdint>
#include "core/params.h"
#include "core/scope_ring.h"

namespace pollen::core
{
namespace midi
{
    // Status bytes: the channel messages' upper four bits, and the system messages used here.
    constexpr uint8_t kNoteOff = 0x80, kNoteOn = 0x90, kPolyTouch = 0xA0, kCc = 0xB0, kProgram = 0xC0,
                      kTouch = 0xD0, kBend = 0xE0;
    constexpr uint8_t kSysEx = 0xF0, kSongPos = 0xF2, kSongSelect = 0xF3, kTimeCode = 0xF1;
    constexpr uint8_t kClock = 0xF8, kStart = 0xFA, kContinue = 0xFB, kStop = 0xFC;
    constexpr int     kClocksPerBeat = 24;
    constexpr double  kBaud          = 31250.0;

    struct Message
    {
        uint8_t status = 0; // as sent, channel included
        uint8_t a = 0, b = 0;

        bool    IsChannel() const { return status >= 0x80 && status < 0xF0; }
        uint8_t Type() const { return IsChannel() ? static_cast<uint8_t>(status & 0xF0) : status; }
        int     Channel() const { return status & 0x0F; } // 0-15
    };

    class Parser
    {
      public:
        Parser() {}

        // True when byte b completes a message, now in `out`.
        bool Byte(uint8_t b, Message& out)
        {
            if(b >= 0xF8) // real time: may sit inside anything, and disturbs nothing
        {
                out = Message{b, 0, 0};
                return true;
            }
            if(b >= 0x80)
            {
                status_ = b;
                n_      = 0;
                need_   = Need(b);
                if(need_ == 0)
                    status_ = 0; // SysEx (its data is skipped) and the messages with none
                return false;
            }
            if(status_ == 0)
                return false; // SysEx data, or a stream joined half-way
            data_[n_++] = b;
            if(n_ < need_)
                return false;
            out = Message{status_, data_[0], need_ == 2 ? data_[1] : uint8_t{0}};
            n_  = 0;
            if(status_ >= 0xF0)
                status_ = 0; // running status is for channel messages only
            return true;
        }

      private:
        static int Need(uint8_t s)
        {
            if(s < 0xF0)
                return (s & 0xF0) == kProgram || (s & 0xF0) == kTouch ? 1 : 2;
            return s == kSongPos ? 2 : s == kTimeCode || s == kSongSelect ? 1 : 0;
        }
        uint8_t status_ = 0, data_[2] = {};
        int     n_ = 0, need_ = 0;
    };
} // namespace midi

// Whether MIDI may drive a parameter: whatever a page or a knob shows, but for MIDI's own.
constexpr bool MidiControls(ParamId id)
{
    return Def(id).page != Page::kMidi && (Def(id).page != Page::kNone || (Def(id).flags & flag::kKnob));
}

// A CC's value as raw steps: a list in equal zones (a switch: ON from 64); a number across its
// range, 0 the bottom (OFF or AUTO where there is one), 64 the middle exactly, 127 the top.
constexpr int32_t CcRaw(ParamId id, int v)
{
    const ParamDef& d = Def(id);
    v                 = v < 0 ? 0 : v > 127 ? 127 : v;
    if(d.curve == Curve::kEnum)
        return d.min + v * (d.max - d.min + 1) / 128;
    const int32_t mid = d.min + (d.max - d.min) / 2;
    return v <= 64 ? d.min + ((mid - d.min) * v + 32) / 64 : mid + ((d.max - mid) * (v - 64) + 31) / 63;
}

// The default map (D8): the knobs on CC 21-30 in panel order, then every other setting that
// shapes the sound or the session from CC 31 in page order (bands LO, MD, HI). Not used: 32
// (bank select, sent with program changes), 38 and 96-101 (data entry, RPN and NRPN), 64
// (the sustain pedal). The CV routing and the spectrum's display have none: learn them.
// Controllers are set up against these numbers: add to the end, never renumber.
struct CcDefault
{
    uint8_t cc;
    ParamId id;
};
inline constexpr CcDefault kDefaultCc[] = {
    // the knobs: K1-K8, IN, LIMIT
    {21, ParamId::kGlitchType}, {22, ParamId::kGlitchVariation}, {23, ParamId::kLowGain}, {24, ParamId::kBellGain},
    {25, ParamId::kHighGain}, {26, ParamId::kCompDrive}, {27, ParamId::kSatDrive}, {28, ParamId::kWidth},
    {29, ParamId::kInTrim}, {30, ParamId::kLimDrive},
    // CLOCK
    {31, ParamId::kClockSource}, {33, ParamId::kClockPpqn}, {34, ParamId::kBarLen}, {35, ParamId::kClockOut},
    {36, ParamId::kClockDelay}, {37, ParamId::kIntBpm}, {39, ParamId::kClockDownbeat}, {40, ParamId::kGlitchQuantise},
    {41, ParamId::kGlitchGrid},
    // TONE
    {42, ParamId::kEqOn}, {43, ParamId::kHpf}, {44, ParamId::kHpfSlope}, {45, ParamId::kLowFreq},
    {46, ParamId::kBellFreq}, {47, ParamId::kBellQ}, {48, ParamId::kHighFreq}, {49, ParamId::kTilt},
    // COMP
    {50, ParamId::kCompOn}, {51, ParamId::kCompChar}, {52, BandId(ParamId::kCompChar, 1)},
    {53, BandId(ParamId::kCompChar, 2)}, {54, ParamId::kCompThresh}, {55, BandId(ParamId::kCompThresh, 1)},
    {56, BandId(ParamId::kCompThresh, 2)}, {57, ParamId::kCompRatio}, {58, BandId(ParamId::kCompRatio, 1)},
    {59, BandId(ParamId::kCompRatio, 2)}, {60, ParamId::kCompKnee}, {61, BandId(ParamId::kCompKnee, 1)},
    {62, BandId(ParamId::kCompKnee, 2)}, {63, ParamId::kCompAttack}, {65, BandId(ParamId::kCompAttack, 1)},
    {66, BandId(ParamId::kCompAttack, 2)}, {67, ParamId::kCompRelease}, {68, BandId(ParamId::kCompRelease, 1)},
    {69, BandId(ParamId::kCompRelease, 2)}, {70, ParamId::kCompMakeup}, {71, BandId(ParamId::kCompMakeup, 1)},
    {72, BandId(ParamId::kCompMakeup, 2)}, {73, ParamId::kCompSolo}, {74, BandId(ParamId::kCompSolo, 1)},
    {75, BandId(ParamId::kCompSolo, 2)}, {76, ParamId::kCompMute}, {77, BandId(ParamId::kCompMute, 1)},
    {78, BandId(ParamId::kCompMute, 2)}, {79, ParamId::kXoverLo}, {80, ParamId::kXoverHi}, {81, ParamId::kStereo},
    {82, ParamId::kScHpf}, {83, ParamId::kCompBalance},
    // SAT
    {84, ParamId::kSatOn}, {85, ParamId::kSatType}, {86, ParamId::kSatMix}, {87, ParamId::kSatOutput},
    // LIMIT
    {88, ParamId::kLimOn}, {89, ParamId::kCeiling}, {90, ParamId::kLookahead}, {91, ParamId::kLimRelease},
    {92, ParamId::kLimRelMode}, {93, ParamId::kTruePeak},
    // KNOBS
    {94, ParamId::kKnobPop}, {95, ParamId::kGlitchDecay}, {102, ParamId::kGlitchTone},
    // SYSTEM
    {103, ParamId::kBypass}, {104, ParamId::kDetail}, {105, ParamId::kOutput}, {106, ParamId::kGate},
    {107, ParamId::kBrightness}, {108, ParamId::kSaver}, {109, ParamId::kBoot}, {110, ParamId::kDebugPage},
};
constexpr int kNumDefaultCc = static_cast<int>(sizeof(kDefaultCc) / sizeof(kDefaultCc[0]));

// The parameter CC `cc` drives with nothing learnt, or kCount.
constexpr ParamId DefaultCc(int cc)
{
    for(const CcDefault& d : kDefaultCc)
        if(d.cc == cc)
            return d.id;
    return ParamId::kCount;
}

// The learnt CCs. One CC (on one channel) drives one parameter, a parameter may have several.
// The main loop edits it while the callback reads it: each entry is one atomic word.
class MidiMap
{
  public:
    static constexpr int kSize = 64;

    MidiMap() {}

    // False if the map is full. A CC learnt again moves to its new parameter.
    bool Learn(int channel, int cc, ParamId id)
    {
        if(cc < 0 || cc > 119 || channel < 0 || channel > 15 || !Known(static_cast<uint32_t>(id)))
            return false;
        int at = -1;
        for(int i = 0; i < kSize; ++i)
        {
            const uint32_t w = Word(i);
            if(w != 0 && KeyOf(w) == Key(channel, cc))
            {
                at = i;
                break;
            }
            if(w == 0 && at < 0)
                at = i;
        }
        if(at < 0)
            return false;
        e_[at].store(kUsed | Key(channel, cc) << 16 | static_cast<uint32_t>(id), std::memory_order_relaxed);
        return true;
    }
    // The parameter (channel, cc) drives, or kCount if it isn't learnt.
    ParamId Find(int channel, int cc) const
    {
        for(int i = 0; i < kSize; ++i)
        {
            const uint32_t w = Word(i);
            if(w != 0 && KeyOf(w) == Key(channel, cc))
                return static_cast<ParamId>(w & 0xFFFFu);
        }
        return ParamId::kCount;
    }
    int Count() const
    {
        int n = 0;
        for(int i = 0; i < kSize; ++i)
            n += Word(i) != 0 ? 1 : 0;
        return n;
    }
    void Clear()
    {
        for(auto& e : e_)
            e.store(0, std::memory_order_relaxed);
    }

    // For storage: an entry as one word (0 empty). Load drops one this firmware can't use.
    uint32_t Word(int i) const { return e_[i].load(std::memory_order_relaxed); }
    void     Load(int i, uint32_t w)
    {
        const bool ok = (w & kUsed) && (w & 0x7F0000u) >> 16 <= 119 && Known(w & 0xFFFFu);
        e_[i].store(ok ? w & (kUsed | 0x0F7FFFFFu) : 0, std::memory_order_relaxed);
    }

  private:
    // bit 31 in use | 24-27 channel | 16-22 CC | 0-15 ParamId
    static constexpr uint32_t kUsed = 0x80000000u;
    static constexpr uint32_t Key(int channel, int cc) { return static_cast<uint32_t>(channel << 8 | cc); }
    static constexpr uint32_t KeyOf(uint32_t w) { return (w >> 16) & 0x0F7Fu; }
    static constexpr bool     Known(uint32_t id)
    {
        return id < static_cast<uint32_t>(kNumParams) && MidiControls(static_cast<ParamId>(id));
    }

    std::atomic<uint32_t> e_[kSize] = {};
};

class MidiIn
{
  public:
    static constexpr int kOmni = 16; // CHANNEL's last value

    MidiIn() {}

    // ---- the audio callback

    // A message other than the clock's (core::ClockInput). Edits the store for a CC.
    void Handle(const midi::Message& m, ParamStore& store)
    {
        if(!m.IsChannel())
            return;
        log_.Push(m); // whatever its channel: the page shows what arrives. Full: dropped
        const int32_t want = store.Get(ParamId::kMidiChannel);
        const bool    mine = want == kOmni || want == m.Channel();
        if(m.Type() == midi::kCc && m.a < 120) // 120-127 are channel mode messages
        {
            if(learning_.load(std::memory_order_relaxed))
                return; // it's for learn: the main loop has it from the log
            ParamId id = map.Find(m.Channel(), m.a);
            if(id == ParamId::kCount && mine)
                id = DefaultCc(m.a);
            if(id != ParamId::kCount)
                store.Edit(id, CcRaw(id, m.b));
        }
        else if(m.Type() == midi::kProgram && mine && store.Get(ParamId::kMidiProgram) != 0)
            program_.store(m.a, std::memory_order_relaxed);
    }

    // ---- the main loop

    // The next message for the screen and for learn, oldest first.
    bool Next(midi::Message& m) { return log_.Pop(m); }
    // A program change to act on (0-127; the last one if several came), or -1.
    int TakeProgram() { return program_.exchange(-1, std::memory_order_relaxed); }
    // While learn waits for a CC, CCs move nothing.
    void Learning(bool on) { learning_.store(on, std::memory_order_relaxed); }

    MidiMap map;

  private:
    ItemRing<midi::Message, 64> log_;
    std::atomic<int32_t>        program_{-1};
    std::atomic<bool>           learning_{false};
};

} // namespace pollen::core
