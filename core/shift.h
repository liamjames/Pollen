// Pollen core: SHIFT, the left encoder held (docs/plans/TARGETS.md, SHIFT on the left
// encoder). Platform-free.
//
// While SHIFT is down, each knob that has a shift parameter moves it by as much as the
// knob travels (its whole range over the knob's whole turn, relative to where it was), and
// the knob's own parameter stays where it was at the press. When SHIFT comes up, the
// primary's BASE takes up the knob's move, so it carries on from the value it had: nothing
// jumps either way. The minis have no shift and keep working.
//
// It runs in the audio callback, where the knobs are read and the engine's settings are
// built, so a release's BASE change and the knob coming back reach the engine in the same
// block. The main loop only says whether the encoder is down (SetDown).
#pragma once
#include <atomic>
#include <cmath>

#include "core/engine_map.h"

namespace pollen::core
{
class ShiftLayer
{
  public:
    // A knob must move this far before it counts (the ADC's last bits flicker).
    static constexpr float kDeadband = 1.0f / 256.0f;

    ShiftLayer() {}

    // Main loop: the left encoder's button.
    void SetDown(bool down) { down_.store(down, std::memory_order_relaxed); }
    // For the UI: SHIFT as the callback last applied it.
    bool Active() const { return active_.load(std::memory_order_relaxed); }

    // Callback, each block, with the knob readings (KnobInputs, panel order). Holds the
    // primaries while SHIFT is down and edits the store; true if it edited anything.
    bool Process(KnobInputs& k, ParamStore& store)
    {
        const bool down    = down_.load(std::memory_order_relaxed);
        const bool active  = active_.load(std::memory_order_relaxed);
        bool       touched = false;
        if(down && !active)
        {
            for(int i = 0; i < kNumKnobs; ++i)
            {
                latch_[i] = prev_[i] = k[i];
                acc_[i]   = 0.0f;
            }
            active_.store(true, std::memory_order_relaxed);
        }
        else if(down)
        {
            for(int i = 0; i < kNumKnobs; ++i)
            {
                const ParamId s = kKnobSlots[i].shift;
                if(s == ParamId::kCount || std::fabs(k[i] - prev_[i]) < kDeadband)
                    continue;
                acc_[i] += (k[i] - prev_[i]) * static_cast<float>(ShiftRange(s));
                prev_[i]            = k[i];
                const int32_t steps = static_cast<int32_t>(acc_[i]); // toward zero: the rest waits
                if(steps != 0)
                {
                    acc_[i] -= static_cast<float>(steps);
                    touched = store.Edit(s, store.Get(s) + steps) || touched;
                }
            }
        }
        else if(active)
        {
            for(int i = 0; i < kNumKnobs; ++i)
                if(kKnobSlots[i].shift != ParamId::kCount)
                    touched = TakeUp(i, k[i], store) || touched;
            active_.store(false, std::memory_order_relaxed);
        }
        if(active_.load(std::memory_order_relaxed))
            for(int i = 0; i < kNumKnobs; ++i)
                if(kKnobSlots[i].shift != ParamId::kCount)
                    k[i] = latch_[i];
        return touched;
    }

  private:
    // The primary's BASE moves so that BASE + the knob now gives what BASE + the knob at the
    // press gave. TYPE scans with wrapping (core::SlotRaw), so its BASE wraps too.
    bool TakeUp(int i, float now, ParamStore& store) const
    {
        const KnobSlot& s    = kKnobSlots[i];
        const int32_t   base = store.Get(s.id);
        if(s.id == ParamId::kGlitchType)
        {
            const int32_t n  = dsp::glitch::kNumTypes;
            const int32_t at = SlotRaw(s, base, latch_[i]);
            const int32_t on = static_cast<int32_t>(std::lround(9.0f * dsp::Clamp(now, 0.0f, 1.0f)));
            return store.Edit(s.id, ((at - on) % n + n) % n);
        }
        const float move = (latch_[i] - now) * static_cast<float>(Def(s.id).knob_range);
        return store.Edit(s.id, base + static_cast<int32_t>(std::lround(move)));
    }

    std::atomic<bool> down_{false}, active_{false};
    float             latch_[kNumKnobs] = {}, prev_[kNumKnobs] = {}, acc_[kNumKnobs] = {};
};

} // namespace pollen::core
