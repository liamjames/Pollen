// Pollen DSP: the glitch engine (ROADMAP M6). Platform-free, header-only.
//
//   in ─┬─> Recorder (always writing) ──> Player (two voices, spliced) ──> FX ──┬─> out
//       └──────────── the input's share (live; all of it when idle) ─────────────┘
//
// The Scheduler says when a glitch starts and stops. A glitch's slice starts at the
// sample it starts on, one GRID long (beat repeat, as a DJ mixer's roll does it): the
// slice plays as it passes (the input itself, so most types start with no splice), then
// repeats, each repeat DECAY quieter than the last. Repeat boundaries are kept in double
// from the glitch's start and rounded, so lengths are sample-accurate with no drift. A
// stop splices back to the input. SMOOTH is held to half a repeat, so a repeat's splice
// is over before the next one is due.
//
// Each type (types.h) is a recipe on these parts: where a repeat reads, its rate, its
// length, its gate, and how it mixes (GRAIN under the live audio, the rest in place of
// it). On every type's repeats (not the slice passing):
//   PITCH     the repeats retuned down, 0 to -12 semitones (SHIFT + K2's second half)
//   FILTER    LP or HP, moving FILTER AMT x 2 octaves a repeat (LP from 18 kHz down, HP
//             from 40 Hz up); the filtered sound fades in over SMOOTH at the first repeat
//             (the GLITCH FILTER on SHIFT + K8: left LP, right HP, the distance its amount)
//   CRUSH     the CRUSH type's bits and held samples, faded in the same way
//
// CV 5 takes Envelope() (the repeat's level and gate), CV 6 RandomValue() (new each
// glitch), Clock R Playing().
#pragma once

#include <cmath>
#include <cstdint>

#include "dsp/glitch/recorder.h"
#include "dsp/glitch/scheduler.h"
#include "dsp/glitch/types.h"
#include "dsp/glitch/voice.h"
#include "dsp/util/fastmath.h"

namespace pollen::dsp::glitch
{
struct GlitchSettings
{
    ScheduleSettings schedule;
    Type             type       = Type::kRepeat;
    float            variation  = 0.0f; // VARIATION, 0..1: each type's own amount
    float            random     = 0.0f; // RANDOM, 0..1: the chance a glitch's type is drawn at random (G6)
    float            smooth_ms  = 2.0f; // SMOOTH, 0.5-10 ms
    float            decay      = 0.0f; // DECAY, 0..1: each repeat 12 x DECAY dB under the last
    float            pitch_st   = 0.0f; // PITCH, -12..0 semitones on the repeats
    Filter           filter     = Filter::kOff;
    float            filter_amt = 0.5f; // FILTER AMT, 0..1
    float            crush      = 0.0f; // CRUSH, 0..1
    MixMode          mix        = MixMode::kInsert;
};

class Glitch
{
  public:
    Glitch() {}

    void Init(float fs, float* buf, uint32_t frames, uint32_t seed = 0x9E3779B9u)
    {
        fs_ = fs;
        rec_.Init(buf, frames);
        player_.Init(fs);
        sched_.Init(seed);
        rng_     = seed ^ 0xA5A5A5A5u;
        rng_     = rng_ ? rng_ : 1u;
        playing_ = false;
        repeats_ = expired_ = 0;
        type_    = Type::kRepeat;
        Reset();
    }

    void Set(const GlitchSettings& s) { set_ = s; }

