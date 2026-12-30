// Pollen DSP: the whole mastering chain, one Process call. Platform-free.
//
//   in -> TRIM -> gate -> Glitch -> Saturator -> Eq -> Multiband -> WIDTH -> Limiter -> OUTPUT -> out
//   (the saturator before the EQ since 2026-12-13: the EQ targets must see what it adds)
//   in ---------------------------> delayed by Latency() ----------------------> BYPASS
//
// Latency() = Saturator::Latency() (40) + Limiter::Latency() (lookahead + 8), in
// samples. Eq and Multiband add phase but no delay; the glitch adds none (idle, the input
// passes straight through it).
//
// The glitch (M6) is before the mastering chain, so its repeats are mastered and held
// under the ceiling like everything else. It needs a recorder buffer (InitGlitch: SDRAM
// on the module) and, each call, the clock's grid and FREEZE's edges (SetTiming); without
// SetTiming it runs on its own 120 BPM grid. Its block bypass stops new glitches (CHANCE
// and FREEZE), lets a held MOMENT go, and crossfades to its input; the recorder keeps
// writing, so it comes back with the last 30 s in the buffer.
//
// Bypass:
//   BYPASS (global) crossfades the output to the raw input (before TRIM) delayed by
//     Latency(), so with it on, the output is the input, exactly, Latency() later.
//   Each block has its own bypass, crossfaded against its own input (delayed by its
//     latency for the saturator and the limiter), so bypassing a block never moves
//     the timing.
//   Crossfades are 10 ms raised cosines and equal-gain: both sides are latency-matched
//   and mostly the same signal, where an equal-power fade would bump by up to 3 dB.
//   The bypassed blocks keep running, so a block comes back from warm state.
//
// A LOOKAHEAD change moves Latency(). The limiter fades its own output through the
// change; the two delayed dry paths (global and limiter bypass) do the same with their
// own 10 ms fade out, switch, fade in, so they never jump.
#pragma once
#include <cmath>
#include <cstdint>
#include "dsp/master/eq.h"
#include "dsp/master/limiter.h"
#include "dsp/master/multiband.h"
#include "dsp/master/saturator.h"
#include "dsp/master/width.h"
#include "dsp/util/math.h"
#include "dsp/util/smooth.h"
#include "dsp/master/gate.h"
#include "dsp/glitch/glitch.h"

namespace pollen
{
struct EngineParams
{
    float                  trim_db = 0.0f; // -72..36 (IN TRIM's BASE + mini L); -100 or less: silent
    float                  out_db  = 0.0f; // OUTPUT, -60..0 after the limiter (BASE + mini R); -60: silent
    dsp::GateSettings      gate;           // after IN TRIM, keyed from the input (fix list F3)
    dsp::glitch::GlitchSettings    glitch;
    dsp::EqSettings        eq;
    dsp::MultibandSettings comp;
    dsp::SaturatorSettings sat;
    dsp::LimiterSettings   limiter;
    float                  width = 1.0f; // WIDTH (K8): the side's gain, 0-2, before the limiter
    bool                   bypass         = false; // the whole of Pollen
    bool                   glitch_bypass  = false;
    bool                   eq_bypass      = false;
    bool                   comp_bypass    = false;
    bool                   sat_bypass     = false;
    bool                   limiter_bypass = false;
};

// The engine's stages, as the DEBUG page times them (cycles from Engine::SetClock).
enum EngineStage
{
    kStageIn,    // IN TRIM and the gate
    kStageGlitch,
    kStageEq,
    kStageComp,
    kStageSat,
    kStageLimit, // the limiter, OUTPUT and the bypass paths
    kNumEngineStages
};

// What the rolling targets measure (docs/plans/TARGETS.md, Rolling targets), summed over a
// call: powers are (L^2 + R^2) / 2, mid ((L + R) / 2)^2, side ((L - R) / 2)^2. IN at the
// converters (before IN), WID before the width stage (the knob doesn't move its own
// measure), LIM at the limiter's input (before its drive), OUT what leaves the jacks.
struct EngineSums
{
    float in_power = 0.0f, in_mid = 0.0f, in_side = 0.0f, in_peak = 0.0f;
    float wid_mid = 0.0f, wid_side = 0.0f;
    float lim_power = 0.0f, lim_peak = 0.0f;
    float out_power = 0.0f, out_mid = 0.0f, out_side = 0.0f, out_peak = 0.0f;
    int   n = 0;
};

struct EngineMeters
{
    EngineSums sums;
    uint32_t stage_cycles[kNumEngineStages] = {}; // summed over the call; 0 without a clock
    float in_peak[2]   = {}; // |x| before TRIM (the converter's), the most during the last call
    float trim_peak[2] = {}; // |x| after TRIM: what the chain is given
    float out_peak[2]  = {};
    float band_gr_db[3] = {};
    float limiter_gr_db = 0.0f;
    // The glitch, at the end of the call
    bool     glitch_playing = false; // a glitch is on (and the block on): Clock R
    bool     glitch_waiting = false; // a FREEZE press waits for QUANTISE's line
    float    glitch_wait    = 0.0f;  // how far it is from the press to the line, 0..1
    uint8_t  glitch_type    = 0;     // dsp::glitch::Type, the one playing
    uint32_t glitch_repeat  = 0;     // 0: the slice passing, then each repeat
    float    glitch_env     = 0.0f;  // the repeat envelope, 0..1: CV 5
    float    glitch_random  = 0.0f;  // a new value each glitch, 0..1: CV 6
};

namespace engine
{
    constexpr float kFadeMs = 10.0f;

