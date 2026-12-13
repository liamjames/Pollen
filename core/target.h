// Pollen core: a preset's target (docs/plans/TARGETS.md, Presets carry targets). Platform-free.
//
// What the reference sounded like, in the figures the rolling targets compare against:
// its spectrum (a shape about a level, as SCOPE's reference traces held it), its loudness,
// its crest (peak to loudness ratio), its side-to-mid energy and, for COMP (P11), the
// average gain reduction of each band. A take (TargetTaker) builds one from the live
// output; a preset and the saved state carry one (core/settings.h stores it as extra
// pairs in the same record, so firmware that doesn't know them skips them).
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

#include "core/ref_targets.h"
#include "core/scope.h"

namespace pollen::core
{
struct Target
{
    static constexpr int16_t kNoGr = -32768; // gr[]: none (a reference track's: COMP keeps the preset's)

    bool     valid = false;
    RefTrace trace;            // the spectrum: 128 columns, 0.5 dB about a 0.1 dB level
    int16_t  loud     = 0;     // RMS loudness, 0.1 dBFS
    int16_t  plr      = 0;     // peak to loudness, 0.1 dB
    uint16_t side_mid = 0;     // side power over mid power, 1/10000 (0-6.5535)
    int16_t  gr[3]    = {};    // the bands' average gain reduction, 0.1 dB (LOW, MID, HIGH)

    Target() {}
    float LoudDb() const { return 0.1f * static_cast<float>(loud); }
    float PlrDb() const { return 0.1f * static_cast<float>(plr); }
    float SideMid() const { return 0.0001f * static_cast<float>(side_mid); }
    float GrDb(int b) const { return 0.1f * static_cast<float>(gr[b]); }
    bool  HasGr() const { return gr[0] != kNoGr && gr[1] != kNoGr && gr[2] != kNoGr; }
    // The spectrum at a column, untilted dB (as the analyser's).
    float Db(int c) const
    {
        return 0.1f * static_cast<float>(trace.level) + 0.5f * static_cast<float>(trace.shape[c]);
    }
};

namespace target
{
    inline int16_t Tenths(double v)
    {
        const long x = std::lround(v * 10.0);
        return static_cast<int16_t>(x < -32000 ? -32000 : x > 32000 ? 32000 : x);
    }

    // The record's extra pairs: ids from kId0, far above any ParamId (ParamIds are storage
    // keys that only grow; there are 100 in 2026-12), so older firmware's Decode skips them.
    // Each pair carries 4 bytes. Pair 0: kMagic (u16), the layout version (u16).
    constexpr uint16_t kId0    = 0x7F00;
    constexpr uint16_t kMagic  = 0x5447; // 'TG'
    constexpr uint16_t kLayout = 1;
    constexpr int      kShapePairs = ScopeData::kColumns / 4;
    constexpr int      kPairs      = 5 + kShapePairs; // 37: 296 bytes

    // The pair values (4 bytes each) of a target.
    inline void Pack(const Target& t, uint8_t (*out)[4])
    {
        auto put16 = [](uint8_t* p, uint16_t v) { std::memcpy(p, &v, 2); };
        put16(out[0], kMagic);
        put16(out[0] + 2, kLayout);
        put16(out[1], static_cast<uint16_t>(t.trace.level));
        put16(out[1] + 2, static_cast<uint16_t>(t.loud));
        put16(out[2], static_cast<uint16_t>(t.plr));
        put16(out[2] + 2, t.side_mid);
        put16(out[3], static_cast<uint16_t>(t.gr[0]));
        put16(out[3] + 2, static_cast<uint16_t>(t.gr[1]));
        put16(out[4], static_cast<uint16_t>(t.gr[2]));
        put16(out[4] + 2, 0);
        for(int k = 0; k < kShapePairs; ++k)
            std::memcpy(out[5 + k], t.trace.shape + 4 * k, 4);
    }

    // Collects the pairs as a record's decode meets them; Done() says whether a whole
    // target of a known layout came through.
    class Reader
    {
      public:
        Reader() { std::memset(seen_, 0, sizeof seen_); }
        // True if the id is one of the target's (taken, whatever its value).
        bool Take(uint16_t id, const uint8_t* v)
        {
            if(id < kId0 || id >= kId0 + kPairs)
                return false;
            const int k = id - kId0;
            std::memcpy(v_[k], v, 4);
            seen_[k] = true;
            return true;
        }
        bool Done(Target& t) const
        {
            for(bool s : seen_)
                if(!s)
                    return false;
            if(Get(0, 0) != kMagic || Get(0, 2) != kLayout)
                return false;
            t.valid       = true;
            t.trace.level = static_cast<int16_t>(Get(1, 0));
            t.loud        = static_cast<int16_t>(Get(1, 2));
            t.plr         = static_cast<int16_t>(Get(2, 0));
            t.side_mid    = Get(2, 2);
            t.gr[0]       = static_cast<int16_t>(Get(3, 0));
            t.gr[1]       = static_cast<int16_t>(Get(3, 2));
            t.gr[2]       = static_cast<int16_t>(Get(4, 0));
            for(int k = 0; k < kShapePairs; ++k)
                std::memcpy(t.trace.shape + 4 * k, v_[5 + k], 4);
            return true;
        }

