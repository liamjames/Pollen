// Pollen: the engine as the firmware's compiler builds it (hardware double precision,
// newlib-nano's libm, flush-to-zero), run on an emulated Cortex-M7: QEMU's mps2-an500,
// output over semihosting. `make arm-test`.
//
// Unicorn (make cpu-emu) has no double-precision FPU, so it can't run the filter
// designs as the module does. This checks that each block does what the host tests
// measured, on the module's arithmetic: a wrong result here and right on the host
// points at the ARM build (libm, FPU modes, code generation), not the DSP.
#include <cmath>
#include <cstdio>
#include "core/engine_map.h"
#include "core/params.h"
#include "dsp/analysis/spectrum.h"
#ifdef __arm__
#include "app/cmsis_fft.h" // CMSIS-DSP's FFT, as the firmware's scope runs it
#endif

using namespace pollen;
using core::ParamId;

namespace
{
Engine engine; // 37 KB: off the stack

// Output level of a sine through the engine, in dB relative to the input (left channel,
// after 200 blocks to settle).
double GainDb(const core::ParamSet& p, double hz, float amp, const core::KnobInputs& k = {})
{
    engine.Init(48000.0f);
    engine.Set(core::ToEngine(p, k));
    engine.Snap();
    static float in[2][48], out[2][48];
    double       acc = 0;
    long         t = 0, cnt = 0;
    for(int b = 0; b < 400; ++b)
    {
        for(int i = 0; i < 48; ++i, ++t)
            in[0][i] = in[1][i] = amp * static_cast<float>(std::sin(2.0 * 3.14159265358979 * hz * static_cast<double>(t) / 48000.0));
        const float* ip[2] = {in[0], in[1]};
        float*       op[2] = {out[0], out[1]};
        EngineMeters m;
        engine.Process(ip, op, 48, m);
        if(b >= 200)
            for(int i = 0; i < 48; ++i, ++cnt)
                acc += static_cast<double>(out[0][i]) * static_cast<double>(out[0][i]);
    }
    return 20.0 * std::log10(std::sqrt(acc / static_cast<double>(cnt)) / (static_cast<double>(amp) / std::sqrt(2.0)));
}

// The glitch (M6) in the engine: a FREEZE press held from 0.1 s on a 120 BPM grid, a
// sine through the chain; the output level over the last 1 s against the input's, and the
// repeats played. The glitch's timing runs in double (repeat lengths, the grid).
float ring[2u << 18]; // 2^18 frames: 5.5 s, more than the 2 s held
double GlitchDb(const core::ParamSet& p, double hz, uint32_t& repeats)
{
    engine.Init(48000.0f);
    engine.InitGlitch(ring, 1u << 18, 2026u);
    engine.Set(core::ToEngine(p));
    engine.Snap();
    static float in[2][48], out[2][48];
    const float  amp = 0.2f;
    double       acc = 0;
    long         t = 0, cnt = 0;
    for(int b = 0; b < 2000; ++b)
    {
        for(int i = 0; i < 48; ++i, ++t)
            in[0][i] = in[1][i] = amp * static_cast<float>(std::sin(2.0 * 3.14159265358979 * hz * static_cast<double>(t) / 48000.0));
        dsp::glitch::GridIn grid;
        grid.beat = static_cast<double>(b) * 48.0 / 24000.0;
        dsp::glitch::GateIn press;
        press.press = b == 100 ? 7 : -1;
        engine.SetTiming(grid, press);
        const float* ip[2] = {in[0], in[1]};
        float*       op[2] = {out[0], out[1]};
        EngineMeters m;
        engine.Process(ip, op, 48, m);
        if(b >= 1000)
            for(int i = 0; i < 48; ++i, ++cnt)
                acc += static_cast<double>(out[0][i]) * static_cast<double>(out[0][i]);
    }
    repeats = engine.GlitchState().Repeats();
    return 20.0 * std::log10(std::sqrt(acc / static_cast<double>(cnt)) / (static_cast<double>(amp) / std::sqrt(2.0)));
}

// The spectrum scope's reading (dB, TILT 0) of a column for 1 s of a sine.
template <class F>
double ScopeDb(double hz, int column)
{
    static dsp::Spectrum<F> s;
    s.Init();
    static float x[512];
    long         t = 0;
    for(int b = 0; b < 94; ++b)
    {
        for(float& v : x)
            v = 0.5f * static_cast<float>(std::sin(2.0 * 3.14159265358979 * hz * static_cast<double>(t++) / 48000.0));
        s.Push(x, 512);
    }
    return static_cast<double>(s.Raw()[column]);
}

int failures = 0;

void Check(const char* what, double got, double want, double tol)
{
    const bool ok = std::fabs(got - want) <= tol;
    std::printf("%-44s %+8.2f dB (host %+.2f)%s\n", what, got, want, ok ? "" : "  FAIL");
    failures += ok ? 0 : 1;
}
} // namespace

