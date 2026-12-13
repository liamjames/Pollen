// Pollen core: what the audio callback shows the main loop. Platform-free.
//
// Meters: a small struct behind a sequence counter (a seqlock). The writer (the
// callback, once a block) makes the counter odd, writes, makes it even; the reader
// (the main loop, once a frame) copies and retries if the counter moved or was odd. The
// writer never waits, and the reader never sees a half-written struct. On the module
// the writer is an interrupt that can pre-empt the reader, never the other way round.
//
// The screen reads at most 30 times a second, the callback writes 1000 times, so peaks
// are published with meter ballistics (instant rise, a 20 dB/s fall): a peak between two
// frames still shows, at most ~0.7 dB down. Clips are counted, never missed.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "core/clock.h"
#include "dsp/engine.h"

namespace pollen::core
{
// The glitch (M6), for HOME's box, the headers' marker and the GLITCH panel.
struct GlitchView
{
    bool     playing = false; // a glitch is on
    bool     waiting = false; // a FREEZE press waits for QUANTISE's line
    uint8_t  type    = 0;     // dsp::glitch::Type, the one playing
    uint16_t repeat  = 0;     // 0: the slice passing, then each repeat
    float    wait    = 0.0f;  // the press to the line, 0..1
};

struct Meters
{
    static constexpr int kKnobs = 10;
    float    in_peak[2]    = {};  // linear, before TRIM
    float    trim_peak[2]  = {};  // linear, after TRIM (HOME's IN meters)
    float    out_peak[2]   = {};  // linear
    float    band_gr_db[3] = {};  // LO, MD, HI
    float    limiter_gr_db = 0.0f;
    float    limiter_gr_hold = 0.0f; // the same, rising at once and falling kGrFallDbPerSec (LIMIT's history)
    float    cpu           = 0.0f; // this block's share of the block time
    float    cpu_peak      = 0.0f; // the most since the last ResetCpuPeak
    float    stage_cpu[kNumEngineStages]  = {}; // each engine stage's share of the block time (DEBUG page)
    float    stage_peak[kNumEngineStages] = {}; // the most since the last ResetCpuPeak
    uint32_t blocks        = 0;    // blocks processed
    uint32_t clips         = 0;    // blocks with a sample at or over full scale, in or out
    uint32_t in_clips      = 0;    // blocks with an input sample at full scale (the converter's)
    uint32_t out_clips     = 0;    // blocks with an output sample over full scale (1.0 is the limiter's target)
    uint32_t hot_blocks    = 0;    // blocks over kCpuHot of the block time (the overload response)
    uint32_t warm_blocks   = 0;    // blocks over kCpuWarm
    // knob positions 0..1 in panel order (K1-K8, mini L, mini R; core::kKnobSlots), each
    // where it gives its BASE (core::kNeutral)
    float    knob[kKnobs]  = {0.0f, 0.0f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f, 0.5f, 0.8f, 0.0f};
    ClockView  clock;  // the clock tracker (M5): state, tempo, beat, the last edges
    GlitchView glitch; // M6
    float      cv_volts[6] = {}; // the CV outs' voltages (CV page), CV 1-6
};

template <typename T>
class Seqlock
{
  public:
    Seqlock() {}

    void Write(const T& v)
    {
        const uint32_t s = seq_.load(std::memory_order_relaxed);
        seq_.store(s + 1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        std::memcpy(&data_, &v, sizeof(T));
        std::atomic_thread_fence(std::memory_order_release);
        seq_.store(s + 2, std::memory_order_relaxed);
    }

    // False if a write kept getting in the way (try again next frame).
    bool Read(T& out, int tries = 8) const
    {
        for(int i = 0; i < tries; ++i)
        {
            const uint32_t a = seq_.load(std::memory_order_acquire);
            if(a & 1u)
                continue;
            std::memcpy(&out, &data_, sizeof(T));
            std::atomic_thread_fence(std::memory_order_acquire);
            if(seq_.load(std::memory_order_relaxed) == a)
                return true;
        }
        return false;
    }

  private:
    std::atomic<uint32_t> seq_{0};
    T                     data_{};
};

// Callback side: folds each block's figures into the published Meters.
class MeterPublisher
{
  public:
    static constexpr float kFallDbPerSec   = 20.0f;
    static constexpr float kGrFallDbPerSec = 20.0f;
    static constexpr float kCpuHot = 0.85f, kCpuWarm = 0.75f; // core/overload.h