      private:
        uint16_t Get(int k, int at) const
        {
            uint16_t x;
            std::memcpy(&x, v_[k] + at, 2);
            return x;
        }
        uint8_t v_[kPairs][4];
        bool    seen_[kPairs];
    };
} // namespace target

// A take: TAKE TARGET (or TAKE ALL) listens to the output for a while and keeps what it
// heard. Fed from the main loop: Window() for each 5 ms of the output (its peak, its mono
// power, and the side and mid powers), Frame() for each analyser frame (Raw(), untilted
// dB), Gr() with the bands' gain reduction as the meters show it.
class TargetTaker
{
  public:
    TargetTaker() { Start(); }

    void Start()
    {
        for(double& a : spec_)
            a = 0.0;
        frames_ = windows_ = grs_ = 0;
        peak_ = power_ = side_ = mid_ = 0.0;
        gr_[0] = gr_[1] = gr_[2] = 0.0;
    }

    void Window(float peak, float power, float side_power, float mid_power)
    {
        peak_ = std::fmax(peak_, static_cast<double>(peak));
        power_ += static_cast<double>(power);
        side_ += static_cast<double>(side_power);
        mid_ += static_cast<double>(mid_power);
        ++windows_;
    }
    void Frame(const float* raw_db)
    {
        for(int c = 0; c < ScopeData::kColumns; ++c)
            spec_[c] += std::pow(10.0, static_cast<double>(raw_db[c]) / 10.0);
        ++frames_;
    }
    void Gr(const float (&gr_db)[3])
    {
        for(int b = 0; b < 3; ++b)
            gr_[b] += static_cast<double>(gr_db[b]);
        ++grs_;
    }

    float Seconds() const { return static_cast<float>(windows_) * 0.005f; }

    // The take as a target; invalid if it heard nothing (no frame, or silence).
    Target Finish() const
    {
        Target t;
        if(frames_ == 0 || windows_ == 0 || power_ <= 0.0)
            return t;
        float db[ScopeData::kColumns];
        for(int c = 0; c < ScopeData::kColumns; ++c)
            db[c] = static_cast<float>(10.0 * std::log10(spec_[c] / frames_ + 1e-30));
        t.trace           = MakeReference(db);
        const double loud = 10.0 * std::log10(power_ / windows_);
        t.loud            = target::Tenths(loud);
        t.plr             = target::Tenths(20.0 * std::log10(peak_ + 1e-30) - loud);
        const double sm   = mid_ > 0.0 ? side_ / mid_ : 0.0;
        const long   smq  = std::lround(sm * 10000.0);
        t.side_mid        = static_cast<uint16_t>(smq < 0 ? 0 : smq > 65535 ? 65535 : smq);
        for(int b = 0; b < 3; ++b)
            t.gr[b] = target::Tenths(grs_ ? gr_[b] / grs_ : 0.0);
        t.valid = true;
        return t;
    }

  private:
    double   spec_[ScopeData::kColumns];
    double   peak_, power_, side_, mid_, gr_[3];
    uint32_t frames_, windows_, grs_;
};

// The built-in targets (core/ref_targets.h, MATCH's list): reference k as a target, with the
// gain reduction of `gr_from` if it has one (a track can't show its compression: COMP and
// BALANCE keep aiming at the preset's).
constexpr int kRefNameMax = 11; // the MATCH page's name, in 7x10 across the focus area
inline Target RefTarget(int k, const Target& gr_from)
{
    Target t;
    if(k < 0 || k >= kNumRefTargets)
        return t;
    const RefTargetData& d = kRefTargets[k];
    t.valid                = true;
    t.trace.level          = d.level;
    std::memcpy(t.trace.shape, d.shape, sizeof t.trace.shape);
    t.loud     = d.loud;
    t.plr      = d.plr;
    t.side_mid = d.side_mid;
    for(int b = 0; b < 3; ++b)
        t.gr[b] = gr_from.valid && gr_from.HasGr() ? gr_from.gr[b] : Target::kNoGr;
    return t;
}

} // namespace pollen::core
