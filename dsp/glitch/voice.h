// Pollen DSP: the glitch read heads (ROADMAP M6). Platform-free, header-only.
//
// Voice: a read head in the Recorder: an absolute index and a fraction, a rate
// (negative plays backwards; Hermite between samples once the rate isn't 1) and a gain.
//
// Player: what the glitch plays, one voice at a time, with every change of voice a
// splice: the outgoing voice keeps reading while the incoming one fades in over SMOOTH,
// equal power (sin / cos of a smoothstep, so the gains start and end without a corner).
// At most two voices run (outgoing and incoming); a splice asked for during one waits
// for it to end (at most SMOOTH, 10 ms), so a splice is never cut short. "Live" is the
// input itself: a glitch starts by splicing away from it and ends by splicing back, then
// the player goes idle and the input passes straight through. The player keeps the
// input's share apart from the recorder's (Process), so the glitch's own processing
// (filter, crush, gates) touches only what the glitch plays.
#pragma once

#include <cmath>
#include <cstdint>

#include "dsp/glitch/recorder.h"
#include "dsp/util/math.h"

namespace pollen::dsp::glitch
{
struct Voice
{
    uint32_t index = 0;
    float    frac  = 0.0f;
    float    rate  = 1.0f;
    float    gain  = 1.0f;
    bool     live  = false; // the input, not the recorder

    // The voice's sample now (gain applied), then a step at its rate. Not for live.
    void Next(const Recorder& rec, float& l, float& r)
    {
        if(frac == 0.0f)
            rec.Read(index, l, r);
        else
        {
            // 4-point, 3rd-order Hermite between index and index + 1
            float l0, r0, l1, r1, l2, r2, l3, r3;
            rec.Read(index - 1u, l0, r0);
            rec.Read(index, l1, r1);
            rec.Read(index + 1u, l2, r2);
            rec.Read(index + 2u, l3, r3);
            // just behind the newest sample (a tape stop setting off): hold it for the
            // points not written yet
            if(!rec.Valid(index + 2u))
            {
                if(!rec.Valid(index + 1u))
                    l2 = l1, r2 = r1;
                l3 = l2, r3 = r2;
            }
            l = Hermite(frac, l0, l1, l2, l3);
            r = Hermite(frac, r0, r1, r2, r3);
        }
        l *= gain;
        r *= gain;
        Step();
    }

    void Step()
    {
        frac += rate;
        const float fl = std::floor(frac);
        index += static_cast<uint32_t>(static_cast<int32_t>(fl));
        frac -= fl;
    }

    static float Hermite(float t, float ym1, float y0, float y1, float y2)
    {
        const float c1 = 0.5f * (y1 - ym1);
        const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }
};

class Player
{
  public:
    Player() {}

    void Init(float fs)
    {
        fs_     = fs;
        active_ = fading_ = pending_ = false;
        SetSmooth(2.0f);
    }

    // SMOOTH: the splice length, 0.5-10 ms. A splice under way keeps its length.
    void SetSmooth(float ms) { fade_n_ = Samples(ms); }
    int  SmoothSamples() const { return fade_n_; }

    // Plays v from the next sample, through a splice from what plays now. seamless: v
    // reads exactly what plays now (a slice starting at the input's own sample), so it
    // takes over at once with no crossfade; so does a voice that only carries on the
    // current one (the same place, rate and gain). linear: the splice's gains sum to 1
    // instead of their powers (for grains of the same material).
    void Play(const Voice& v, bool seamless = false, bool linear = false)
    {
        if(fading_)
        {
            pending_        = true;
            pending_live_   = false;
            pending_linear_ = linear;
            next_           = v;
            return;
        }
        if(active_ && !cur_.live && !v.live && v.index == cur_.index && v.frac == cur_.frac && v.rate == cur_.rate
           && v.gain == cur_.gain)
            return; // it carries on what plays
        Begin(v, seamless, linear);
    }

