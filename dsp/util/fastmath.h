// Pollen DSP: fast log2 / exp2 and dB conversions for per-sample use. Platform-free.
//
// Exponent from the float's bits, mantissa through a polynomial fitted (minimax,
// Lawson) for this file:
//   FastLog2: |error| < 1.5e-5 (8.6e-5 dB when used for dB)
//   FastExp2: relative error < 4.2e-6 (3.6e-5 dB)
// Accurate enough for gain computers and meters; not for filter design.
#pragma once
#include <cstdint>
#include <cstring>

namespace pollen::dsp
{
constexpr float kDbPerLog2 = 6.02059991327962f;  // 20 log10(2)
constexpr float kLog2PerDb = 0.166096404744368f; // 1 / kDbPerLog2

// x > 0 (smallest normal float and up). Denormals and 0 return about -126.
inline float FastLog2(float x)
{
    uint32_t bits;
    std::memcpy(&bits, &x, sizeof bits);
    const int e = static_cast<int>((bits >> 23) & 0xffu) - 127;
    bits      = (bits & 0x007fffffu) | 0x3f800000u; // mantissa in [1, 2)
    float m;
    std::memcpy(&m, &bits, sizeof m);
    m -= 1.0f;
    const float p = m * (1.4419655799865723f
                         + m * (-0.7096627950668335f
                                + m * (0.41759568452835083f + m * (-0.19626951217651367f + m * 0.04638530686497688f))));
    return static_cast<float>(e) + p;
}

// Clamped to [-126, 127].
inline float FastExp2(float x)
{
    if(x < -126.0f)
        x = -126.0f;
    if(x > 127.0f)
        x = 127.0f;
    int i = static_cast<int>(x); // truncates towards zero
    if(static_cast<float>(i) > x)
        --i; // floor
    const float f = x - static_cast<float>(i); // [0, 1)
    const float p
        = 1.0f + f * (0.6930185556411743f + f * (0.24144551157951355f + f * (0.051950547844171524f + f * 0.013581248000264168f)));
    const uint32_t ebits = static_cast<uint32_t>(i + 127) << 23;
    float          scale;
    std::memcpy(&scale, &ebits, sizeof scale);
    return p * scale;
}

// |x| in dB, floored at -180 dB.
inline float FastLinToDb(float x)
{
    if(x < 1e-9f)
        x = 1e-9f;
    return kDbPerLog2 * FastLog2(x);
}
inline float FastDbToLin(float db) { return FastExp2(db * kLog2PerDb); }

} // namespace pollen::dsp
