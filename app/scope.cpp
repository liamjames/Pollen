// Pollen firmware: the spectrum scope (SCOPE.md, Spectrum scope; ARCHITECTURE.md, What
// runs where). The callback mixes SCOPE's SOURCE and CHANNEL into scope_ring; the main
// loop runs dsp::Spectrum on it with CMSIS-DSP's FFT, 512 samples at a time, and hands
// each frame to the UI.
//
// Memory: the analyser (49 KB) is in DTCM with the rest of .bss; the ring (8 KB) in the
// D2 SRAM's .sram1_bss, where libDaisy's DMA buffers leave room. NOLOAD sections aren't
// zeroed at power-up: the constructors set what must start at zero.
//
// Its cost is measured with the DWT cycle counter, less the cycles the audio callback
// took while the analyser was interrupted (callback_cycles), over one-second windows.
#include <cstring>
#include "app/app.h"
#include "app/cmsis_fft.h"
#include "core/scope.h"
#include "dsp/analysis/spectrum.h"
#include "ui/ui.h"

namespace pollen::app
{
__attribute__((section(".sram1_bss"))) core::ScopeRing<kScopeRing> scope_ring;
volatile uint32_t                                                    callback_cycles = 0;

namespace
{
    using core::ParamId;

    dsp::Spectrum<CmsisFft> spectrum;
    core::ScopeData         frame;
    float                   chunk[512];
    float                   fall_set = -1.0f, avg_set = -1.0f;
    uint32_t                window_start = 0, window_cycles = 0; // the CPU figure's window
    uint32_t                cycles_per_s = 1;
    bool                    refs_changed = false;
} // namespace

void SetScopeReference(int slot, bool valid, const core::RefTrace& t)
{
    std::memcpy(frame.ref[slot], t.shape, sizeof(frame.ref[slot]));
    frame.ref_level[slot] = t.level;
    frame.ref_valid[slot] = valid;
    refs_changed          = true;
}

void InitScope(float sample_rate)
{
    spectrum.Init(sample_rate);
    cycles_per_s = daisy::System::GetSysClkFreq();
    window_start = kali::Cycles::Now();
}

bool RunScope(ui::Ui& ui)
{
    // AVG TIME retired (M7): the average is the rolling targets' 8 s
    const float fall = store.Physical(ParamId::kScopeFall), avg = 8.0f;
    if(fall != fall_set || avg != avg_set)
    {
        fall_set = fall;
        avg_set  = avg;
        spectrum.SetFall(fall);
        spectrum.SetAverage(avg);
    }
    bool shown = false;
    if(refs_changed)
    {
        refs_changed = false;
        ui.Scope(frame);
        shown = true;
    }
    while(scope_ring.Available() >= 512)
    {
        const uint32_t t0 = kali::Cycles::Now(), cb0 = callback_cycles;
        scope_ring.Pop(chunk, 512);
        const bool done = spectrum.Push(chunk, 512);
        if(done)
        {
            const float* live = spectrum.Live();
            for(int c = 0; c < core::ScopeData::kColumns; ++c)
            {
                frame.live[c] = live[c];
                frame.avg[c]  = spectrum.Average(c);
            }
            frame.frames = spectrum.Frames();
            MatchFrame(spectrum.Raw()); // a take's spectrum
        }
        window_cycles += (kali::Cycles::Now() - t0) - (callback_cycles - cb0);
        if(done)
        {
            ui.Scope(frame);
            shown = true;
        }
    }
    const uint32_t now = kali::Cycles::Now();
    if(now - window_start >= cycles_per_s)
    {
        frame.cpu     = static_cast<float>(window_cycles) / static_cast<float>(now - window_start);
        window_cycles = 0;
        window_start  = now;
    }
    return shown;
}

float ScopeCpu() { return frame.cpu; }

const float* ScopeAverageOut()
{
    // the tone targets compare the output's average: not while the scope shows IN or a
    // single channel, or a take of IN has it
    const bool out = take_source == 2
                     || (take_source == 0 && store.Get(ParamId::kScopeSource) == 0 && store.Get(ParamId::kScopeChannel) == 0);
    return out && frame.frames > 0 ? frame.avg : nullptr;
}

} // namespace pollen::app
