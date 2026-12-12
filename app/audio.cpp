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
// it the grid and FREEZE's edges each block. Clock R is high while a glitch plays, CV 5
// is its repeat envelope (0 to +5 V), CV 6 a random value each glitch (0 to +5 V); M7's
// CV page will reroute them.
#include <cmath>
#include "app/app.h"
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
        core::KnobInputs k = ReadKnobs();
        shift.Process(k, store); // SHIFT: the primaries hold, the knobs move their shift parameters
        float                  pos[core::Meters::kKnobs];
        core::KnobPositions(k, pos);
        publisher.Knobs(pos); // for the touch view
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
        hw.SetClockOut(kali::CLOCK_R, m.glitch_playing);
        hw.SetCvOut(kali::CV_OUT_5, 5.0f * m.glitch_env);
        hw.SetCvOut(kali::CV_OUT_6, 5.0f * m.glitch_random);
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

        // SCOPE: OUT is what leaves the jacks, IN the converters; a take (MATCH -> CAPTURE)
        // listens to its own source, in MONO
        const int8_t  take   = take_source;
        const bool    src_in = take != 0 ? take == 1 : store.Get(core::ParamId::kScopeSource) == 1;
        const int32_t ch     = take != 0 ? 0 : store.Get(core::ParamId::kScopeChannel);
        float         mono[kMaxBlock];
        const int     n = static_cast<int>(size) < kMaxBlock ? static_cast<int>(size) : kMaxBlock;
        for(int i = 0; i < n; ++i)
            mono[i] = src_in ? core::ScopeMix(ch, in[0][i], in[1][i]) : core::ScopeMix(ch, out[0][i], out[1][i]);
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
