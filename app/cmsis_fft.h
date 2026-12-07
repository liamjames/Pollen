// Pollen app: CMSIS-DSP's arm_rfft_fast_f32 behind dsp::RealFft's interface, for the
// spectrum scope on the module (dsp::Spectrum<CmsisFft>). Same packing: out[0] = X[0],
// out[1] = X[N/2], then Re, Im of X[1] to X[N/2 - 1]; it overwrites its input.
// Built with only the 1024-point tables (the Makefile's CMSIS_FFT_DEFS).
#pragma once
#include "arm_math.h"

namespace pollen
{
class CmsisFft
{
  public:
    static constexpr int kSize = 1024;

    CmsisFft() {}

    void Init() { arm_rfft_fast_init_f32(&s_, kSize); }
    void Forward(float* in, float* out) { arm_rfft_fast_f32(&s_, in, out, 0); }

  private:
    arm_rfft_fast_instance_f32 s_;
};

} // namespace pollen
