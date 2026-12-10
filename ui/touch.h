// Pollen UI: which knob a hand is turning (UX.md, Touch view). Platform-free.
//
// A knob counts as touched when it moves kStep (1% of its travel) from where it last
// settled, so ADC noise never fires it. A knob that keeps moving for more than kCvMs
// with no pause of kPauseMs is taken for CV through the knob (KALI SMASH's rule) and
// fires nothing more until it pauses.
#pragma once
#include <cstdint>

namespace pollen::ui
{
template <int N>
class KnobWatch
{
  public:
    static constexpr float    kStep    = 0.01f;
    static constexpr uint32_t kPauseMs = 1000; // a gap this long ends a movement (an LFO dwells at its turns)
    static constexpr uint32_t kCvMs    = 2000; // moving longer than this: CV, not a hand

    KnobWatch() {}

    // The knob a hand moved since the last call (the one moved last if several), or -1.
    // The first call only takes the positions in: nothing is touched at power-up.
    int Update(uint32_t now, const float (&pos)[N])
    {
        int touched = -1;
        for(int k = 0; k < N; ++k)
        {
            Knob& s = knob_[k];
            if(!started_)
            {
                s.anchor = pos[k];
                continue;
            }
            const float d = pos[k] - s.anchor;
            if(d < kStep && d > -kStep)
                continue;
            s.anchor = pos[k];
            if(!s.moving || now - s.last_move >= kPauseMs)
            {
                s.moving = true;
                s.since  = now;
            }
            s.last_move = now;
            if(now - s.since <= kCvMs)
                touched = k;
        }
        started_ = true;
        return touched;
    }

  private:
    struct Knob
    {
        float    anchor    = 0.0f; // where it last settled
        uint32_t since     = 0;    // this movement's start
        uint32_t last_move = 0;
        bool     moving    = false;
    };
    Knob knob_[N];
    bool started_ = false;
};

} // namespace pollen::ui
