// Pollen UI: the power-up splash (docs/plans/SPLASH.md, UX.md "The saved state, and
// power-up"). Platform-free.
//
// A flower grows out of a strip of grass and sways; at 1 s a gust from the left bends it,
// and its pollen blows across the screen, one grain for each lit pixel of POLLEN (11x18),
// landing left letters first. The version types on beside the word at 2.55 s; at 3.6 s the
// page you left. The grass waves all through, the gust crossing it from left to right.
//
// Every frame is a function of its time alone: the grains and blades come from fixed-seed
// LCGs walked afresh each frame, so there is no state, no table, and a late frame just
// skips ahead. Times past the end keep the flower and grass moving (a safe boot holds the
// splash until the left encoder is let go). tools/ux_splash.py draws the same frames.
#pragma once
#include <cmath>
#include <cstdint>
#include "ui/canvas.h"

namespace pollen::ui::splash
{
constexpr uint32_t kDurationMs = 3600; // then the page
constexpr uint32_t kFrameMs    = 33;   // 30 a second, as Ui::kFastFrameMs

namespace detail
{
    constexpr float kTwoPi = 6.28318531f;

    // Layout
    constexpr int kBaseX = 5, kGroundY = 31; // the stem's foot
    constexpr int kStemLen = 23;             // foot to the head's centre, fully grown
    constexpr int kWordX = 15, kWordY = 2;   // POLLEN, 11x18
    constexpr int kVerX = 83, kVerY = 12;    // the version, 4x6

    // Timeline (seconds)
    constexpr float kGrow0 = 0.0f, kGrow1 = 0.55f;   // the stem rises
    constexpr float kBloom0 = 0.45f, kBloom1 = 0.95f; // bud -> open
    constexpr float kGust = 1.0f;                     // the wind picks up
    constexpr float kBlow0 = 1.05f, kBlow1 = 2.10f;   // grains leave the flower
    constexpr float kFlight = 0.45f;                  // each grain's flight
    constexpr float kText = 2.55f;                    // the version types on
    constexpr float kCharS = 2.0f / 30.0f;            // two frames a character
    constexpr float kWindSpeed = 160.0f;              // px/s across the grass

    constexpr uint32_t kGrainSeed = 0x504F4C4Cu; // 'POLL'
    constexpr uint32_t kGrassSeed = 0x47524153u; // 'GRAS'

    // Heads, 3x3, 7x7 and 9x9, one row a byte (bit 0 the left column), drawn about the middle.
    constexpr uint16_t kBud[3]  = {0x02, 0x07, 0x02};
    constexpr uint16_t kHalf[7] = {0x14, 0x00, 0x5D, 0x1C, 0x5D, 0x00, 0x14};
    constexpr uint16_t kOpen[9] = {0x06C, 0x06C, 0x183, 0x1BB, 0x038, 0x1BB, 0x183, 0x06C, 0x06C};
    // Leaves, from the stem point outwards
    constexpr int8_t kLeafL[4][2] = {{-1, 0}, {-2, -1}, {-3, -1}, {-2, 0}};
    constexpr int8_t kLeafR[5][2] = {{1, 0}, {2, -1}, {3, -2}, {2, -2}, {1, -1}};

    // Rounds half up, as tools/ux_splash.py does.
    inline int Round(float v) { return static_cast<int>(std::floor(v + 0.5f)); }

    inline float Smooth(float a, float b, float t)
    {
        if(t <= a)
            return 0.0f;
        if(t >= b)
            return 1.0f;
        const float u = (t - a) / (b - a);
        return u * u * (3.0f - 2.0f * u);
    }

    struct Lcg
    {
        uint32_t v;
        float    Next() // 0..1
        {
            v = v * 1664525u + 1013904223u;
            return static_cast<float>(v >> 8) * (1.0f / 16777216.0f);
        }
    };

    // The top of the stem's sideways offset in pixels (+ = right: the wind blows from the left).
    inline float Lean(float t)
    {
        const float calm = 0.8f * std::sin(kTwoPi * 0.8f * t) * Smooth(0.5f, 1.0f, t);
        if(t < kGust)
            return calm;
        const float u      = t - kGust;
        const float push   = 2.6f * Smooth(0.0f, 0.25f, u) * (1.0f - 0.65f * Smooth(1.1f, 1.8f, u));
        const float wobble = 0.9f * std::exp(-1.6f * u) * std::sin(kTwoPi * 2.2f * u);
        const float flutter
            = 0.35f * std::sin(kTwoPi * 3.1f * u + 1.0f) * Smooth(0.1f, 0.4f, u) * (1.0f - Smooth(1.0f, 1.6f, u));
        return push + wobble + flutter + calm;
    }

    // The stem pixels up to the head: n (the head's index) and the top's lean.
    struct Stem
    {
        int   n;
        float top;
        int   X(int i) const
        {
            const float s = static_cast<float>(i) / static_cast<float>(kStemLen);
            return kBaseX + Round(top * s * s);
        }
        static int Y(int i) { return kGroundY - i; }
    };

    inline Stem StemAt(float t)
    {
        const int n = Round(static_cast<float>(kStemLen) * Smooth(kGrow0, kGrow1, t));
        return {n < 1 ? 1 : n, Lean(t)};
    }

    inline void Stamp(Canvas& c, const uint16_t* rows, int size, int cx, int cy)
    {
        for(int j = 0; j < size; ++j)
            for(int i = 0; i < size; ++i)
                if((rows[j] >> i) & 1)
                    c.Set(cx - size / 2 + i, cy - size / 2 + j);
    }

