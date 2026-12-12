// Pollen host tests: run DSP blocks over whole signals, in 48-sample blocks.
#pragma once
#include <vector>
#include "dsp/master/crossover.h"
#include "dsp/master/eq.h"
#include "dsp/master/multiband.h"
#include "dsp/util/biquad.h"

namespace run
{
constexpr int kBlock = 48;

inline std::vector<float> Impulse(int n)
{
    std::vector<float> x(n, 0.0f);
    x[0] = 1.0f;
    return x;
}

// Mono through an Eq, in place. on_block(i) is called before block i (to move targets).
template <typename F>
void Eq(pollen::dsp::Eq& eq, std::vector<float>& x, F on_block)
{
    for(size_t i = 0; i < x.size(); i += kBlock)
    {
        on_block(int(i / kBlock));
        float* p = &x[i];
        const int n = int(std::min<size_t>(kBlock, x.size() - i));
        eq.Process(&p, 1, n);
    }
}
inline void Eq(pollen::dsp::Eq& eq, std::vector<float>& x)
{
    Eq(eq, x, [](int) {});
}

struct Bands
{
    std::vector<float> low, mid, high;
    std::vector<float> Sum() const
    {
        std::vector<float> s(low.size());
        for(size_t i = 0; i < s.size(); ++i)
            s[i] = low[i] + mid[i] + high[i];
        return s;
    }
};
template <typename F>
Bands Crossover(pollen::dsp::Crossover& xo, const std::vector<float>& x, F on_block)
{
    Bands b{std::vector<float>(x.size()), std::vector<float>(x.size()), std::vector<float>(x.size())};
    for(size_t i = 0; i < x.size(); i += kBlock)
    {
        on_block(int(i / kBlock));
        const float* in = &x[i];
        float *      l = &b.low[i], *m = &b.mid[i], *h = &b.high[i];
        xo.Process(&in, &l, &m, &h, 1, int(std::min<size_t>(kBlock, x.size() - i)));
    }
    return b;
}
inline Bands Crossover(pollen::dsp::Crossover& xo, const std::vector<float>& x)
{
    return Crossover(xo, x, [](int) {});
}

// Stereo through a Multiband, in place.
template <typename F>
void Multiband(pollen::dsp::Multiband& mb, std::vector<float>& l, std::vector<float>& r, F on_block)
{
    for(size_t i = 0; i < l.size(); i += kBlock)
    {
        on_block(int(i / kBlock));
        mb.Process(&l[i], &r[i], int(std::min<size_t>(kBlock, l.size() - i)));
    }
}
inline void Multiband(pollen::dsp::Multiband& mb, std::vector<float>& l, std::vector<float>& r)
{
    Multiband(mb, l, r, [](int) {});
}

// Click detector: the signal through an 8th-order Butterworth high-pass at 6 kHz.
// A test tone well below that (100-300 Hz) and smooth parameter moves leave almost
// nothing up there; a discontinuity leaves a broadband spike.
inline std::vector<float> ClickResidual(const std::vector<float>& y, double hz = 6000.0)
{
    using namespace pollen::dsp;
    const double q[4] = {0.50979557910415917, 0.60134488693504529, 0.89997622313641570, 2.5629154477415055};
    std::vector<float> r = y;
    for(double qi : q)
    {
        BiquadState s;
        ProcessBlock(rbj::Highpass(2.0 * kPiD * hz / 48000.0, qi).ToFloat(), s, r.data(), int(r.size()));
    }
    return r;
}

// A tone with a 50 ms raised-cosine fade-in, so its start makes no click of its own.
inline std::vector<float> SoftTone(double hz, double amp, int n)
{
    std::vector<float> x(n);
    const int fade = 2400;
    for(int i = 0; i < n; ++i)
    {
        double g = i < fade ? 0.5 - 0.5 * std::cos(3.14159265358979 * i / fade) : 1.0;
        x[i]     = float(amp * g * std::sin(2.0 * 3.14159265358979 * hz * i / 48000.0));
    }
    return x;
}
} // namespace run