    // A 10 ms raised-cosine crossfade weight: 0 = processed, 1 = bypassed.
    struct Xfade
    {
        float pos = 0.0f, step = 0.0f;
        bool  target = false;

        void  Snap(bool on) { pos = (target = on) ? 1.0f : 0.0f; }
        bool  Still() const { return pos == (target ? 1.0f : 0.0f); }
        float Next()
        {
            pos = target ? (pos + step < 1.0f ? pos + step : 1.0f) : (pos - step > 0.0f ? pos - step : 0.0f);
            return 0.5f - 0.5f * std::cos(dsp::kPi * pos);
        }
    };

    // Stereo delay line whose length follows a target with a fade: out over 10 ms,
    // switch, in over 10 ms. A new target during the fade in turns it round.
    class FadedDelay
    {
      public:
        static constexpr int kRing = 512, kMask = kRing - 1;

        void Init(float sample_rate) { fade_len_ = static_cast<int>(kFadeMs * 0.001f * sample_rate); }
        void Reset(int len)
        {
            for(auto& ch : buf_)
                for(float& v : ch)
                    v = 0.0f;
            pos_ = 0;
            len_ = target_ = len;
            dir_ = fade_pos_ = 0;
        }
        void SetLength(int len) { target_ = len; }
        int  Length() const { return len_; }

        // Writes one stereo sample and reads the delayed one.
        void Tick(float l, float r, float& out_l, float& out_r)
        {
            buf_[0][pos_ & kMask] = l;
            buf_[1][pos_ & kMask] = r;
            if(dir_ == 0 && target_ != len_)
            {
                dir_      = -1;
                fade_pos_ = 0;
            }
            else if(dir_ == 1 && target_ != len_)
            {
                dir_      = -1; // turn round from where the fade in has got to
                fade_pos_ = fade_len_ - fade_pos_;
            }
            float g = 1.0f;
            if(dir_ != 0)
            {
                ++fade_pos_;
                const float c = 0.5f + 0.5f * std::cos(dsp::kPi * static_cast<float>(fade_pos_) / static_cast<float>(fade_len_));
                g             = dir_ < 0 ? c : 1.0f - c;
                if(fade_pos_ >= fade_len_)
                {
                    if(dir_ < 0)
                    {
                        len_      = target_;
                        dir_      = 1;
                        fade_pos_ = 0;
                    }
                    else
                        dir_ = 0;
                }
            }
            const uint32_t at = (pos_ - static_cast<uint32_t>(len_)) & kMask;
            out_l             = buf_[0][at] * g;
            out_r             = buf_[1][at] * g;
            ++pos_;
        }

