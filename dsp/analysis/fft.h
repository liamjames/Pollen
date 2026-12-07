// Pollen DSP: a real FFT with CMSIS-DSP's interface and output packing. Platform-free.
//
// Forward(in, out) takes N real samples (and, like arm_rfft_fast_f32, may overwrite
// them) and writes the N/2 + 1 bins of X[k] = sum x[n] e^(-j 2 pi k n / N) packed into N
// floats: out[0] = Re X[0], out[1] = Re X[N/2] (both are real), then Re, Im of X[1] to
// X[N/2 - 1]. So the firmware can put arm_rfft_fast_f32 behind the same interface
// (app/), and the host and the tests run this one.
//
// How: the N reals as N/2 complex values (even samples real, odd imaginary), an
// iterative radix-2 complex FFT of N/2 points, then the split into the real spectrum.
// Tables are designed in double at Init.
#pragma once
#include <cmath>
#include <cstdint>

namespace pollen::dsp
{
template <int N>
class RealFft
{
    static_assert(N >= 16 && (N & (N - 1)) == 0, "a power of two");
    static constexpr int kHalf = N / 2;

  public:
    static constexpr int kSize = N;

    RealFft() {}

    void Init()
    {
        int bits = 0;
        while((1 << bits) < kHalf)
            ++bits;
        for(int i = 0; i < kHalf; ++i)
        {
            int r = 0;
            for(int b = 0; b < bits; ++b)
                r |= ((i >> b) & 1) << (bits - 1 - b);
            rev_[i] = static_cast<uint16_t>(r);
        }
        constexpr double kTwoPi = 6.283185307179586476925;
        for(int k = 0; k < kHalf / 2; ++k) // the complex FFT's twiddles, e^(-j 2 pi k / (N/2))
        {
            const double a = -kTwoPi * k / kHalf;
            tw_[2 * k]     = static_cast<float>(std::cos(a));
            tw_[2 * k + 1] = static_cast<float>(std::sin(a));
        }
        for(int k = 0; k < kHalf; ++k) // the split's, e^(-j 2 pi k / N)
        {
            const double a  = -kTwoPi * k / N;
            sp_[2 * k]     = static_cast<float>(std::cos(a));
            sp_[2 * k + 1] = static_cast<float>(std::sin(a));
        }
    }

    void Forward(float* in, float* out) const
    {
        // ---- N/2-point complex FFT of z[n] = x[2n] + j x[2n+1], in out[], bit-reversed in
        for(int i = 0; i < kHalf; ++i)
        {
            const int r    = rev_[i];
            out[2 * i]     = in[2 * r];
            out[2 * i + 1] = in[2 * r + 1];
        }
        for(int len = 2; len <= kHalf; len <<= 1)
        {
            const int half = len >> 1, step = kHalf / len;
            for(int s = 0; s < kHalf; s += len)
                for(int k = 0; k < half; ++k)
                {
                    const float wr = tw_[2 * k * step], wi = tw_[2 * k * step + 1];
                    float*      a  = &out[2 * (s + k)];
                    float*      b  = &out[2 * (s + k + half)];
                    const float tr = b[0] * wr - b[1] * wi;
                    const float ti = b[0] * wi + b[1] * wr;
                    b[0]           = a[0] - tr;
                    b[1]           = a[1] - ti;
                    a[0] += tr;
                    a[1] += ti;
                }
        }
        // ---- split: X[k] = (Z[k] + conj Z[N/2-k]) / 2 - j W^k (Z[k] - conj Z[N/2-k]) / 2
        const float z0r = out[0], z0i = out[1];
        for(int k = 1; k < kHalf / 2 + 1; ++k)
        {
            const int   m   = kHalf - k;
            const float ar  = out[2 * k], ai = out[2 * k + 1];
            const float br  = out[2 * m], bi = out[2 * m + 1];
            const float er  = 0.5f * (ar + br), ei = 0.5f * (ai - bi); // even part
            const float orr = 0.5f * (ai + bi), oi = 0.5f * (br - ar); // odd part (times -j)
            const float wr = sp_[2 * k], wi = sp_[2 * k + 1];
            const float tr = orr * wr - oi * wi, ti = orr * wi + oi * wr;
            out[2 * k]     = er + tr;
            out[2 * k + 1] = ei + ti;
            if(m != k)
            {
                // X[N/2 - k] = conj(E) - conj(W^k O)... with W^(N/2-k) = -conj(W^k)
                out[2 * m]     = er - tr;
                out[2 * m + 1] = -ei + ti;
            }
        }
        out[0] = z0r + z0i; // X[0]
        out[1] = z0r - z0i; // X[N/2]
    }

  private:
    uint16_t rev_[kHalf] = {};
    float    tw_[kHalf]  = {}; // kHalf / 2 complex
    float    sp_[N]      = {}; // kHalf complex
};

} // namespace pollen::dsp
