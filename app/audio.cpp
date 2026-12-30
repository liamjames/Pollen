// Pollen firmware: the audio callback. The mastering engine (dsp/engine.h) on the
// store's settings and the knobs, the power-up fade-in, the clock (clock.cpp), and the
// meters (peaks, gain reduction, CPU from the DWT cycle counter).
//
// The engine's settings are rebuilt (core::ToEngine) only when something moved: a UI
// edit, a command (preset load, INIT ALL), or a knob by more than kKnobStep. Knobs
// (docs/plans/TARGETS.md): K1 TYPE, K2 VARIATION, K3 LOW, K4 MID, K5 HIGH, K6 COMP,
// K7 SAT DRIVE, K8 WIDTH, mini L IN, mini R LIMIT (core/engine_map.h); with SHIFT held
// they hold still while the knobs move their shift parameters (core/shift.h). Each block
// of the engine glides to its new settings itself.
//
// The glitch (M6): its recorder is 2^21 frames (43.7 s, 16 MB) in SDRAM; the clock gives
// it the grid and FREEZE's edges each block.
//
// The CV outs (M7 part 2, the CV page): once a block each out's SOURCE through its
// POLARITY and OFFSET (core/cv_sources.h); DIFF L / M / H come from the main loop
// (cv_diff_db, match.cpp). CLOCK R's gate by CLOCK R: OFF, GLITCH (high while a glitch
// plays), BEAT / BAR (a kPulseMs pulse at each beat / beat 1), CLOCK (Clock L's).
#include <cmath>
#include "app/app.h"
#include "core/cv_sources.h"
#include "core/engine_map.h"
#include "core/scope.h"
#include "dsp/engine.h"

namespace pollen::app
{
namespace
{
    // A knob must move this far (of its 0..1 travel) to change the engine's settings:
    // the ADC's last bits flicker. The widest knob range (SAT, 480 raw steps) then moves
    // in 0.2 dB steps, which the engine's smoothing glides across.
    constexpr float kKnobStep = 1.0f / 256.0f;
    constexpr int   kMaxBlock = 256; // the scope's mono mix, on the stack

    Engine               engine;          // 38 KB, in DTCM with the rest of .bss
    constexpr uint32_t   kGlitchFrames = 1u << 21;
    DSY_SDRAM_BSS float  glitch_ring[2 * kGlitchFrames]; // not zeroed: the recorder reads silence until written
    core::ParamSet       live;            // the store as the engine last saw it
    core::KnobInputs     knobs_applied;   // the knob positions the engine last saw
    uint32_t             edits_seen   = 0;
    core::MeterPublisher publisher;
    core::match::WindowSum match_sum; // the rolling targets' 5 ms windows (match.cpp)
    uint32_t             fade_left    = 0, fade_len = 1; // samples of fade-in to go
    float                cycles_block = 1.0f;            // CPU cycles in one block's time
    core::LevelFollower  in_level, out_level;               // CV: IN LVL, OUT LVL
    constexpr float      kPulseMs    = 10.0f;               // CLOCK R's BEAT / BAR pulse
    int                  pulse_left  = 0;                   // samples of it to go
    int                  pulse_len   = 480;
    int64_t              beat_seen   = 0;                   // the whole beat at the last block

    core::KnobInputs ReadKnobs()
    {
        static constexpr kali::Knob kKnobs[8] = {kali::KNOB_1, kali::KNOB_2, kali::KNOB_3, kali::KNOB_4,
                                                 kali::KNOB_5, kali::KNOB_6, kali::KNOB_7, kali::KNOB_8};
        core::KnobInputs k;
        for(int i = 0; i < 8; ++i)
            k[i] = hw.GetKnob(kKnobs[i]);
        k[core::kMiniL] = hw.GetMini(kali::MINI_LEFT);
        k[core::kMiniR] = hw.GetMini(kali::MINI_RIGHT);
        return k;
    }

