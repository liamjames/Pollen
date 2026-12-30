// Pollen core: the overload response (ARCHITECTURE.md, Overload response). Platform-free.
//
// The audio callback counts its blocks over kHot and over kWarm of the block time
// (Meters::hot_blocks, warm_blocks). The main loop feeds the counts in every frame:
//   - blocks over kHot in every frame for more than kHotMs: step down one level;
//   - then one more level each kStepMs while any block is still over kWarm.
// Each step turns something off for the session without touching the stored setting,
// and says so in a notice. Audio is never what gets cut.
//
// M3 has one step: TRUE PEAK OFF (slowing the scope was dropped, as it frees no callback time; per-band saturation
// isn't built). A step is undone when the player sets what it turned off again.
#pragma once
#include <cstdint>

namespace pollen::core
{
class OverloadGuard
{
  public:
    static constexpr float    kHot    = 0.85f;
    static constexpr float    kWarm   = 0.75f;
    static constexpr uint32_t kHotMs  = 100;
    static constexpr uint32_t kStepMs = 1000;

    enum Level : uint8_t
    {
        kNone,
        kTruePeakOff,
        kLevels
    };

    OverloadGuard() {}

    // Once a frame, with the cumulative counts and the TRUE PEAK setting as stored.
    // Returns the notice for a step taken now, else nullptr.
    const char* Update(uint32_t now, uint32_t hot_blocks, uint32_t warm_blocks, int32_t true_peak)
    {
        if(!started_)
        {
            started_   = true;
            last_hot_  = hot_blocks;
            last_warm_ = warm_blocks;
            last_now_  = now;
            return nullptr;
        }
        const uint32_t frame_start = last_now_; // the counts moved somewhere since then
        last_now_                  = now;
        const bool hot  = hot_blocks != last_hot_;
        const bool warm = warm_blocks != last_warm_;
        last_hot_       = hot_blocks;
        last_warm_      = warm_blocks;

        if(level_ >= kTruePeakOff && true_peak != true_peak_at_step_)
            level_ = kNone; // the player set TRUE PEAK again: theirs to judge

        if(!hot)
            hot_ = false;
        else if(!hot_)
        {
            hot_       = true;
            hot_since_ = frame_start;
        }
        warm_since_step_ = warm_since_step_ || warm;

        const bool first = level_ == kNone && hot_ && now - hot_since_ > kHotMs;
        const bool next  = level_ != kNone && warm_since_step_ && now - stepped_at_ >= kStepMs;
        // a step that would turn off nothing (TRUE PEAK already OFF) isn't one
        const bool can = level_ + 1 < kLevels && !(level_ + 1 == kTruePeakOff && true_peak == 0);
        if((first || next) && can)
        {
            level_             = static_cast<Level>(level_ + 1);
            stepped_at_        = now;
            warm_since_step_   = false;
            true_peak_at_step_ = true_peak;
            return Notice(level_);
        }
        if(next)
        {
            warm_since_step_ = false; // nothing left to step down: look again in a second
            stepped_at_      = now;
        }
        return nullptr;
    }

    Level Get() const { return level_; }

    static const char* Notice(Level l) { return l == kTruePeakOff ? "CPU: TRUE PEAK OFF" : ""; }

  private:
    Level    level_             = kNone;
    bool     started_           = false;
    bool     hot_               = false;
    bool     warm_since_step_   = false;
    uint32_t last_hot_          = 0;
    uint32_t last_warm_         = 0;
    uint32_t hot_since_         = 0;
    uint32_t last_now_          = 0;
    uint32_t stepped_at_        = 0;
    int32_t  true_peak_at_step_ = 0;
};

} // namespace pollen::core
