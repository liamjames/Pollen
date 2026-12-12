// Pollen DSP: the glitch engine (ROADMAP M6). Platform-free, header-only.
//
//   in ─┬─> Recorder (always writing) ──> Player (two voices, spliced) ──> out
//       └──────────────── idle: the input passes straight through ──────┘
//
// The Scheduler says when a glitch starts and stops. A glitch's slice starts at the
// sample it starts on, one GRID long (beat repeat, as a DJ mixer's roll does it): the
// slice plays as it passes (that is the input itself, so the start needs no splice),
// then repeats from its start, each repeat DECAY quieter than the last. Repeat k starts
// round(k * GRID) samples after the glitch began, so lengths stay sample-accurate with
// no drift. A stop splices back to the input. SMOOTH is held to half a repeat, so a
// repeat's splice is over before the next one is due.
//
// This first step plays REPEAT; the other types are recipes of voice settings per repeat
// on the same parts (docs/plans/M6.md).
#pragma once

#include <cmath>
#include <cstdint>

#include "dsp/glitch/recorder.h"
#include "dsp/glitch/scheduler.h"
#include "dsp/glitch/voice.h"

namespace pollen::dsp::glitch
{
struct GlitchSettings
{
    ScheduleSettings schedule;
    float            smooth_ms = 2.0f; // SMOOTH, 0.5-10 ms
    float            decay     = 0.0f; // DECAY, 0..1: each repeat (1 - DECAY) of the last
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
        playing_ = false;
        repeats_ = 0;
    }

    void Set(const GlitchSettings& s) { set_ = s; }

    // One block, in place.
    void Process(float* l, float* r, int n, const GridIn& g, const GateIn& gate)
    {
        Event ev[Scheduler::kMaxEvents];
        const int k = sched_.Block(set_.schedule, g, gate, n, ev);
        int       e = 0;
        for(int i = 0; i < n; ++i)
        {
            for(; e < k && ev[e].at <= i; ++e)
                Apply(ev[e]);
            if(playing_)
                Tick();
            rec_.Write(l[i], r[i]);
            player_.Process(rec_, l[i], r[i], l[i], r[i]);
        }
    }

    bool             Playing() const { return playing_; }
    bool             Sounding() const { return player_.Active(); }
    const Scheduler& Schedule() const { return sched_; }
    const Recorder&  Rec() const { return rec_; }
    uint32_t         Repeat() const { return repeat_; } // the repeat playing: 0 is the slice passing
    uint32_t         Repeats() const { return repeats_; } // repeats started since Init

  private:
    void Apply(const Event& ev)
    {
        if(ev.kind == Event::kStop)
        {
            playing_ = false;
            player_.ToLive();
            return;
        }
        // a new glitch: its slice starts at this sample (the index the recorder writes next)
        const bool was = player_.Active();
        rep_           = ev.rep;
        slice_         = rec_.Head();
        since_         = 0;
        repeat_        = 0;
        next_wrap_     = Round(rep_);
        playing_       = true;
        const float rep_ms = static_cast<float>(rep_ * 1000.0 / static_cast<double>(fs_));
        player_.SetSmooth(set_.smooth_ms < 0.5f * rep_ms ? set_.smooth_ms : 0.5f * rep_ms);
        Voice v;
        v.index = slice_;
        player_.Play(v, !was); // from the input: the same samples, no splice
    }

    // Before each sample of a playing glitch: a repeat due now starts from the slice.
    void Tick()
    {
        if(since_ == next_wrap_)
        {
            ++repeat_;
            ++repeats_;
            next_wrap_ = Round(rep_ * static_cast<double>(repeat_ + 1));
            Voice v;
            v.index = slice_;
            v.gain  = std::pow(1.0f - set_.decay, static_cast<float>(repeat_));
            player_.Play(v);
        }
        ++since_;
    }

    static int64_t Round(double x) { return static_cast<int64_t>(std::floor(x + 0.5)); }

    float          fs_ = 48000.0f;
    GlitchSettings set_;
    Recorder       rec_;
    Player         player_;
    Scheduler      sched_;
    bool           playing_ = false;
    double         rep_     = 0.0;
    uint32_t       slice_ = 0, repeat_ = 0, repeats_ = 0;
    int64_t        since_ = 0, next_wrap_ = 0;
};

} // namespace pollen::dsp::glitch
