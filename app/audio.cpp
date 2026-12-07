// Pollen firmware: the audio callback. M1: passthrough with IN TRIM and BYPASS, the
// power-up fade-in, and the meters (peaks, clips, CPU from the DWT cycle counter).
// The engine replaces the passthrough in M3.
#include <cmath>
#include "app/app.h"
#include "dsp/util/math.h"
#include "dsp/util/smooth.h"

namespace pollen::app
{
namespace
{
    using core::ParamId;

    core::MeterPublisher publisher;
    dsp::Smooth2         trim;            // linear gain, glides ~5 ms
    float                k_trim       = 1.0f;
    float                trim_target  = 1.0f;
    int32_t              trim_raw     = INT32_MIN; // the IN TRIM / BYPASS seen last, to skip the pow
    int32_t              bypass_raw   = -1;
    uint32_t             fade_left    = 0, fade_len = 1; // samples of fade-in to go
    float                cycles_block = 1.0f;            // CPU cycles in one block's time

    void Callback(daisy::AudioHandle::InputBuffer in, daisy::AudioHandle::OutputBuffer out, size_t size)
    {
        const uint32_t t0 = kali::Cycles::Now();
        hw.ProcessAllControls();
        commands.Drain(store);

        const int32_t tr = store.Get(ParamId::kInTrim), by = store.Get(ParamId::kBypass);
        if(tr != trim_raw || by != bypass_raw)
        {
            trim_raw    = tr;
            bypass_raw  = by;
            trim_target = by ? 1.0f : dsp::DbToGain(store.Physical(ParamId::kInTrim));
        }

        EngineMeters m;
        for(size_t i = 0; i < size; ++i)
        {
            float g = trim.Next(trim_target, k_trim);
            if(fade_left > 0)
            {
                // Raised-cosine-like smoothstep from silence: no corner, no thump.
                const float x = 1.0f - static_cast<float>(fade_left) / static_cast<float>(fade_len);
                g *= x * x * (3.0f - 2.0f * x);
                --fade_left;
            }
            for(int c = 0; c < 2; ++c)
            {
                const float x = in[c][i];
                const float y = x * g;
                out[c][i]     = y;
                m.in_peak[c]  = std::fmax(m.in_peak[c], std::fabs(x));
                m.out_peak[c] = std::fmax(m.out_peak[c], std::fabs(y));
            }
        }
        trim.Settle(trim_target, 1e-6f);

        const float cpu = static_cast<float>(kali::Cycles::Now() - t0) / cycles_block;
        publisher.Block(m, cpu, meters);
    }
} // namespace

void StartAudio()
{
    const float fs    = hw.AudioSampleRate();
    const auto  block = static_cast<float>(hw.AudioBlockSize());
    kali::Cycles::Init();
    cycles_block = static_cast<float>(daisy::System::GetSysClkFreq()) * block / fs;
    publisher.Init(block / fs);
    k_trim    = 1.0f - std::exp(-1.0f / (0.005f * fs));
    fade_len  = static_cast<uint32_t>(kFadeInMs * 0.001f * fs);
    fade_left = fade_len;
    trim_raw  = INT32_MIN;
    // Start the trim at its target so the fade-in is the only ramp.
    trim_target = store.Get(ParamId::kBypass) ? 1.0f : dsp::DbToGain(store.Physical(ParamId::kInTrim));
    trim.Snap(trim_target);
    hw.StartAudio(Callback);
}

} // namespace pollen::app
