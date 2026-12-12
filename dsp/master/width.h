// Pollen DSP: WIDTH, a gain on the side signal (docs/plans/TARGETS.md, K8). Platform-free.
//
//   mid = (l + r) / 2, side = (l - r) / 2;  l = mid + w side, r = mid - w side
// w from 0 (mono) through 1 (as it comes) to 2 (the side 6 dB up). Placed before the
// limiter, so a wider side can't pass the ceiling. The gain glides per sample (two
// one-poles, 10 ms) and costs nothing at 100%.
#pragma once
#include "dsp/util/math.h"
#include "dsp/util/smooth.h"

namespace pollen::dsp
{
class Width
{
  public:
    Width() {}

    void Init(float sample_rate = kSampleRate, float smoothing_ms = 10.0f)
    {
        k_ = 1.0f - std::exp(-1.0f / (smoothing_ms * 0.001f * sample_rate));
        target_ = 1.0f;
        Snap();
    }
    void Set(float width) { target_ = Clamp(width, 0.0f, 2.0f); }
    void Snap() { g_.value = g_.mid = target_; }
    bool Settled() const { return g_.value == target_ && g_.mid == target_; }

    void Process(float* l, float* r, int n)
    {
        if(Settled() && target_ == 1.0f)
            return;
        for(int i = 0; i < n; ++i)
        {
            const float w = g_.Next(target_, k_);
            const float m = 0.5f * (l[i] + r[i]), s = 0.5f * (l[i] - r[i]) * w;
            l[i]          = m + s;
            r[i]          = m - s;
        }
        g_.Settle(target_, 1e-6f);
    }

  private:
    Smooth2 g_;
    float   k_ = 0.0f, target_ = 1.0f;
};
} // namespace pollen::dsp