      private:
        float    buf_[2][kRing];
        uint32_t pos_ = 0;
        int      len_ = 0, target_ = 0, fade_len_ = 1, fade_pos_ = 0, dir_ = 0;
    };
} // namespace engine

class Engine
{
  public:
    static constexpr int kMaxBlock = 64; // longer calls are split

    // Not constexpr: static instances go to .bss, set up by Init().
    Engine() {}

    void Init(float sample_rate = dsp::kSampleRate)
    {
        sample_rate_ = sample_rate;
        gate_.Init(sample_rate);
        eq_.Init(sample_rate);
        comp_.Init(sample_rate);
        sat_.Init(sample_rate);
        width_.Init(sample_rate);
        lim_.Init(sample_rate);
        dry_.Init(sample_rate);
        lim_dry_.Init(sample_rate);
        k_trim_ = dsp::comp::TimeCoef(5.0f, sample_rate);
        for(engine::Xfade* x : {&bypass_, &glt_x_, &eq_x_, &comp_x_, &sat_x_, &lim_x_})
            x->step = 1.0f / (engine::kFadeMs * 0.001f * sample_rate);
        Set(EngineParams{});
        Snap();
        Reset();
    }

    // New settings; they glide (each block smooths its own).
    void Set(const EngineParams& p)
    {
        trim_t_ = p.trim_db <= -100.0f ? 0.0f : dsp::DbToGain(dsp::Clamp(p.trim_db, -72.0f, 36.0f)); // IN: mini L can silence it
        out_t_  = p.out_db <= -59.95f ? 0.0f : dsp::DbToGain(p.out_db > 0.0f ? 0.0f : p.out_db);
        gate_.Set(p.gate);
        glitch_set_ = p.glitch;
        glt_x_.target = p.glitch_bypass;
        eq_.SetTarget(p.eq);
        comp_.SetTarget(p.comp);
        sat_.Set(p.sat);
        lim_.Set(p.limiter);
        width_.Set(p.width);
        bypass_.target = p.bypass;
        eq_x_.target   = p.eq_bypass;
        comp_x_.target = p.comp_bypass;
        sat_x_.target  = p.sat_bypass;
        lim_x_.target  = p.limiter_bypass;
    }

    // Jump to the settings (preset load while muted, tests).
    void Snap()
    {
        eq_.Snap();
        comp_.Snap();
        sat_.Snap();
        lim_.Snap();
        width_.Snap();
        trim_.Snap(trim_t_);
        out_.Snap(out_t_);
        for(engine::Xfade* x : {&bypass_, &glt_x_, &eq_x_, &comp_x_, &sat_x_, &lim_x_})
            x->Snap(x->target);
        dry_.Reset(Latency());
        lim_dry_.Reset(lim_.Latency());
    }

    // Silence every state (delay lines, filters, detectors).
    void Reset()
    {
        gate_.Reset();
        eq_.ResetState();
        comp_.ResetState();
        sat_.Reset();
        lim_.Reset();
        dry_.Reset(Latency());
        lim_dry_.Reset(lim_.Latency());
        for(auto& ch : sat_dry_)
            for(float& v : ch)
                v = 0.0f;
        sat_pos_ = 0;
        if(glitch_buf_ != nullptr)
            glitch_.Init(sample_rate_, glitch_buf_, glitch_frames_, glitch_seed_); // the recorder reads silence again
    }

    // The glitch's recorder: frames a power of two (2^21 on the module, 44 s). Without one
    // the glitch block passes its input through.
    void InitGlitch(float* buf, uint32_t frames, uint32_t seed = 0x9E3779B9u)
    {
        glitch_buf_    = buf;
        glitch_frames_ = frames;
        glitch_seed_   = seed;
        glitch_.Init(sample_rate_, buf, frames, seed);
    }

    // The next call's grid (the clock at its first sample) and FREEZE's edges in it.
    void SetTiming(const dsp::glitch::GridIn& grid, const dsp::glitch::GateIn& freeze)
    {
        grid_   = grid;
        freeze_ = freeze;
    }