    MeterPublisher() {}

    void Init(float block_seconds)
    {
        fall_    = std::pow(10.0f, -kFallDbPerSec * block_seconds / 20.0f);
        gr_fall_ = kGrFallDbPerSec * block_seconds;
    }

    // cpu: the callback's share of the block time; per_cycle: 1 / the cycles in a block, for
    // the engine's per-stage counts (0 leaves them at 0).
    void Block(const EngineMeters& e, float cpu, Seqlock<Meters>& out, float per_cycle = 0.0f)
    {
        for(int s = 0; s < kNumEngineStages; ++s)
        {
            m_.stage_cpu[s]  = static_cast<float>(e.stage_cycles[s]) * per_cycle;
            m_.stage_peak[s] = std::fmax(m_.stage_peak[s], m_.stage_cpu[s]);
        }
        bool in_clip = false, out_clip = false;
        for(int c = 0; c < 2; ++c)
        {
            m_.in_peak[c]   = std::fmax(e.in_peak[c], m_.in_peak[c] * fall_);
            m_.trim_peak[c] = std::fmax(e.trim_peak[c], m_.trim_peak[c] * fall_);
            m_.out_peak[c]  = std::fmax(e.out_peak[c], m_.out_peak[c] * fall_);
            in_clip         = in_clip || e.in_peak[c] >= 1.0f;
            out_clip        = out_clip || e.out_peak[c] > 1.0f; // the limiter's makeup lands on 1.0 exactly: not a clip
        }
        const bool clip = in_clip || out_clip;
        for(int b = 0; b < 3; ++b)
            m_.band_gr_db[b] = e.band_gr_db[b];
        m_.limiter_gr_db   = e.limiter_gr_db;
        m_.glitch.playing  = e.glitch_playing;
        m_.glitch.waiting  = e.glitch_waiting;
        m_.glitch.type     = e.glitch_type;
        m_.glitch.repeat   = static_cast<uint16_t>(e.glitch_repeat > 9999u ? 9999u : e.glitch_repeat);
        m_.glitch.wait     = e.glitch_wait;
        m_.limiter_gr_hold = std::fmax(e.limiter_gr_db, m_.limiter_gr_hold - gr_fall_);
        m_.cpu           = cpu;
        m_.cpu_peak      = std::fmax(m_.cpu_peak, cpu);
        m_.blocks += 1;
        m_.clips += clip ? 1u : 0u;
        m_.in_clips += in_clip ? 1u : 0u;
        m_.out_clips += out_clip ? 1u : 0u;
        m_.hot_blocks += cpu > kCpuHot ? 1u : 0u;
        m_.warm_blocks += cpu > kCpuWarm ? 1u : 0u;
        out.Write(m_);
    }
    void ResetCpuPeak()
    {
        m_.cpu_peak = 0.0f;
        for(float& p : m_.stage_peak)
            p = 0.0f;
    }
    // The clock the next Block publishes.
    void Clock(const ClockView& v) { m_.clock = v; }
    // The knob positions the next Block publishes.
    void Knobs(const float (&pos)[Meters::kKnobs])
    {
        for(int i = 0; i < Meters::kKnobs; ++i)
            m_.knob[i] = pos[i];
    }

    // The CV outs' voltages the next Block publishes.
    void CvVolts(const float (&v)[6])
    {
        for(int i = 0; i < 6; ++i)
            m_.cv_volts[i] = v[i];
    }

  private:
    Meters m_;
    float  fall_ = 1.0f, gr_fall_ = 0.0f;
};

} // namespace pollen::core
