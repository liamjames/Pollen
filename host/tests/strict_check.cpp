// Compiled (not run) with the firmware's warning set: -Wdouble-promotion,
// -Wfloat-conversion, no exceptions, no RTTI. Instantiates every DSP block so
// their headers are checked as the module will build them.
#include "dsp/master/crossover.h"
#include "dsp/master/eq.h"

void StrictCheck(float* const* ch, float* const* l, float* const* m, float* const* h, int n)
{
    static pollen::dsp::Eq        eq;
    static pollen::dsp::Crossover xo;
    eq.Init();
    eq.SetTarget(pollen::dsp::EqSettings{});
    eq.Process(ch, 2, n);
    (void)eq.Response(1000.0f);
    xo.Init();
    xo.SetTarget(100.0f, 3000.0f);
    xo.Process(ch, l, m, h, 2, n);
}

#include "dsp/master/multiband.h"

void StrictCheckMultiband(float* l, float* r, int n)
{
    static pollen::dsp::Multiband mb;
    mb.Init();
    mb.SetTarget(pollen::dsp::MultibandSettings{});
    mb.Process(l, r, n);
    (void)mb.GainReductionDb(0);
}

#include "dsp/master/limiter.h"

void StrictCheckLimiter(float* l, float* r, int n)
{
    static pollen::dsp::Limiter lim;
    lim.Init();
    lim.Set(pollen::dsp::LimiterSettings{});
    lim.Process(l, r, n);
    (void)lim.Latency();
    (void)lim.TakeGainReductionDb();
    (void)lim.TakeOverRatio();
}

#include "dsp/master/saturator.h"

void StrictCheckSaturator(float* l, float* r, int n)
{
    static pollen::dsp::Saturator sat;
    sat.Init();
    sat.Set(pollen::dsp::SaturatorSettings{});
    sat.Process(l, r, n);
}

#include "dsp/engine.h"

void StrictCheckEngine(const float* const* in, float* const* out, int n)
{
    static pollen::Engine e;
    e.Init();
    e.Set(pollen::EngineParams{});
    pollen::EngineMeters m;
    e.Process(in, out, n, m);
    (void)e.Latency();
}