    // In-to-out delay in samples, of the processed path and of bypass alike.
    int Latency() const { return dsp::Saturator::Latency() + lim_.Latency(); }

    // A cycle counter for the DEBUG page's per-stage figures (the firmware's DWT); none on
    // the host. Five reads a chunk when set.
    using CycleClock = uint32_t (*)();
    void SetClock(CycleClock clock) { clock_ = clock; }

    void Process(const float* const in[2], float* const out[2], int n, EngineMeters& m)
    {
        for(uint32_t& s : m.stage_cycles)
            s = 0;
        for(int c = 0; c < 2; ++c)
            m.in_peak[c] = m.trim_peak[c] = m.out_peak[c] = 0.0f;
        for(float& g : m.band_gr_db)
            g = 0.0f;
        m.sums   = EngineSums{};
        m.sums.n = n;
        int done = 0;
        while(done < n)
        {
            const int k = n - done < kMaxBlock ? n - done : kMaxBlock;
            const float* in_k[2]  = {in[0] + done, in[1] + done};
            float*       out_k[2] = {out[0] + done, out[1] + done};
            // the chunk's grid and edges
            dsp::glitch::GridIn g = grid_;
            g.beat += static_cast<double>(done) / (grid_.spb > 1.0 ? grid_.spb : 1.0);
            dsp::glitch::GateIn f;
            f.press   = freeze_.press >= done && freeze_.press < done + k ? freeze_.press - done : -1;
            f.release = freeze_.release >= done && freeze_.release < done + k ? freeze_.release - done : -1;
            ProcessChunk(in_k, out_k, k, m, g, f);
            for(int b = 0; b < 3; ++b)
                m.band_gr_db[b] = std::fmax(m.band_gr_db[b], comp_.GainReductionDb(b));
            done += k;
        }
        m.limiter_gr_db = lim_.TakeGainReductionDb();

        // on its own grid until SetTiming says otherwise; edges are used once
        grid_.beat += static_cast<double>(n) / (grid_.spb > 1.0 ? grid_.spb : 1.0);
        freeze_ = dsp::glitch::GateIn{};
        const bool on    = glitch_buf_ != nullptr && !glt_x_.target;
        m.glitch_playing = on && glitch_.Playing();
        m.glitch_waiting = on && glitch_.Schedule().Waiting();
        if(m.glitch_waiting)
        {
            const dsp::glitch::Scheduler& sc = glitch_.Schedule();
            const double span = sc.WaitBeat() - sc.WaitFrom();
            const double f    = span > 1e-9 ? (grid_.beat - sc.WaitFrom()) / span : 1.0;
            m.glitch_wait     = static_cast<float>(f < 0.0 ? 0.0 : f > 1.0 ? 1.0 : f);
        }
        m.glitch_type    = static_cast<uint8_t>(glitch_.PlayingType());
        m.glitch_repeat  = glitch_.Repeat();
        m.glitch_env     = on ? glitch_.Envelope() : 0.0f;
        m.glitch_random  = glitch_.RandomValue();
    }

    const dsp::glitch::Glitch& GlitchState() const { return glitch_; }

    const dsp::Multiband& Comp() const { return comp_; }

  private:
    static constexpr int kSatRing = 128, kSatMask = kSatRing - 1; // > kMaxBlock + latency

    // out = x + (dry - x) w, per sample, for a block's bypass crossfade; exactly dry
    // once fully bypassed.
    static void Blend(engine::Xfade& x, float* l, float* r, const float* dl, const float* dr, int n)
    {
        if(x.Still())
        {
            if(x.target)
                for(int i = 0; i < n; ++i)
                {
                    l[i] = dl[i];
                    r[i] = dr[i];
                }
            return;
        }
        for(int i = 0; i < n; ++i)
        {
            const float w = x.Next();
            l[i] += (dl[i] - l[i]) * w;
            r[i] += (dr[i] - r[i]) * w;
        }
    }