int main()
{
    core::ParamSet base;
    base.Defaults();
    base.Set(ParamId::kCompOn, 0);
    base.Set(ParamId::kLimOn, 0);
    base.Set(ParamId::kSatOn, 0);
    auto with = [&](ParamId id, float v) {
        core::ParamSet p = base;
        p.SetPhysical(id, v);
        return p;
    };
    core::ParamSet sat = base;
    sat.Set(ParamId::kSatOn, 1);

    // The host's figures for the same runs (this program built with g++ on x86-64). The
    // module differs in the last bits: GCC fuses multiply-adds on the M7, and FTZ is on.
    Check("flat, 100 Hz", GainDb(base, 100, 0.1f), 0.00, 0.05);
    Check("EQ LOW +12 dB, 60 Hz", GainDb(with(ParamId::kLowGain, 12), 60, 0.1f), 8.51, 0.05);
    Check("EQ TILT +6 dB, 10 kHz", GainDb(with(ParamId::kTilt, 6), 10000, 0.1f), 2.96, 0.05);
    core::KnobInputs k;
    k[core::kK3] = 1.0f;
    Check("K3 LOW fully right (+12 dB), 60 Hz", GainDb(base, 60, 0.1f, k), 8.51, 0.05);
    k             = {};
    k[core::kMiniL] = 1.0f;
    Check("mini L fully right (IN +12 dB)", GainDb(base, 1000, 0.01f, k), 12.0, 0.05);
    core::ParamSet s24 = sat;
    s24.SetPhysical(ParamId::kSatDrive, 24);
    Check("SAT DRIVE 24 dB, -6 dBFS", GainDb(s24, 1000, 0.5f), -5.76, 0.05);
    k              = {};
    k[core::kK7]   = 1.0f;
    Check("K7 full (SAT DRIVE 48 dB), -40 dBFS", GainDb(sat, 1000, 0.01f, k), 22.84, 0.05);

    // The glitch, held (M7): REPEAT at 1/32T (VARIATION at its default), then PITCH with
    // VARIATION 20% and the GLITCH FILTER low-passing (each repeat lower and darker)
    core::ParamSet glt = base;
    glt.Set(ParamId::kGlitchGrid, 1);  // 1/32T
    glt.Set(ParamId::kGlitchQuantise, 0);
    uint32_t reps = 0;
    Check("glitch REPEAT 1/32T held, 440 Hz", GlitchDb(glt, 440, reps), -0.02, 0.05);
    Check("glitch REPEAT 1/32T, repeats in 1.9 s", static_cast<double>(reps), 22, 0);
    glt.Set(ParamId::kGlitchGrid, 6); // 1/16
    glt.Set(ParamId::kGlitchType, 5); // PITCH
    glt.Set(ParamId::kGlitchVariation, 20);
    glt.Set(ParamId::kGlitchTone, -30); // the filter, low-pass
    Check("glitch PITCH + LP held, 2 kHz", GlitchDb(glt, 2000, reps), -15.88, 0.05);

    // The scope: Pollen's FFT, then CMSIS-DSP's against it
    using HostFft         = dsp::RealFft<1024>;
    const int    c1k      = dsp::spectrum::HzColumn(1000), c100 = dsp::spectrum::HzColumn(100);
    const double host_1k  = ScopeDb<HostFft>(1000, c1k), host_100 = ScopeDb<HostFft>(100, c100);
    Check("scope, 1 kHz sine at -6 dBFS (RealFft)", host_1k, 8.71, 0.05);
    Check("scope, 100 Hz sine at -6 dBFS (RealFft)", host_100, 17.58, 0.05);
#ifdef __arm__
    Check("scope, 1 kHz (CMSIS-DSP against RealFft)", ScopeDb<CmsisFft>(1000, c1k), host_1k, 0.01);
    Check("scope, 100 Hz (CMSIS-DSP against RealFft)", ScopeDb<CmsisFft>(100, c100), host_100, 0.01);
#endif

    std::printf("%s\n", failures == 0 ? "ARM CHECK PASSED" : "ARM CHECK FAILED");
    return 0;
}