    inline void Flower(Canvas& c, float t)
    {
        const Stem st = StemAt(t);
        for(int i = 0; i < st.n; ++i)
            c.Set(st.X(i), Stem::Y(i));
        // the leaves unfurl as the stem passes them
        if(st.n >= 7)
        {
            const int k = Round(4.0f * Smooth(0.30f, 0.50f, t));
            for(int i = 0; i < k; ++i)
                c.Set(st.X(7) + kLeafL[i][0], Stem::Y(7) + kLeafL[i][1]);
        }
        if(st.n >= 12)
        {
            const int k = Round(5.0f * Smooth(0.40f, 0.60f, t));
            for(int i = 0; i < k; ++i)
                c.Set(st.X(12) + kLeafR[i][0], Stem::Y(12) + kLeafR[i][1]);
        }
        if(Smooth(kGrow0, kGrow1, t) <= 0.6f)
            return;
        const float b  = Smooth(kBloom0, kBloom1, t);
        const int   hx = st.X(st.n), hy = Stem::Y(st.n);
        if(b < 0.34f)
            Stamp(c, kBud, 3, hx, hy);
        else if(b < 0.67f)
            Stamp(c, kHalf, 7, hx, hy);
        else
            Stamp(c, kOpen, 9, hx, hy);
    }

    // Each blade: 2-7 px tall, 2-3 px apart across the width, the stem's foot left clear.
    inline void Grass(Canvas& c, float t)
    {
        Lcg rng{kGrassSeed};
        for(int x = 0; x < kWidth;)
        {
            if(x - kBaseX > 1 || kBaseX - x > 1)
            {
                const int   h     = 2 + static_cast<int>(6.0f * rng.Next());
                const float phase = kTwoPi * rng.Next();
                const float at    = 0.4f * static_cast<float>(x) / 128.0f;
                const int   n     = Round(static_cast<float>(h) * Smooth(at, at + 0.2f, t));
                // the flower's wind, arriving later further right, and the blade's own flutter
                const float hf   = static_cast<float>(h);
                const float bend = Lean(t - static_cast<float>(x) / kWindSpeed) * hf / 8.0f
                                 + 0.6f * std::sin(kTwoPi * 1.3f * t + phase) * hf / 6.0f;
                for(int k = 0; k < n; ++k)
                {
                    const float f = static_cast<float>(k + 1) / hf;
                    c.Set(x + Round(bend * f * f), kGroundY - k);
                }
            }
            x += 2 + static_cast<int>(2.0f * rng.Next());
        }
    }

    // Calls fn(x, y) for each lit pixel of POLLEN, row by row (the grains' order).
    template <typename Fn>
    void WordPixels(Fn&& fn)
    {
        static constexpr char kWord[] = "POLLEN";
        const Font&           f       = kFont11x18;
        for(int y = 0; y < f.height; ++y)
            for(int ch = 0; ch < 6; ++ch)
            {
                const uint16_t row = f.data[(kWord[ch] - 32) * f.height + y];
                for(int j = 0; j < f.width; ++j)
                    if((row << j) & 0x8000)
                        fn(kWordX + ch * f.width + j, kWordY + y);
            }
    }

    inline void Grains(Canvas& c, float t)
    {
        if(t < kBlow0)
            return;
        int x0 = kWidth, x1 = 0;
        WordPixels([&](int x, int) {
            x0 = x < x0 ? x : x0;
            x1 = x > x1 ? x : x1;
        });
        const float span = static_cast<float>(x1 - x0);
        Lcg         rng{kGrainSeed};
        WordPixels([&](int tx, int ty) {
            const float order  = static_cast<float>(tx - x0) / span; // left letters first
            const float when   = std::fmin(1.0f, 0.8f * order + 0.2f * rng.Next());
            const float launch = kBlow0 + (kBlow1 - kBlow0) * when;
            const float arc    = 4.0f * rng.Next() - 1.0f; // lifted a little before it settles
            const float phase  = kTwoPi * rng.Next();
            const float u      = (t - launch) / kFlight;
            if(u < 0.0f)
                return;
            if(u >= 1.0f)
            {
                c.Set(tx, ty);
                return;
            }
            const Stem  st = StemAt(launch);
            const float hx = static_cast<float>(st.X(st.n) + 4); // off the right-hand petals
            const float hy = static_cast<float>(Stem::Y(st.n));
            const float e  = 1.0f - (1.0f - u) * (1.0f - u);    // thrown fast, drifts in
            const float x  = hx + (static_cast<float>(tx) - hx) * e + 1.5f * std::sin(phase + 9.0f * u) * (1.0f - u);
            const float y  = hy + (static_cast<float>(ty) - hy) * u - arc * std::sin(0.5f * kTwoPi * u)
                          + 1.5f * std::sin(phase * 1.7f + 7.0f * u) * (1.0f - u);
            c.Set(Round(x), Round(y));
        });
    }
} // namespace detail

// The splash `ms` after it started; `version` as shown ("V0.1").
inline void Draw(Canvas& c, uint32_t ms, const char* version)
{
    using namespace detail;
    const float t = static_cast<float>(ms) * 0.001f;
    c.Clear();
    Grains(c, t);
    Flower(c, t);
    Grass(c, t);
    if(t >= kText)
    {
        char      shown[16];
        const int n = 1 + static_cast<int>((t - kText) / kCharS);
        int       i = 0;
        for(; i < n && i < 15 && version[i] != '\0'; ++i)
            shown[i] = version[i];
        shown[i] = '\0';
        c.Text(kVerX, kVerY, shown, kFont4x6);
    }
}

} // namespace pollen::ui::splash
