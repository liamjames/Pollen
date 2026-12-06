// Pollen DSP: biquad sections. Platform-free, header-only.
//
// Transposed direct form II, float state. Coefficients are designed in double
// (BiquadDesign) and converted once. First-order sections use the same type with
// b2 = a2 = 0.
//
// Moving coefficients: ProcessRamp interpolates linearly from one coefficient set
// to the next across a block. The stable region of (a1, a2) is a triangle, which is
// convex, so a straight line between two stable designs stays stable.
#pragma once
#include <complex>
#include "dsp/util/math.h"

namespace pollen::dsp
{
struct BiquadCoefs
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
};

struct BiquadState
{
    float z1 = 0.0f, z2 = 0.0f;
    void  Reset() { z1 = z2 = 0.0f; }
};

inline float Tick(const BiquadCoefs& c, BiquadState& s, float x)
{
    const float y = c.b0 * x + s.z1;
    s.z1          = c.b1 * x - c.a1 * y + s.z2;
    s.z2          = c.b2 * x - c.a2 * y;
    return y;
}

// In place, fixed coefficients.
inline void ProcessBlock(const BiquadCoefs& c, BiquadState& s, float* buf, int n)
{
    const float b0 = c.b0, b1 = c.b1, b2 = c.b2, a1 = c.a1, a2 = c.a2;
    float       z1 = s.z1, z2 = s.z2;
    for(int i = 0; i < n; ++i)
    {
        const float x = buf[i];
        const float y = b0 * x + z1;
        z1            = b1 * x - a1 * y + z2;
        z2            = b2 * x - a2 * y;
        buf[i]        = y;
    }
    s.z1 = z1;
    s.z2 = z2;
}

// In place, coefficients moving linearly from `from` (exclusive) to `to` (reached on
// the last sample).
inline void ProcessRamp(const BiquadCoefs& from, const BiquadCoefs& to, BiquadState& s, float* buf, int n)
{
    if(n <= 0)
        return;
    const float inv = 1.0f / static_cast<float>(n);
    const float d0 = (to.b0 - from.b0) * inv, d1 = (to.b1 - from.b1) * inv, d2 = (to.b2 - from.b2) * inv;
    const float da1 = (to.a1 - from.a1) * inv, da2 = (to.a2 - from.a2) * inv;
    float       b0 = from.b0, b1 = from.b1, b2 = from.b2, a1 = from.a1, a2 = from.a2;
    float       z1 = s.z1, z2 = s.z2;
    for(int i = 0; i < n; ++i)
    {
        b0 += d0;
        b1 += d1;
        b2 += d2;
        a1 += da1;
        a2 += da2;
        const float x = buf[i];
        const float y = b0 * x + z1;
        z1            = b1 * x - a1 * y + z2;
        z2            = b2 * x - a2 * y;
        buf[i]        = y;
    }
    s.z1 = z1;
    s.z2 = z2;
}

// Frequency response of float coefficients at w rad/sample (evaluated in double).
inline std::complex<double> Response(const BiquadCoefs& c, double w)
{
    const std::complex<double> z1 = std::polar(1.0, -w), z2 = z1 * z1;
    const std::complex<double> num
        = static_cast<double>(c.b0) + static_cast<double>(c.b1) * z1 + static_cast<double>(c.b2) * z2;
    const std::complex<double> den = 1.0 + static_cast<double>(c.a1) * z1 + static_cast<double>(c.a2) * z2;
    return num / den;
}

// Double-precision design.
struct BiquadDesign
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

    BiquadCoefs ToFloat() const
    {
        return {static_cast<float>(b0),
                static_cast<float>(b1),
                static_cast<float>(b2),
                static_cast<float>(a1),
                static_cast<float>(a2)};
    }
    std::complex<double> Response(double w) const
    {
        const std::complex<double> z1 = std::polar(1.0, -w), z2 = z1 * z1;
        return (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
    }
};

// R. Bristow-Johnson, "Audio EQ Cookbook". Bilinear, prewarped at w0 (rad/sample).
namespace rbj
{
    inline BiquadDesign Normalise(double b0, double b1, double b2, double a0, double a1, double a2)
    {
        return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
    }
    inline BiquadDesign Lowpass(double w0, double q)
    {
        const double c = std::cos(w0), alpha = std::sin(w0) / (2.0 * q);
        return Normalise((1.0 - c) * 0.5, 1.0 - c, (1.0 - c) * 0.5, 1.0 + alpha, -2.0 * c, 1.0 - alpha);
    }
    inline BiquadDesign Highpass(double w0, double q)
    {
        const double c = std::cos(w0), alpha = std::sin(w0) / (2.0 * q);
        return Normalise((1.0 + c) * 0.5, -(1.0 + c), (1.0 + c) * 0.5, 1.0 + alpha, -2.0 * c, 1.0 - alpha);
    }
    inline BiquadDesign Allpass(double w0, double q)
    {
        const double c = std::cos(w0), alpha = std::sin(w0) / (2.0 * q);
        return Normalise(1.0 - alpha, -2.0 * c, 1.0 + alpha, 1.0 + alpha, -2.0 * c, 1.0 - alpha);
    }
} // namespace rbj

} // namespace pollen::dsp
