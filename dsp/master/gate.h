// Input gate: silence below a threshold, so the chain's gain can't lift the input's
// noise floor (fix list F3).
//
// Pollen's knobs can add 79 dB of gain to a quiet input (K1 + K7 + K8, COMP, TILT).
// With nothing patched, that turns the converter's floor, and what the screen's I2C
// traffic leaves on it, into audible noise. The gate sits after IN TRIM and is keyed
// from the input as the converters give it, so its threshold is in dBFS at the jack
// whatever K1 says.
//
//   Key      the larger of |L| and |R| (stereo-linked, so the image never moves)
//   Opens    at once when the key passes THRESHOLD; the gain rises with a 2 ms time
//            constant (no lookahead: what passes the threshold is far above the floor)
//   Holds    open 150 ms after the key last passed THRESHOLD - 4 dB (the hysteresis,
//            so a signal sitting on the threshold doesn't chatter)
//   Closes   with a 60 ms time constant, to silence (a floor of 0, flushed to zero)
//   OFF      the gain glides to 1 and the gate passes everything
#pragma once

#include <cmath>

#include "dsp/util/math.h"

namespace pollen::dsp
{
struct GateSettings
{
    bool  on           = false; // the DSP default is neutral; the table's is ON at -70 dBFS
    float threshold_db = -70.0f; // -89.9..-40 dBFS at the input
};

class Gate
{
  public:
    static constexpr float kHysteresisDb = 4.0f;
    static constexpr float kHoldMs       = 150.0f;
    static constexpr float kAttackMs     = 2.0f;
    static constexpr float kReleaseMs    = 60.0f;

    // Not constexpr: static instances go to .bss, set up by Init().
    Gate() {}

    void Init(float sample_rate)
    {
        k_open_  = TimeCoef(kAttackMs, sample_rate);
        k_close_ = TimeCoef(kReleaseMs, sample_rate);
        hold_len_ = static_cast<int>(kHoldMs * 0.001f * sample_rate);
        Set(GateSettings{});
        Reset();
    }

    void Set(const GateSettings& s)
    {
        on_    = s.on;
        open_  = DbToGain(Clamp(s.threshold_db, -90.0f, -40.0f));
        stay_  = open_ * DbToGain(-kHysteresisDb);
    }

    // Closed (silent) unless the gate is off; the next signal opens it.
    void Reset()
    {
        gain_ = on_ ? 0.0f : 1.0f;
        hold_ = 0;
    }

    // key: the input before IN TRIM; l, r: the trimmed signal, gated in place.
    void Process(const float* key_l, const float* key_r, float* l, float* r, int n)
    {
        for(int i = 0; i < n; ++i)
        {
            const float k = std::fmax(std::fabs(key_l[i]), std::fabs(key_r[i]));
            if(!on_ || k > open_ || (hold_ > 0 && k > stay_))
                hold_ = hold_len_;
            else if(hold_ > 0)
                --hold_;
            const bool  is_open = hold_ > 0;
            const float target  = is_open ? 1.0f : 0.0f;
            const float next    = gain_ + (target - gain_) * (is_open ? k_open_ : k_close_);
            gain_               = next == gain_ ? target : next; // float stalls short of the target: land on it
            l[i] *= gain_;
            r[i] *= gain_;
        }
    }

    float Gain() const { return gain_; }
    bool  Open() const { return hold_ > 0; }

  private:
    static float TimeCoef(float ms, float sample_rate) { return -std::expm1(-1000.0f / (ms * sample_rate)); }

    bool  on_ = false;
    float open_ = 0.0f, stay_ = 0.0f, k_open_ = 1.0f, k_close_ = 1.0f, gain_ = 0.0f;
    int   hold_ = 0, hold_len_ = 0;
};
} // namespace pollen::dsp
