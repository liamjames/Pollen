// Pollen DSP: shared constants and small helpers. Platform-free, header-only.
//
// Processing is float. Filter design (coefficients, recalculated only when a
// parameter moves) is done in double: the STM32H750 has a double-precision FPU,
// and double keeps low-frequency designs (poles close to z = 1) accurate.
#pragma once
#include <cmath>
#include <cstdint>

namespace pollen::dsp
{
constexpr float  kSampleRate = 48000.0f;
constexpr float  kPi         = 3.14159265358979f;
constexpr double kPiD        = 3.14159265358979323846;

inline float  Clamp(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline double ClampD(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }

inline float  DbToGain(float db) { return std::pow(10.0f, db * 0.05f); }
inline float  GainToDb(float g) { return 20.0f * std::log10(g + 1e-12f); }
inline double DbToGainD(double db) { return std::pow(10.0, db * 0.05); }
inline double GainToDbD(double g) { return 20.0 * std::log10(g + 1e-300); }

// Hz -> rad/sample, in double for filter design.
inline double HzToW(float hz, float sample_rate)
{
    return 2.0 * kPiD * static_cast<double>(hz) / static_cast<double>(sample_rate);
}

} // namespace pollen::dsp