    bool Moved(float a, float b) { return std::fabs(a - b) >= kKnobStep; }

    uint8_t level_applied = 0; // the overload level the engine last saw

    // The settings, less what the overload response has turned off.
    void Apply()
    {
        level_applied = overload_level;
        auto e        = core::ToEngine(live, knobs_applied);
        if(level_applied >= core::OverloadGuard::kTruePeakOff)
            e.limiter.true_peak = dsp::TruePeak::kOff;
        engine.Set(e);
    }

    // Rebuild the engine's settings if the store or a knob moved.
    void Follow(bool commanded)
    {
        const core::KnobInputs raw = ReadKnobs();
        core::KnobInputs       k   = raw;
        shift.Process(k, store); // SHIFT: the primaries hold, the knobs move their shift parameters
        float pos[core::Meters::kKnobs];
        core::KnobPositions(raw, pos); // where the knobs really are: SHIFT holds k still, and the
        publisher.Knobs(pos);          // touch view has to see a shifted knob turn
        bool knob = false;
        for(int i = 0; i < core::kNumKnobs; ++i)
            knob = knob || Moved(k[i], knobs_applied[i]);
        const uint32_t edits = store.Edits();
        if(!knob && !commanded && edits == edits_seen && overload_level == level_applied)
            return;
        if(knob)
            knobs_applied = k;
        edits_seen = edits;
        store.Snapshot(live);
        Apply();
    }

    // The CV outs and Clock R, from this block's meters and the grid at its first sample.
    using core::ParamId;
    void CvBlock(const EngineMeters& m, const dsp::glitch::GridIn& grid, int size)
    {
        core::CvInputs in;
        for(int b = 0; b < 3; ++b)
        {
            in.gr_db[b]   = m.band_gr_db[b];
            in.diff_db[b] = cv_diff_db[b];
        }
        in.lim_gr_db      = m.limiter_gr_db;
        in.env            = m.glitch_env;
        in.random         = 2.0f * m.glitch_random - 1.0f;
        in.in_db          = in_level.Process(std::fmax(m.trim_peak[0], m.trim_peak[1]));
        in.out_db         = out_level.Process(std::fmax(m.out_peak[0], m.out_peak[1]));
        const double beat = grid.beat;
        const double bar  = static_cast<double>(grid.bar > 0 ? grid.bar : 4);
        in.beat_phase     = static_cast<float>(beat - std::floor(beat));
        in.bar_phase      = static_cast<float>((beat - bar * std::floor(beat / bar)) / bar);

        float volts[core::kNumCvOuts];
        for(int o = 0; o < core::kNumCvOuts; ++o)
        {
            const auto s = static_cast<core::CvSource>(live.Get(core::OutId(ParamId::kCvSource, o)));
            const auto p = static_cast<core::CvPolarity>(live.Get(core::OutId(ParamId::kCvPolarity, o)));
            volts[o]     = core::CvVolts(s, p, live.Physical(core::OutId(ParamId::kCvOffset, o)), in);
            hw.SetCvOut(kali::CV_OUT_1 + o, volts[o]); // outs 1-4 send over SPI only when the code changes
        }
        publisher.CvVolts(volts);

        // Clock R: BEAT and BAR start a pulse when the grid crosses a beat (or a bar's first)
        const int32_t cr    = live.Get(ParamId::kClockRSource);
        const auto    whole = static_cast<int64_t>(std::floor(beat));
        if(whole != beat_seen)
        {
            const int64_t b = static_cast<int64_t>(bar);
            if(cr == 2 || (cr == 3 && ((whole % b) + b) % b == 0))
                pulse_left = pulse_len;
            beat_seen = whole;
        }
        bool gate = false;
        switch(cr)
        {
            case 1: gate = m.glitch_playing; break;
            case 2:
            case 3: gate = pulse_left > 0; break;
            case 4: gate = clock_l_high; break;
            default: break;
        }
        pulse_left = pulse_left > size ? pulse_left - size : 0;
        hw.SetClockOut(kali::CLOCK_R, gate);
    }

