// Pollen DSP: parameter smoothing. Platform-free, header-only.
#pragma once
#include <cmath>
#include "dsp/util/math.h"

namespace pollen::dsp
{
// Coefficient for a one-pole smoother stepped once per block of n samples,
// with time constant tau_ms.
inline float BlockSmoothingCoef(float tau_ms, float sample_rate, int n)
{
    if(tau_ms <= 0.0f)
        return 1.0f;
    return 1.0f - std::exp(-static_cast<float>(n) / (tau_ms * 0.001f * sample_rate));
}

// Two cascaded one-poles, stepped once per block. A single one-pole starts moving at
// its fastest rate the moment the target jumps; the cascade starts from rest and
// accelerates, so the move has no corner and the coefficient ramps that follow it
// stay smooth. Snaps to the target once within eps, so a settled value compares
// equal to its target and costs nothing.
struct BlockSmoother
{
    float value  = 0.0f;
    float mid    = 0.0f; // first stage
    float target = 0.0f;

    // Returns true if the value moved this step.
    bool Step(float k, float eps)
    {
        if(value == target && mid == target)
            return false;
        mid += (target - mid) * k;
        value += (mid - value) * k;
        if(std::fabs(target - value) < eps && std::fabs(target - mid) < eps)
            value = mid = target;
        return true;
    }
    void Snap() { value = mid = target; }
    bool Settled() const { return value == target && mid == target; }
};

// Two cascaded one-poles stepped every sample, for gains that fade (makeup, solo,
// mute): starts from rest, so a fade has no corner to click.
struct Smooth2
{
    float value = 0.0f;
    float mid   = 0.0f;

    float Next(float target, float k)
    {
        mid += (target - mid) * k;
        return value += (mid - value) * k;
    }
    // Snap to the target once within eps (call once per block).
    void Settle(float target, float eps)
    {
        if(std::fabs(value - target) < eps && std::fabs(mid - target) < eps)
            value = mid = target;
    }
    void Snap(float target) { value = mid = target; }
    // At rest on the target: Next() would return value, unchanged, every sample.
    bool Settled(float target) const { return value == target && mid == target; }
};

// One-pole smoother stepped every sample (gains, crossfades).
struct OnePole
{
    float value = 0.0f;
    float k     = 1.0f;

    void  SetTime(float tau_ms, float sample_rate) { k = BlockSmoothingCoef(tau_ms, sample_rate, 1); }
    float Next(float target) { return value += (target - value) * k; }
};

} // namespace pollen::dsp