    // One block, in place.
    void Process(float* l, float* r, int n, const GridIn& g, const GateIn& gate)
    {
        bar_ = g.bar < 1 ? 1 : g.bar;
        // A glitch held longer than the recorder keeps its slice ends here (on the module,
        // a FREEZE held about 40 s), rather than playing what has been written over it
        if(playing_ && Stale())
        {
            Apply(Event{0, Event::kStop, 0.0});
            sched_.Stop();
            ++expired_;
        }
        Event     ev[Scheduler::kMaxEvents];
        const int k = sched_.Block(set_.schedule, g, gate, n, ev);
        if(k == 0 && !playing_ && !player_.Active())
        {
            for(int i = 0; i < n; ++i)
                rec_.Write(l[i], r[i]); // idle: the input passes straight through
            env_ = 0.0f;
            return;
        }
        FilterCoefs();
        int e = 0;
        for(int i = 0; i < n; ++i)
        {
            for(; e < k && ev[e].at <= i; ++e)
                Apply(ev[e]);
            if(playing_)
                Tick();
            rec_.Write(l[i], r[i]);
            float gl, gr, w;
            player_.Process(rec_, gl, gr, w);
            Fx(gl, gr);
            if(Mode() == MixMode::kMix)
            {
                wet_ = Ramp(wet_, playing_ && repeat_ >= 1 ? type::kGrainMix : 0.0f);
                l[i] += wet_ * gl;
                r[i] += wet_ * gr;
            }
            else
            {
                l[i] = w * l[i] + gl;
                r[i] = w * r[i] + gr;
            }
        }
    }

    bool             Playing() const { return playing_; }
    bool             Sounding() const { return player_.Active(); }
    Type             PlayingType() const { return type_; }
    float            Envelope() const { return env_; }        // 0..1, for CV 5
    float            RandomValue() const { return random_; }  // 0..1, new each glitch, for CV 6
    const Scheduler& Schedule() const { return sched_; }
    const Recorder&  Rec() const { return rec_; }
    uint32_t         Repeat() const { return repeat_; }   // the repeat playing: 0 is the slice passing
    uint32_t         Repeats() const { return repeats_; } // repeats started since Init
    double           RepeatLength() const { return len_; } // samples, the repeat playing
    uint32_t         Expired() const { return expired_; }  // glitches ended by the recorder's length

  private:
    // The mix is the type's (TARGETS.md): GRAIN under the live audio, the rest in place of it.
    MixMode Mode() const { return type_ == Type::kGrain ? MixMode::kMix : MixMode::kInsert; }

    // ---- a glitch starts or stops

    void Apply(const Event& ev)
    {
        if(ev.kind == Event::kStop)
        {
            playing_ = false;
            player_.ToLive();
            return;
        }
        const bool was = player_.Active();
        Reset();
        type_ = set_.type;
        if(set_.random > 0.0f && Random() < set_.random)
            type_ = static_cast<Type>(static_cast<int>(Random() * static_cast<float>(kNumTypes)) % kNumTypes);
        random_  = Random();
        var_     = set_.variation;
        rep_     = ev.rep;
        spb_     = set_.schedule.grid_beats > 0.0 ? rep_ / set_.schedule.grid_beats : rep_;
        slice_   = rec_.Head();
        playing_ = true;
        len_     = Length(0);
        inv_len_ = static_cast<float>(1.0 / len_);
        acc_     = len_;
        next_    = Round(acc_);
        Splice();

        Voice      v;
        bool       seamless = !was;
        const bool linear   = type_ == Type::kGrain;
        v.index             = slice_;
        switch(type_)
        {
            case Type::kReverse:
                v.index  = slice_ - 1u;
                v.rate   = -1.0f;
                seamless = false;
                break;
            case Type::kStart:
                v.rate   = 0.0f;
                seamless = false;
                break;
            case Type::kGrain:
                v.index  = slice_ - static_cast<uint32_t>(GrainSamples());
                seamless = false;
                break;
            default: break;
        }
        player_.Play(v, seamless, linear);
    }

    void Reset()
    {
        since_ = 0;
        pos_   = 0;
        repeat_         = 0;
        skip_           = 0;
        gain_ = pitch_ = 1.0f;
        flt_target_    = 0.0f;
        if(flt_mix_ == 0.0f)
            fl_ = fr_ = SvfState{};
        crush_target_  = 0.0f;
        crush_amt_     = 0.0f;
    }

    // ---- each sample of a playing glitch, before the recorder writes it

