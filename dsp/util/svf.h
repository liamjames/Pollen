// Pollen DSP: state-variable realisations of designed filters. Platform-free, header-only.
//
// Filters are designed as transfer functions in double (BiquadDesign) and run as
// trapezoidal state-variable filters (A. Simper, Cytomic, "Linear trapezoidal
// integrated SVF"). Any stable biquad maps onto one exactly:
//
//   H = m0 + m1 BP + m2 LP,   BP = s/(s^2 + k s + 1),  LP = 1/(s^2 + k s + 1),
//   s = (1/g) (1 - z^-1)/(1 + z^-1)
//
// Why not direct form: at low corners a direct-form denominator is 1 + a1 + a2 ~ w^2,
// which float cannot hold (a 5 Hz high-pass loses ~17% of it). The SVF's g ~ w/2 and
// k = 1/Q are well conditioned at any corner, and its state (integrator "currents")
// behaves well when coefficients move.
//
// Moving coefficients: ProcessRamp moves g, k and the mix linearly across the block.
// Any g > 0, k > 0 is a stable filter, so every point on the ramp is stable.
#pragma once
#include <cmath>
#include <complex>
#include "dsp/util/biquad.h"

namespace pollen::dsp
{
// ---------------------------------------------------------------- second order
struct Svf2Coefs
{
    float g = 0.1f, k = 1.0f; // corner (tan(w/2)) and damping (1/Q)
    float m0 = 1.0f, m1 = 0.0f, m2 = 0.0f;
};

struct Svf2State
{
    float ic1 = 0.0f, ic2 = 0.0f;
    void  Reset() { ic1 = ic2 = 0.0f; }
};

// Exact SVF form of a biquad design (poles inside the unit circle, not at z = -1).
inline Svf2Coefs ToSvf2(const BiquadDesign& d)
{
    const double D0 = 1.0 + d.a1 + d.a2, D1 = 2.0 * (1.0 - d.a2), D2 = 1.0 - d.a1 + d.a2;
    const double N0 = d.b0 + d.b1 + d.b2, N1 = 2.0 * (d.b0 - d.b2), N2 = d.b0 - d.b1 + d.b2;
    const double g = std::sqrt(D0 / D2), k = D1 / std::sqrt(D0 * D2);
    const double m0 = N2 / D2, m1 = N1 * g / D0 - m0 * k, m2 = N0 / D0 - m0;
    return {static_cast<float>(g), static_cast<float>(k), static_cast<float>(m0), static_cast<float>(m1),
            static_cast<float>(m2)};
}

inline void ProcessBlock(const Svf2Coefs& c, Svf2State& s, float* buf, int n)
{
    const float a1 = 1.0f / (1.0f + c.g * (c.g + c.k)), a2 = c.g * a1, a3 = c.g * a2;
    const float m0 = c.m0, m1 = c.m1, m2 = c.m2;
    float       ic1 = s.ic1, ic2 = s.ic2;
    for(int i = 0; i < n; ++i)
    {
        const float x  = buf[i];
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1            = 2.0f * v1 - ic1;
        ic2            = 2.0f * v2 - ic2;
        buf[i]         = m0 * x + m1 * v1 + m2 * v2;
    }
    s.ic1 = ic1;
    s.ic2 = ic2;
}

// Coefficients move linearly from `from` to `to` (reached on the last sample).
inline void ProcessRamp(const Svf2Coefs& from, const Svf2Coefs& to, Svf2State& s, float* buf, int n)
{
    if(n <= 0)
        return;
    const float inv = 1.0f / static_cast<float>(n);
    const float dg = (to.g - from.g) * inv, dk = (to.k - from.k) * inv;
    const float d0 = (to.m0 - from.m0) * inv, d1 = (to.m1 - from.m1) * inv, d2 = (to.m2 - from.m2) * inv;
    float       g = from.g, k = from.k, m0 = from.m0, m1 = from.m1, m2 = from.m2;
    float       ic1 = s.ic1, ic2 = s.ic2;
    for(int i = 0; i < n; ++i)
    {
        g += dg;
        k += dk;
        m0 += d0;
        m1 += d1;
        m2 += d2;
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float x  = buf[i];
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1            = 2.0f * v1 - ic1;
        ic2            = 2.0f * v2 - ic2;
        buf[i]         = m0 * x + m1 * v1 + m2 * v2;
    }
    s.ic1 = ic1;
    s.ic2 = ic2;
}

// Response of the float coefficients at w rad/sample (0 < w < pi), in double.
inline std::complex<double> Response(const Svf2Coefs& c, double w)
{
    const std::complex<double> s(0.0, std::tan(w * 0.5) / static_cast<double>(c.g));
    const std::complex<double> den = s * s + static_cast<double>(c.k) * s + 1.0;
    return static_cast<double>(c.m0) + (static_cast<double>(c.m1) * s + static_cast<double>(c.m2)) / den;
}

// ----------------------------------------------------------------- first order
// Trapezoidal one-pole: H = m0 + m1 LP, LP = 1/(1 + s).
struct Svf1Coefs
{
    float g = 0.1f;
    float m0 = 1.0f, m1 = 0.0f;
};

struct Svf1State
{
    float s = 0.0f;
    void  Reset() { s = 0.0f; }
};

// Exact form of a first-order design (b2 = a2 = 0, pole inside (-1, 1)).
inline Svf1Coefs ToSvf1(const BiquadDesign& d)
{
    const double g  = (1.0 + d.a1) / (1.0 - d.a1);
    const double m0 = (d.b0 - d.b1) / (1.0 - d.a1);
    const double m1 = (d.b0 + d.b1) / (1.0 + d.a1) - m0;
    return {static_cast<float>(g), static_cast<float>(m0), static_cast<float>(m1)};
}

inline void ProcessBlock(const Svf1Coefs& c, Svf1State& st, float* buf, int n)
{
    const float G = c.g / (1.0f + c.g), m0 = c.m0, m1 = c.m1;
    float       s = st.s;
    for(int i = 0; i < n; ++i)
    {
        const float x  = buf[i];
        const float v  = (x - s) * G;
        const float lp = v + s;
        s              = lp + v;
        buf[i]         = m0 * x + m1 * lp;
    }
    st.s = s;
}

inline void ProcessRamp(const Svf1Coefs& from, const Svf1Coefs& to, Svf1State& st, float* buf, int n)
{
    if(n <= 0)
        return;
    const float inv = 1.0f / static_cast<float>(n);
    const float dg = (to.g - from.g) * inv, d0 = (to.m0 - from.m0) * inv, d1 = (to.m1 - from.m1) * inv;
    float       g = from.g, m0 = from.m0, m1 = from.m1;
    float       s = st.s;
    for(int i = 0; i < n; ++i)
    {
        g += dg;
        m0 += d0;
        m1 += d1;
        const float x  = buf[i];
        const float v  = (x - s) * (g / (1.0f + g));
        const float lp = v + s;
        s              = lp + v;
        buf[i]         = m0 * x + m1 * lp;
    }
    st.s = s;
}

inline std::complex<double> Response(const Svf1Coefs& c, double w)
{
    const std::complex<double> s(0.0, std::tan(w * 0.5) / static_cast<double>(c.g));
    return static_cast<double>(c.m0) + static_cast<double>(c.m1) / (1.0 + s);
}

} // namespace pollen::dsp
