// What the callback shares with the main loop: the Meters seqlock and the ScopeRing.
#include <atomic>
#include <cmath>
#include <thread>
#include <vector>
#include "core/meters.h"
#include "core/scope_ring.h"
#include "test.h"

using namespace pollen::core;

TEST(meters_seqlock_is_never_torn)
{
    // A writer thread stores structs whose fields all hold the same number; the reader
    // must only ever see consistent ones. (The module's writer is an interrupt, which is
    // gentler than a second core.)
    static Seqlock<Meters> lock;
    std::atomic<bool>      stop{false};
    std::thread            writer([&] {
        Meters m;
        for(uint32_t k = 1; !stop.load(std::memory_order_relaxed); ++k)
        {
            const float v = float(k);
            m.in_peak[0] = m.in_peak[1] = m.out_peak[0] = m.out_peak[1] = v;
            m.band_gr_db[0] = m.band_gr_db[1] = m.band_gr_db[2] = m.limiter_gr_db = v;
            m.blocks = m.clips = k;
            lock.Write(m);
        }
    });
    int reads = 0, torn = 0, misses = 0;
    for(int i = 0; i < 200000; ++i)
    {
        Meters m;
        if(!lock.Read(m))
        {
            ++misses;
            continue;
        }
        ++reads;
        const float v = float(m.blocks);
        if(m.clips != m.blocks || m.in_peak[0] != v || m.in_peak[1] != v || m.out_peak[1] != v
           || m.band_gr_db[2] != v || m.limiter_gr_db != v)
            ++torn;
    }
    stop = true;
    writer.join();
    METRIC("%d reads against a writer on another thread: %d torn, %d gave up after 8 tries", reads, torn, misses);
    CHECK(torn == 0 && reads > 0);
}

TEST(meters_hold_peaks_between_frames)
{
    static Seqlock<Meters> lock;
    MeterPublisher         pub;
    pub.Init(0.001f);
    pollen::EngineMeters e;
    e.out_peak[0] = 0.5f;
    pub.Block(e, 0.4f, lock);
    e.out_peak[0] = 0.0f;
    for(int i = 0; i < 33; ++i) // one screen frame later
        pub.Block(e, 0.3f, lock);
    Meters m;
    CHECK(lock.Read(m));
    const float down = 20.0f * std::log10(0.5f / m.out_peak[0]);
    METRIC("a single-block peak, read 33 ms later: %.2f dB down", double(down));
    CHECK(down > 0.6f && down < 0.7f);
    CHECK(m.cpu == 0.3f && m.cpu_peak == 0.4f && m.blocks == 34 && m.clips == 0);
    e.in_peak[1] = 1.0f; // a clip in one block is counted, as an input clip
    pub.Block(e, 0.3f, lock);
    CHECK(lock.Read(m) && m.clips == 1 && m.in_clips == 1 && m.out_clips == 0);
    e.in_peak[1]  = 0.0f;
    e.out_peak[0] = 1.0f; // the limiter's makeup peaks at 1.0 exactly: not a clip
    pub.Block(e, 0.3f, lock);
    CHECK(lock.Read(m) && m.clips == 1 && m.out_clips == 0);
    e.out_peak[0] = 1.01f; // over full scale: an output clip, counted separately
    pub.Block(e, 0.3f, lock);
    CHECK(lock.Read(m) && m.clips == 2 && m.in_clips == 1 && m.out_clips == 1);
}

TEST(scope_ring_keeps_order_and_drops_whole_blocks)
{
    static ScopeRing<1024> ring;
    std::vector<float>     block(48), out(1024);
    int                    next = 0, pushed = 0;
    for(int b = 0; b < 30; ++b) // 1440 samples into 1024: the last blocks are dropped
    {
        for(int i = 0; i < 48; ++i)
            block[size_t(i)] = float(next + i);
        if(ring.Push(block.data(), 48))
        {
            next += 48;
            ++pushed;
        }
    }
    CHECK(pushed == 21 && ring.Dropped() == 9 && ring.Available() == 1008);
    CHECK(ring.Pop(out.data(), 512));
    bool in_order = true;
    for(int i = 0; i < 512; ++i)
        in_order = in_order && out[size_t(i)] == float(i);
    CHECK(in_order);
    CHECK(!ring.Pop(out.data(), 512 + 1)); // only 496 left
    for(int i = 0; i < 48; ++i)
        block[size_t(i)] = float(next + i);
    CHECK(ring.Push(block.data(), 48)); // room again, and it wraps
    CHECK(ring.Pop(out.data(), 544) && out[0] == 512.0f && out[543] == float(next + 47));
}