    void Tick()
    {
        if(since_ == next_)
            NextRepeat();
        // x: 0 -> 1 across the repeat (in float: a double divide a sample is too dear)
        const float x = Clamp(static_cast<float>(pos_) * inv_len_, 0.0f, 1.0f);
        ++pos_;
        if(type_ == Type::kStop || type_ == Type::kStart)
        {
            // a tape stop (or start) over the first repeat, the rate along a curve and the
            // level with it (a tape head's output follows its speed); then stopped (STOP)
            // or running (START) for as long as it is held
            float rate = type_ == Type::kStop ? 0.0f : 1.0f;
            if(repeat_ == 0)
            {
                const float base = type_ == Type::kStop ? 1.0f - x : x;
                rate             = base > 1e-6f ? FastExp2(type::kTapePower * FastLog2(base)) : 0.0f;
            }
            player_.SetRate(rate * pitch_);
            player_.SetGain(gain_ * std::sqrt(rate));
        }
        float open = 1.0f;
        if(type_ == Type::kChop)
            open = type::ChopOpen(static_cast<int>(x * 8.0f) & 7, type::ChopPulses(var_)) ? 1.0f : 0.0f;
        gate_target_ = open;
        env_         = gain_ * gate_;
        ++since_;
    }

    void NextRepeat()
    {
        ++repeat_;
        ++repeats_;
        pos_     = 0;
        len_     = Length(repeat_);
        inv_len_ = static_cast<float>(1.0 / len_);
        acc_ += len_;
        next_ = Round(acc_);
        // DECAY per repeat (GRAIN: per GRID played, its grains being short)
        const float steps = type_ == Type::kGrain ? static_cast<float>(static_cast<double>(since_) / rep_)
                                                  : static_cast<float>(repeat_);
        // (12 dB a repeat at most, so SHIFT + K2's second half, DECAY held full, still has
        // repeats to drop the pitch of); STOP and START are one move, not repeats
        const bool tape = type_ == Type::kStop || type_ == Type::kStart;
        gain_ = set_.decay > 0.0f && !tape ? std::exp2(-2.0f * set_.decay * steps) : 1.0f;
        float st = set_.pitch_st < 0.0f ? set_.pitch_st : 0.0f;
        if(type_ == Type::kPitch)
            st += type::PitchAt(type::PitchStep(var_), repeat_);
        st     = st < -36.0f ? -36.0f : st > 12.0f ? 12.0f : st;
        pitch_ = st != 0.0f ? FastExp2(st / 12.0f) : 1.0f;

        // FILTER and CRUSH on the repeats
        flt_target_ = set_.filter == Filter::kOff ? 0.0f : 1.0f;
        const float oct = 2.0f * set_.filter_amt * static_cast<float>(repeat_);
        cutoff_target_  = set_.filter == Filter::kLp ? 18000.0f * FastExp2(-oct) : 40.0f * FastExp2(oct);
        cutoff_target_  = Clamp(cutoff_target_, 40.0f, 18000.0f);
        crush_amt_      = type_ == Type::kCrush ? var_ : 0.0f;
        crush_target_   = type_ == Type::kCrush ? 1.0f : 0.0f;
        if(tape)
            return; // one voice runs on: Tick sets its rate

        Voice v;
        v.index     = slice_;
        v.rate      = pitch_;
        v.gain      = gain_;
        bool linear = false;
        switch(type_)
        {
            case Type::kReverse:
                if(type::ReverseAlternates(var_) && (repeat_ & 1u))
                    v.index = slice_ - static_cast<uint32_t>(Round(len_)); // forwards, the same slice
                else
                {
                    v.index = slice_ - 1u;
                    v.rate  = -pitch_;
                }
                break;
            case Type::kSkip:
            {
                const int last = skip_;
                const uint32_t every = static_cast<uint32_t>(type::SkipEvery(var_));
                skip_          = repeat_ % every == 0u ? skip_ - type::SkipBack(var_) : skip_ + 1;
                if(skip_ == last + 1)
                {
                    // on to the next GRID, where it already reads: it runs on (a new level
                    // through a straight crossfade of the same samples)
                    v.index = player_.Current().index;
                    v.frac  = player_.Current().frac;
                    linear  = true;
                }
                else
                    v.index = slice_ + static_cast<uint32_t>(static_cast<int32_t>(Round(static_cast<double>(skip_) * rep_)));
                break;
            }
            case Type::kGrain:
            {
                const double g   = GrainSamples();
                const double jit = static_cast<double>(Random()) * 0.5 * g;
                v.index          = slice_ - static_cast<uint32_t>(Round(g + jit));
                linear           = true;
                break;
            }
            default: break;
        }
        player_.Play(v, false, linear);
    }

