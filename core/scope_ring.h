// Pollen core: the samples the spectrum scope analyses. Platform-free.
//
// A single-producer (the callback: a block of mono samples), single-consumer (the main
// loop: 512 at a time for the FFT) float ring. The callback never waits: if the main loop
// has fallen behind and the ring is full, the new block is dropped and counted, and the
// scope skips a little.
#pragma once
#include <atomic>
#include <cstdint>

namespace pollen::core
{
template <int N>
class ScopeRing
{
    static_assert(N > 0 && (N & (N - 1)) == 0, "a power of two");

  public:
    ScopeRing() {}

    // Callback: all of the block, or none of it.
    bool Push(const float* x, int n)
    {
        const uint32_t w = write_.load(std::memory_order_relaxed);
        if(static_cast<uint32_t>(N) - (w - read_.load(std::memory_order_acquire)) < static_cast<uint32_t>(n))
        {
            dropped_.store(dropped_.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
            return false;
        }
        for(int i = 0; i < n; ++i)
            buf_[(w + static_cast<uint32_t>(i)) & (N - 1)] = x[i];
        write_.store(w + static_cast<uint32_t>(n), std::memory_order_release);
        return true;
    }

    // Main loop: samples waiting.
    int Available() const
    {
        return static_cast<int>(write_.load(std::memory_order_acquire) - read_.load(std::memory_order_relaxed));
    }

    // Main loop: n samples if there are that many, oldest first.
    bool Pop(float* out, int n)
    {
        if(Available() < n)
            return false;
        const uint32_t r = read_.load(std::memory_order_relaxed);
        for(int i = 0; i < n; ++i)
            out[i] = buf_[(r + static_cast<uint32_t>(i)) & (N - 1)];
        read_.store(r + static_cast<uint32_t>(n), std::memory_order_release);
        return true;
    }

    uint32_t Dropped() const { return dropped_.load(std::memory_order_relaxed); }

  private:
    float                 buf_[N];
    std::atomic<uint32_t> write_{0}, read_{0}, dropped_{0};
};

} // namespace pollen::core
