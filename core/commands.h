// Pollen core: commands that change many parameters at once. Platform-free.
//
// Loading a preset, INIT and the power-up state are posted by the main loop and applied
// by the audio callback at the start of a block, all together, so a block never plays
// half-old, half-new settings (ARCHITECTURE.md, Data flow). Continuous values then glide
// and switches crossfade, in the engine.
//
// CommandQueue is a single-producer (main loop), single-consumer (callback) ring. Each
// entry carries its own copy of the values, so the main loop never touches what the
// callback is reading. Push fails, and the caller retries later, if the ring is full.
#pragma once
#include <atomic>
#include <cstdint>
#include "core/params.h"

namespace pollen::core
{
struct Command
{
    ParamSet values;
    uint16_t mask        = 0;  // apply the values whose flags include any of these (0: all)
    int8_t   preset_slot = -1; // kUiPreset to set (0 none, 1-24), and EDITED cleared; -1 leaves both
};

// Applies one command to the store (in the callback). Counts once towards the autosave.
inline void Apply(const Command& c, ParamStore& store)
{
    store.Apply(c.values, c.mask);
    if(c.preset_slot >= 0)
    {
        store.Set(ParamId::kUiPreset, c.preset_slot);
        store.Set(ParamId::kUiEdited, 0);
    }
    store.Touch();
}

template <int N = 4>
class CommandQueue
{
    static_assert(N > 0 && (N & (N - 1)) == 0, "a power of two");

  public:
    CommandQueue() {}

    // Main loop: the slot to fill, or nullptr if full. Then Commit().
    Command* Begin()
    {
        const uint32_t w = write_.load(std::memory_order_relaxed);
        if(w - read_.load(std::memory_order_acquire) >= static_cast<uint32_t>(N))
            return nullptr;
        return &ring_[w & (N - 1)];
    }
    void Commit() { write_.store(write_.load(std::memory_order_relaxed) + 1, std::memory_order_release); }

    // Callback: applies everything queued; returns how many commands it applied.
    int Drain(ParamStore& store)
    {
        int            n = 0;
        uint32_t       r = read_.load(std::memory_order_relaxed);
        const uint32_t w = write_.load(std::memory_order_acquire);
        for(; r != w; ++r, ++n)
            Apply(ring_[r & (N - 1)], store);
        read_.store(r, std::memory_order_release);
        return n;
    }

    bool Empty() const
    {
        return read_.load(std::memory_order_acquire) == write_.load(std::memory_order_acquire);
    }

  private:
    Command               ring_[N];
    std::atomic<uint32_t> write_{0}, read_{0};
};

} // namespace pollen::core
