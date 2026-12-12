// Pollen firmware: the audio callback. The mastering engine (dsp/engine.h) on the
// store's settings and the knobs, the power-up fade-in, the clock (clock.cpp), and the
// meters (peaks, gain reduction, CPU from the DWT cycle counter).
//
// The engine's settings are rebuilt (core::ToEngine) only when something moved: a UI
// edit, a command (preset load, INIT ALL), or a knob by more than kKnobStep. Knobs:
// K1 IN TRIM, K6 COMP, K7 SAT, K8 LIMIT, mini L TILT (core/engine_map.h). Each block
// of the engine glides to its new settings itself.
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

    Engine               engine;          // 37 KB, in DTCM with the rest of .bss
    core::ParamSet       live;            // the store as the engine last saw it
    core::KnobInputs     knobs_applied;   // the knob positions the engine last saw
    uint32_t             edits_seen   = 0;
    core::MeterPublisher publisher;
    uint32_t             fade_left    = 0, fade_len = 1; // samples of fade-in to go
    float                cycles_block = 1.0f;            // CPU cycles in one block's time

    core::KnobInputs ReadKnobs()
    {
        core::KnobInputs k;
        k.trim  = hw.GetKnob(kali::KNOB_1);
        k.comp  = hw.GetKnob(kali::KNOB_6);
        k.sat   = hw.GetKnob(kali::KNOB_7);
        k.limit = hw.GetKnob(kali::KNOB_8);
        k.tilt  = hw.GetMini(kali::MINI_LEFT) - 0.5f;
        k.output = hw.GetMini(kali::MINI_RIGHT) - 1.0f;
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
        const core::KnobInputs k = ReadKnobs();
        float                  pos[core::Meters::kKnobs];
        core::KnobPositions(k, pos);
        publisher.Knobs(pos); // for the touch view
        const bool knob = Moved(k.trim, knobs_applied.trim) || Moved(k.comp, knobs_applied.comp) || Moved(k.sat, knobs_applied.sat)
                          || Moved(k.limit, knobs_applied.limit) || Moved(k.tilt, knobs_applied.tilt)
                          || Moved(k.output, knobs_applied.output);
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
        publisher.Clock(ClockBlock(static_cast<int>(size), engine.Latency())); // SYNC's edges first: their stamps are fresh
        const bool commanded = commands.Drain(store) > 0;
        Follow(commanded);

        EngineMeters m;
        engine.Process(in, out, static_cast<int>(size), m);

        if(fade_left > 0)
            for(size_t i = 0; i < size && fade_left > 0; ++i, --fade_left)
            {
                // Smoothstep from silence: no corner, no thump.
                const float x = 1.0f - static_cast<float>(fade_left) / static_cast<float>(fade_len);
                const float g = x * x * (3.0f - 2.0f * x);
                out[0][i] *= g;
                out[1][i] *= g;
            }

        // SCOPE: OUT is what leaves the jacks, IN the converters
        const bool    src_in = store.Get(core::ParamId::kScopeSource) == 1;
        const int32_t ch     = store.Get(core::ParamId::kScopeChannel);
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
    knobs_applied = ReadKnobs();
    edits_seen    = store.Edits();
    store.Snapshot(live);
    Apply();
    engine.Snap();
    hw.StartAudio(Callback);
}

} // namespace pollen::app
