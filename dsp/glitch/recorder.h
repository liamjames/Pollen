// Pollen DSP: the glitch recorder (ROADMAP M6). Platform-free, header-only.
//
// Stereo floats, interleaved, in a ring the caller owns (SDRAM on the module: 2^21
// frames, 43.7 s at 48 kHz, 16 MB), always writing. Samples are addressed by their
// absolute index: the n-th sample ever written is index n (mod 2^32, about 24.8 hours
// at 48 kHz; differences are taken in unsigned arithmetic, so the wrap is harmless).
//
// SDRAM is not zeroed at boot, so the recorder counts what it has written and reads
// silence for anything older than that, or older than the ring holds, or not yet
// written.
#pragma once

#include <cstdint>

namespace pollen::dsp::glitch
{
class Recorder
{
  public:
    Recorder() {}

    // buf: 2 * frames floats; frames a power of two.
    void Init(float* buf, uint32_t frames)
    {
        buf_    = buf;
        frames_ = frames;
        mask_   = frames - 1u;
        head_   = 0;
        filled_ = 0;
    }

    void Write(float l, float r)
    {
        float* p = buf_ + 2u * (head_ & mask_);
        p[0]     = l;
        p[1]     = r;
        ++head_;
        if(filled_ < frames_)
            ++filled_;
    }

    // The index the next Write takes: the newest sample is Head() - 1.
    uint32_t Head() const { return head_; }
    uint32_t Frames() const { return frames_; }

    // Whether index i holds a sample written since Init that the ring still has.
    bool Valid(uint32_t i) const
    {
        const uint32_t age = head_ - i; // 1 for the newest
        return age >= 1u && age <= filled_;
    }

    void Read(uint32_t i, float& l, float& r) const
    {
        if(!Valid(i))
        {
            l = r = 0.0f;
            return;
        }
        const float* p = buf_ + 2u * (i & mask_);
        l              = p[0];
        r              = p[1];
    }

  private:
    float*   buf_    = nullptr;
    uint32_t frames_ = 0, mask_ = 0;
    uint32_t head_   = 0;
    uint32_t filled_ = 0;
};

} // namespace pollen::dsp::glitch