    uint32_t Stamp() const { return clock_ != nullptr ? clock_() : 0u; }
    void     Lap(EngineMeters& m, int stage, uint32_t& t) const
    {
        if(clock_ == nullptr)
            return;
        const uint32_t now = clock_();
        m.stage_cycles[stage] += now - t;
        t = now;
    }

    void ProcessChunk(const float* const in[2], float* const out[2], int n, EngineMeters& m, const dsp::glitch::GridIn& grid,
                      dsp::glitch::GateIn freeze)
    {
        uint32_t t = Stamp();
        float* l = a_[0];
        float* r = a_[1];
        EngineSums& su = m.sums;
        for(int i = 0; i < n; ++i)
        {
            m.in_peak[0] = std::fmax(m.in_peak[0], std::fabs(in[0][i]));
            m.in_peak[1] = std::fmax(m.in_peak[1], std::fabs(in[1][i]));
            const float mi = 0.5f * (in[0][i] + in[1][i]), si = 0.5f * (in[0][i] - in[1][i]);
            su.in_mid += mi * mi;
            su.in_side += si * si; // (L^2 + R^2) / 2 = mid^2 + side^2
            const float g = trim_.Next(trim_t_, k_trim_);
            l[i]          = in[0][i] * g;
            r[i]          = in[1][i] * g;
            m.trim_peak[0] = std::fmax(m.trim_peak[0], std::fabs(l[i]));
            m.trim_peak[1] = std::fmax(m.trim_peak[1], std::fabs(r[i]));
        }
        trim_.Settle(trim_t_, 1e-6f);
        su.in_power = su.in_mid + su.in_side;
        su.in_peak  = std::fmax(su.in_peak, std::fmax(m.in_peak[0], m.in_peak[1]));

        // Input gate: silence under its threshold, so the gain after it can't lift the floor
        gate_.Process(in[0], in[1], l, r, n);
        Lap(m, kStageIn, t);

        // Glitch: bypassed, no new glitches (CHANCE off, presses dropped, a held MOMENT let
        // go), crossfaded to its input
        if(glitch_buf_ != nullptr)
        {
            dsp::glitch::GlitchSettings s = glitch_set_;
            if(glt_x_.target)
            {
                s.schedule.chance = 0.0f;
                freeze.press      = -1;
                if(!glt_off_)
                    freeze.release = 0;
            }
            glt_off_ = glt_x_.target;
            glitch_.Set(s);
            if(!glt_x_.Still() || glt_x_.target)
                Copy(l, r, n);
            glitch_.Process(l, r, n, grid, freeze);
            Blend(glt_x_, l, r, d_[0], d_[1], n);
        }
        Lap(m, kStageGlitch, t);

        // Saturator, before the EQ (the user, 2026-12-13: the EQ targets have to see what the
        // saturation adds). Its bypass is its input, delayed by its latency
        for(int i = 0; i < n; ++i)
        {
            sat_dry_[0][(sat_pos_ + static_cast<uint32_t>(i)) & kSatMask] = l[i];
            sat_dry_[1][(sat_pos_ + static_cast<uint32_t>(i)) & kSatMask] = r[i];
        }
        for(int i = 0; i < n; ++i)
        {
            const uint32_t at = (sat_pos_ + static_cast<uint32_t>(i - dsp::Saturator::Latency())) & kSatMask;
            d_[0][i]          = sat_dry_[0][at];
            d_[1][i]          = sat_dry_[1][at];
        }
        sat_pos_ += static_cast<uint32_t>(n);
        sat_.Process(l, r, n);
        Blend(sat_x_, l, r, d_[0], d_[1], n);
        Lap(m, kStageSat, t);

        // EQ
        Copy(l, r, n);
        float* ch[2] = {l, r};
        eq_.Process(ch, 2, n);
        Blend(eq_x_, l, r, d_[0], d_[1], n);
        Lap(m, kStageEq, t);

        // 3-band compressor
        Copy(l, r, n);
        comp_.Process(l, r, n);
        Blend(comp_x_, l, r, d_[0], d_[1], n);
        Lap(m, kStageComp, t);

        // WIDTH, then the limiter
        for(int i = 0; i < n; ++i)
        {
            const float mi = 0.5f * (l[i] + r[i]), si = 0.5f * (l[i] - r[i]);
            su.wid_mid += mi * mi;
            su.wid_side += si * si;
        }
        width_.Process(l, r, n);

        // Limiter: its bypass is its input, delayed by its latency (which can move)
        lim_dry_.SetLength(lim_.Latency());
        for(int i = 0; i < n; ++i)
        {
            lim_dry_.Tick(l[i], r[i], d_[0][i], d_[1][i]);
            su.lim_power += 0.5f * (l[i] * l[i] + r[i] * r[i]);
            su.lim_peak = std::fmax(su.lim_peak, std::fmax(std::fabs(l[i]), std::fabs(r[i])));
        }
        lim_.Process(l, r, n);
        Blend(lim_x_, l, r, d_[0], d_[1], n);

        // OUTPUT: a cut after the limiter, so the ceiling holds. Not on the bypass path,
        // so BYPASS can be compared at a matched level. Skipped at rest on 0 dB.
        if(!out_.Settled(1.0f) || out_t_ != 1.0f)
        {
            for(int i = 0; i < n; ++i)
            {
                const float g = out_.Next(out_t_, k_trim_);
                l[i] *= g;
                r[i] *= g;
            }
            out_.Settle(out_t_, 1e-4f); // float stalls ~1e-5 short of 1.0 at this k: snap the last 0.001 dB
        }

        // Global bypass: the raw input, delayed by the whole latency
        dry_.SetLength(Latency());
        const bool fading = !bypass_.Still(), bypassed = bypass_.Still() && bypass_.target;
        for(int i = 0; i < n; ++i)
        {
            float dl, dr;
            dry_.Tick(in[0][i], in[1][i], dl, dr);
            float yl = l[i], yr = r[i];
            if(bypassed)
            {
                yl = dl;
                yr = dr;
            }
            else if(fading)
            {
                const float w = bypass_.Next();
                yl += (dl - yl) * w;
                yr += (dr - yr) * w;
            }
            out[0][i]     = yl;
            out[1][i]     = yr;
            m.out_peak[0] = std::fmax(m.out_peak[0], std::fabs(yl));
            m.out_peak[1] = std::fmax(m.out_peak[1], std::fabs(yr));
            const float mo = 0.5f * (yl + yr), so = 0.5f * (yl - yr);
            su.out_mid += mo * mo;
            su.out_side += so * so;
        }
        su.out_power = su.out_mid + su.out_side;
        su.out_peak  = std::fmax(su.out_peak, std::fmax(m.out_peak[0], m.out_peak[1]));
        Lap(m, kStageLimit, t);
    }

