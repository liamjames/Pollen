// Pollen UI: the two encoders' turns and presses as events. Platform-free.
//
// UX.md, Controls:
//   turn        every detent, as it happens
//   click       press and release within 0.8 s
//   hold        still pressed at 0.8 s: fires once, and the release then does nothing
//   both held   both pressed together: no clicks or holds of either; at 3 s, BOTH_HOLD
//               fires once (bound to nothing since UPDATE was removed). Clears when
//               both are released.
// The main loop feeds it the buttons' states and the detents since the last call.
#pragma once
#include <cstdint>

namespace pollen::ui
{
enum class Ev : uint8_t
{
    kTurnLeft, // the left encoder: pages
    kTurnRight,
    kClickLeft,
    kClickRight,
    kHoldLeft,
    kHoldRight,
    kBothHold,
};

struct Event
{
    Ev  type;
    int steps = 0; // turns: detents, + clockwise
};

struct RawInput
{
    bool left_down = false, right_down = false;
    int  left_steps = 0, right_steps = 0; // detents since the last Poll
};

class InputModel
{
  public:
    static constexpr uint32_t kHoldMs     = 800;
    static constexpr uint32_t kBothHoldMs = 3000;
    static constexpr int      kMaxEvents  = 6;

    InputModel() {}

    // Returns the number of events written to `out` (at most kMaxEvents).
    int Poll(uint32_t now, const RawInput& in, Event* out)
    {
        int n = 0;
        if(in.left_steps)
            out[n++] = {Ev::kTurnLeft, in.left_steps};
        if(in.right_steps)
            out[n++] = {Ev::kTurnRight, in.right_steps};

        if(in.left_down && in.right_down && !both_)
        {
            both_       = true;
            both_since_ = now;
            both_fired_ = false;
        }
        if(both_)
        {
            if(!both_fired_ && in.left_down && in.right_down && now - both_since_ >= kBothHoldMs)
            {
                out[n++]    = {Ev::kBothHold, 0};
                both_fired_ = true;
            }
            if(!in.left_down && !in.right_down)
                both_ = false;
            left_.Reset(in.left_down, now);
            right_.Reset(in.right_down, now);
            return n;
        }
        n += left_.Step(now, in.left_down, Ev::kClickLeft, Ev::kHoldLeft, out + n);
        n += right_.Step(now, in.right_down, Ev::kClickRight, Ev::kHoldRight, out + n);
        return n;
    }

  private:
    struct Button
    {
        bool     down = false, held = false, spent = false;
        uint32_t since = 0;

        // After a both-press: a button still down when the other is released does nothing.
        void Reset(bool d, uint32_t now)
        {
            down  = d;
            spent = d;
            held  = false;
            since = now;
        }
        int Step(uint32_t now, bool d, Ev click, Ev hold, Event* out)
        {
            int n = 0;
            if(d && !down)
            {
                since = now;
                held  = false;
                spent = false;
            }
            else if(d && !held && !spent && now - since >= kHoldMs)
            {
                out[n++] = {hold, 0};
                held     = true;
            }
            else if(!d && down && !held && !spent)
                out[n++] = {click, 0};
            down = d;
            return n;
        }
    };

    Button   left_, right_;
    bool     both_ = false, both_fired_ = false;
    uint32_t both_since_ = 0;
};

} // namespace pollen::ui