    void Callback(daisy::AudioHandle::InputBuffer in, daisy::AudioHandle::OutputBuffer out, size_t size)
    {
        const uint32_t t0 = kali::Cycles::Now();
        hw.ProcessAllControls();
        dsp::glitch::GridIn grid;
        dsp::glitch::GateIn freeze;
        publisher.Clock(ClockBlock(static_cast<int>(size), engine.Latency(), grid, freeze)); // the gates first: their stamps are fresh
        const bool commanded = commands.Drain(store) > 0;
        Follow(commanded);

        EngineMeters m;
        engine.SetTiming(grid, freeze);
        engine.Process(in, out, static_cast<int>(size), m);
        CvBlock(m, grid, static_cast<int>(size));
        core::match::Window w;
        if(match_sum.Add(m.sums, m.band_gr_db, m.glitch_playing, w))
            match_ring.Push(w); // full: the main loop is stalled, the window dropped

        if(fade_left > 0)
            for(size_t i = 0; i < size && fade_left > 0; ++i, --fade_left)
            {
                // Smoothstep from silence: no corner, no thump.
                const float x = 1.0f - static_cast<float>(fade_left) / static_cast<float>(fade_len);
                const float g = x * x * (3.0f - 2.0f * x);
                out[0][i] *= g;
                out[1][i] *= g;
            }

        // The analyser: always what leaves the jacks, in mono (the tone targets and TONE's
        // spectrum need exactly that; SOURCE and CHANNEL retired 2026-12-13)
        float     mono[kMaxBlock];
        const int n = static_cast<int>(size) < kMaxBlock ? static_cast<int>(size) : kMaxBlock;
        for(int i = 0; i < n; ++i)
            mono[i] = core::ScopeMix(0, out[0][i], out[1][i]);
        scope_ring.Push(mono, n);

        if(reset_cpu_peaks)
        {
            publisher.ResetCpuPeak();
            reset_cpu_peaks = false;
        }
        const uint32_t spent = kali::Cycles::Now() - t0;
        callback_cycles      = callback_cycles + spent;
        publisher.Block(m, static_cast<float>(spent) / cycles_block, meters, 1.0f / cycles_block);
    }
} // namespace

void StartAudio()
{
    // Denormals flushed to zero (ARCHITECTURE.md, Code conventions), in the audio
    // interrupt too: an exception's FP context starts from FPDSCR.
    FPU->FPDSCR |= FPU_FPDSCR_FZ_Msk;
    __set_FPSCR(__get_FPSCR() | FPU_FPDSCR_FZ_Msk);

    const float fs    = hw.AudioSampleRate();
    const auto  block = static_cast<float>(hw.AudioBlockSize());
    kali::Cycles::Init();
    engine.SetClock(&kali::Cycles::Now); // the DEBUG page's per-stage figures
    cycles_block = static_cast<float>(daisy::System::GetSysClkFreq()) * block / fs;
    ClockInit(fs, cycles_block / block);
    publisher.Init(block / fs);
    in_level.Init(fs / block);
    out_level.Init(fs / block);
    pulse_len = static_cast<int>(kPulseMs * 0.001f * fs);
    fade_len  = static_cast<uint32_t>(kFadeInMs * 0.001f * fs);
    fade_left = fade_len;

    // The engine starts on the boot state, already there (no glide from defaults).
    engine.Init(fs);
    engine.InitGlitch(glitch_ring, kGlitchFrames, kali::Cycles::Now() | 1u); // a new random sequence each power-up
    knobs_applied = ReadKnobs();
    edits_seen    = store.Edits();
    store.Snapshot(live);
    Apply();
    engine.Snap();
    hw.StartAudio(Callback);
}

} // namespace pollen::app