    void Copy(const float* l, const float* r, int n)
    {
        for(int i = 0; i < n; ++i)
        {
            d_[0][i] = l[i];
            d_[1][i] = r[i];
        }
    }

    float               sample_rate_ = 0.0f;
    CycleClock          clock_ = nullptr;
    dsp::Gate           gate_;
    dsp::glitch::Glitch         glitch_;
    float*              glitch_buf_    = nullptr;
    uint32_t            glitch_frames_ = 0, glitch_seed_ = 0;
    dsp::glitch::GlitchSettings glitch_set_;
    dsp::glitch::GridIn         grid_;
    dsp::glitch::GateIn         freeze_;
    bool                glt_off_ = false;
    dsp::Eq             eq_;
    dsp::Multiband      comp_;
    dsp::Saturator      sat_;
    dsp::Width          width_;
    dsp::Limiter        lim_;
    engine::FadedDelay  dry_, lim_dry_;
    engine::Xfade       bypass_, glt_x_, eq_x_, comp_x_, sat_x_, lim_x_;
    dsp::Smooth2        trim_, out_;
    float               out_t_ = 1.0f;
    float               trim_t_ = 0.0f, k_trim_ = 0.0f;
    float               sat_dry_[2][kSatRing];
    uint32_t            sat_pos_ = 0;
    float               a_[2][kMaxBlock];
    float               d_[2][kMaxBlock];
};

} // namespace pollen