    // The length of repeat k, samples.
    double Length(uint32_t k) const
    {
        switch(type_)
        {
            case Type::kRepeat: return rep_ / type::RepeatDivisor(var_);
            case Type::kChop:
            case Type::kCrush: return rep_;
            case Type::kReverse:
            {
                const double grids = type::ReverseGrids(var_);
                return grids > 0.0 ? rep_ * grids : 1e15; // 0: the whole hold, one tape reverse
            }
            case Type::kStop:
            case Type::kStart:
                return k == 0 ? type::TapeBeats(var_, bar_) * spb_ : rep_;
            case Type::kRoll:
            {
                if(k == 0)
                    return rep_;
                const double period = type::RollPeriodBars(var_) * static_cast<double>(bar_) * spb_;
                const double halves = std::floor(static_cast<double>(since_) / period);
                const double len    = rep_ / std::pow(2.0, halves);
                const double min    = spb_ / 16.0; // a 1/64 note
                return len > min ? len : (rep_ < min ? rep_ : min);
            }
            case Type::kGrain: return 0.5 * GrainSamples();
            default: break;
        }
        return rep_;
    }

    // The oldest sample this glitch may still read is about to be written over: the slice's
    // age, plus how far before it the voices reach (REVERSE a repeat, SKIP its jumps back,
    // GRAIN its grains), plus 0.1 s.
    bool Stale() const
    {
        const double back = rep_ + (skip_ < 0 ? -static_cast<double>(skip_) * rep_ : 0.0) + 1.5 * GrainSamples()
                            + (type_ == Type::kReverse ? static_cast<double>(pos_) : 0.0) // backwards, as far as it got
                            + 0.1 * static_cast<double>(fs_);
        return static_cast<double>(rec_.Head() - slice_) + back >= static_cast<double>(rec_.Frames());
    }

    double GrainSamples() const
    {
        return static_cast<double>(type::GrainMs(var_)) * 0.001 * static_cast<double>(fs_);
    }

    // The splice length for this glitch: SMOOTH, held to half a repeat; GRAIN's grains
    // overlap by half.
    void Splice()
    {
        if(type_ == Type::kGrain)
        {
            player_.SetSpliceSamples(static_cast<int>(Round(0.5 * GrainSamples())));
            ramp_ = 1.0f / static_cast<float>(player_.SmoothSamples());
            return;
        }
        const double len = type_ == Type::kRoll ? spb_ / 16.0 : len_;
        const float  ms  = static_cast<float>(len * 1000.0 / static_cast<double>(fs_));
        player_.SetSmooth(set_.smooth_ms < 0.5f * ms ? set_.smooth_ms : 0.5f * ms);
        ramp_ = 1.0f / static_cast<float>(player_.SmoothSamples());
    }

    // ---- the repeats' processing

    void FilterCoefs()
    {
        // the corner glides (log, about 2 ms); coefficients once a block, and only while
        // the filter is in and its corner moves
        if(set_.filter == Filter::kOff && flt_mix_ == 0.0f)
            return;
        const float lc = std::log2(cutoff_target_ > 1.0f ? cutoff_target_ : 1.0f);
        log_cut_       = std::fabs(lc - log_cut_) < 1e-4f ? lc : log_cut_ + (lc - log_cut_) * 0.4f;
        if(log_cut_ == coef_cut_)
            return;
        coef_cut_       = log_cut_;
        const double fc = std::pow(2.0, static_cast<double>(log_cut_));
        const double g  = std::tan(3.14159265358979 * fc / static_cast<double>(fs_));
        const double kq = 1.0 / 0.8; // Q 0.8: a gentle resonance on the sweep
        a1_             = static_cast<float>(1.0 / (1.0 + g * (g + kq)));
        a2_             = static_cast<float>(g) * a1_;
        a3_             = static_cast<float>(g) * a2_;
        k_              = static_cast<float>(kq);
    }