    // The voice playing: its rate and gain may move every sample (a tape stop).
    void SetRate(float rate) { cur_.rate = rate; }
    void SetGain(float gain) { cur_.gain = gain; }
    // A splice's length in samples, past SMOOTH's range (grains): until the next SetSmooth.
    void SetSpliceSamples(int n) { fade_n_ = n < 1 ? 1 : n; }

    // Back to the input through a splice; idle once it ends.
    void ToLive()
    {
        if(!active_)
            return;
        if(fading_)
        {
            pending_      = true;
            pending_live_ = true;
            return;
        }
        Voice in;
        in.live = true;
        Begin(in, false, false);
        to_idle_ = true;
    }

    // The next sample, after the Recorder has written the input's: what the voices read
    // from the recorder (l, r), and the share of the input itself (w; 1 when idle).
    void Process(const Recorder& rec, float& l, float& r, float& w)
    {
        l = r = 0.0f;
        w     = 0.0f;
        if(!active_)
        {
            w = 1.0f;
            return;
        }
        float gi = 1.0f, go = 0.0f;
        if(fading_)
        {
            // x 0 -> 1 over the splice; smoothstep, then a quarter turn (or straight)
            const float x = static_cast<float>(fade_i_ + 1) / static_cast<float>(fade_len_);
            const float u = x * x * (3.0f - 2.0f * x);
            gi            = linear_ ? u : SinQ(u);
            go            = linear_ ? 1.0f - u : SinQ(1.0f - u);
        }
        Add(rec, cur_, gi, l, r, w);
        if(fading_)
        {
            Add(rec, out_, go, l, r, w);
            if(++fade_i_ >= fade_len_)
                Finish();
        }
    }

    bool Active() const { return active_; }
    bool Splicing() const { return fading_; }
    const Voice& Current() const { return cur_; }

    // sin(pi/2 * u), u in 0..1: odd polynomial to the 7th power (error under 2e-4).
    static float SinQ(float u)
    {
        const float z  = 1.5707963f * u;
        const float z2 = z * z;
        return z * (1.0f + z2 * (-1.0f / 6.0f + z2 * (1.0f / 120.0f + z2 * (-1.0f / 5040.0f))));
    }

  private:
    static void Add(const Recorder& rec, Voice& v, float g, float& l, float& r, float& w)
    {
        if(v.live)
        {
            w += g * v.gain;
            return;
        }
        float vl, vr;
        v.Next(rec, vl, vr);
        l += vl * g;
        r += vr * g;
    }

    int Samples(float ms) const
    {
        const float c = Clamp(ms, 0.5f, 10.0f);
        const int   n = static_cast<int>(c * 0.001f * fs_ + 0.5f);
        return n < 1 ? 1 : n;
    }

    void Begin(const Voice& v, bool seamless, bool linear)
    {
        linear_  = linear;
        to_idle_ = false;
        if(!active_)
        {
            out_      = Voice{};
            out_.live = true;
        }
        else
            out_ = cur_;
        cur_    = v;
        active_ = true;
        if(seamless)
        {
            fading_ = false;
            return;
        }
        fading_   = true;
        fade_i_   = 0;
        fade_len_ = fade_n_;
    }

    void Finish()
    {
        fading_ = false;
        if(to_idle_)
        {
            active_  = false;
            to_idle_ = false;
        }
        if(pending_)
        {
            pending_ = false;
            if(pending_live_)
                ToLive();
            else
                Begin(next_, false, pending_linear_);
        }
    }

    float fs_ = 48000.0f;
    Voice cur_, out_, next_;
    bool  active_ = false, fading_ = false, to_idle_ = false;
    bool  pending_ = false, pending_live_ = false, pending_linear_ = false, linear_ = false;
    int   fade_n_ = 96, fade_i_ = 0, fade_len_ = 96;
};

} // namespace pollen::dsp::glitch