    void Fx(float& l, float& r)
    {
        // CRUSH: held samples and fewer bits, faded in at the first repeat
        crush_mix_ = Ramp(crush_mix_, playing_ && repeat_ >= 1 ? crush_target_ : 0.0f);
        if(crush_mix_ > 0.0f)
        {
            const float c    = crush_amt_;
            const int   hold = type::CrushHold(c);
            if(++hold_i_ >= hold)
            {
                hold_i_ = 0;
                const float q = FastExp2(-(type::CrushBits(c) - 1.0f)); // 12 bits down to 2
                held_l_       = std::floor(l / q + 0.5f) * q;
                held_r_       = std::floor(r / q + 0.5f) * q;
            }
            l = crush_mix_ >= 1.0f ? held_l_ : l + (held_l_ - l) * crush_mix_;
            r = crush_mix_ >= 1.0f ? held_r_ : r + (held_r_ - r) * crush_mix_;
        }
        // FILTER: an SVF on the glitch's sound, faded in at the first repeat
        flt_mix_ = Ramp(flt_mix_, playing_ && repeat_ >= 1 ? flt_target_ : 0.0f);
        if(flt_mix_ > 0.0f || set_.filter != Filter::kOff)
        {
            const float fl = Svf(l, fl_), fr = Svf(r, fr_);
            l = flt_mix_ >= 1.0f ? fl : l + (fl - l) * flt_mix_;
            r = flt_mix_ >= 1.0f ? fr : r + (fr - r) * flt_mix_;
        }
        // the gates (CHOP, MIX MODE GATE)
        gate_ = Ramp(gate_, playing_ ? gate_target_ : 1.0f);
        l *= gate_;
        r *= gate_;
    }

    struct SvfState
    {
        float ic1 = 0.0f, ic2 = 0.0f;
    };
    float Svf(float x, SvfState& s) const
    {
        const float v3 = x - s.ic2;
        const float v1 = a1_ * s.ic1 + a2_ * v3;
        const float v2 = s.ic2 + a2_ * s.ic1 + a3_ * v3;
        s.ic1          = 2.0f * v1 - s.ic1;
        s.ic2          = 2.0f * v2 - s.ic2;
        return set_.filter == Filter::kHp ? x - k_ * v1 - v2 : v2;
    }

    float Ramp(float v, float target) const
    {
        if(v < target)
            return v + ramp_ < target ? v + ramp_ : target;
        if(v > target)
            return v - ramp_ > target ? v - ramp_ : target;
        return v;
    }

    float Random()
    {
        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 17;
        rng_ ^= rng_ << 5;
        return static_cast<float>(rng_ >> 8) * (1.0f / 16777216.0f);
    }

    static int64_t Round(double x) { return static_cast<int64_t>(std::floor(x + 0.5)); }

    float          fs_ = 48000.0f;
    GlitchSettings set_;
    Recorder       rec_;
    Player         player_;
    Scheduler      sched_;
    bool           playing_ = false;
    Type           type_    = Type::kRepeat;
    float          var_ = 0.0f, gain_ = 1.0f, pitch_ = 1.0f, random_ = 0.0f;
    double         rep_ = 0.0, spb_ = 24000.0, len_ = 0.0, acc_ = 0.0;
    int            bar_ = 4, skip_ = 0;
    uint32_t       slice_ = 0, repeat_ = 0, repeats_ = 0, expired_ = 0, rng_ = 1u;
    int64_t        since_ = 0, next_ = 0;
    int32_t        pos_     = 0;   // samples into the repeat
    float          inv_len_ = 0.0f;
    // processing
    float    ramp_ = 1.0f / 96.0f, wet_ = 0.0f, gate_ = 1.0f, gate_target_ = 1.0f, env_ = 0.0f;
    float    flt_mix_ = 0.0f, flt_target_ = 0.0f, cutoff_target_ = 18000.0f, log_cut_ = 14.0f;
    float    a1_ = 1.0f, a2_ = 0.0f, a3_ = 0.0f, k_ = 1.25f, coef_cut_ = -1.0f;
    SvfState fl_, fr_;
    float    crush_mix_ = 0.0f, crush_target_ = 0.0f, crush_amt_ = 0.0f, held_l_ = 0.0f, held_r_ = 0.0f;
    int      hold_i_ = 0;
};

} // namespace pollen::dsp::glitch
