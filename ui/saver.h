// Pollen UI: the screen saver (UX.md, Live-use details; docs/plans/SAVER.md). Platform-free.
//
// After SAVER minutes without a touch the page gives way to a field at night: the camera
// pans slowly along a strip of grass like the splash's, daisies now and then, a far bank of
// grass sliding by at half the speed, and petals tumbling across the sky on the wind. Every
// so often the breeze swells: the petals speed up and spin, and the grass leans over as the
// gust crosses it from the left. Nothing on it stands still, so no pixel burns in.
//
// As the splash, every frame is a function of its time alone: the field comes from hashes
// of world positions and each petal from a hash of its lap, so there is no state and a late
// frame just skips ahead. Time is kept in double (hours of panning outrun a float's
// millisecond); everything per pixel is float.
#pragma once
#include <cmath>
#include <cstdint>
#include "ui/canvas.h"

namespace pollen::ui::saver
{
constexpr uint32_t kFrameMs = 100; // 10 a second, as an idle page (fix list F3)

namespace detail
{
    constexpr float  kTwoPi  = 6.28318531f;
    constexpr double kTwoPiD = 6.283185307179586;

    // The field
    constexpr int    kGroundY  = 31;
    constexpr double kPan      = 4.0;  // px/s, the near grass and daisies; the far bank at half
    constexpr int    kBladeGap = 3;    // a near blade every 2-4 px
    constexpr int    kTuftGap  = 5;    // a far tuft every 4-6 px
    constexpr int    kFarY     = 24;   // the far bank's foot, rolling up to 3 px higher
    constexpr int    kDaisyLot = 64;   // world px: at most one near daisy in each
    constexpr int    kDaisyPct = 45;   // ... with this chance: about one a screen
    constexpr float  kGrowS    = 1.2f; // the field grows in, left to right, as the splash's

    // The wind: a breeze, swelling to (1 + kGustAmp) x every kGustS seconds, from the left.
    constexpr double kGustS     = 26.0;
    constexpr double kGustAmp   = 2.5;
    constexpr float  kWindSpeed = 60.0f; // px/s: a gust reaches the right a couple of seconds later

    // Petals
    constexpr int kPetals    = 7;
    constexpr int kPetalSpan = kWidth + 8; // a lap: off the right edge, back in from the left

    constexpr uint32_t kSeed = 0x44414953u; // 'DAIS'

    // Heads, one row a byte (bit 0 the left column), drawn about the middle.
    constexpr uint16_t kDaisy[7] = {0x14, 0x36, 0x63, 0x08, 0x63, 0x36, 0x14};
    constexpr uint16_t kSmall[5] = {0x0A, 0x11, 0x04, 0x11, 0x0A};

    // A petal tumbling: flat, tilted, edge on, tilted the other way. Pixels from its point.
    constexpr int8_t kPetal[4][2][2] = {
        {{0, 0}, {1, 0}}, {{0, 0}, {1, 1}}, {{0, 0}, {0, 0}}, {{1, 0}, {0, 1}}};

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

    // lowbias32 (Chris Wellons): a well-mixed hash of a world position or a lap.
    inline uint32_t Hash(uint32_t x)
    {
        x ^= x >> 16;
        x *= 0x7feb352du;
        x ^= x >> 15;
        x *= 0x846ca68bu;
        x ^= x >> 16;
        return x;
    }
    inline uint32_t Hash(uint32_t a, int32_t b) { return Hash(a ^ Hash(static_cast<uint32_t>(b) + kSeed)); }
    inline float    Unit(uint32_t h) { return static_cast<float>(h >> 8) * (1.0f / 16777216.0f); } // 0..1

    // How far through a cycle of `period` seconds, 0..1, without losing the fraction to t's size.
    inline float Cycle(double t, double period)
    {
        const double c = t / period;
        return static_cast<float>(c - std::floor(c));
    }
    inline float Wave(double t, double period, float phase = 0.0f)
    {
        return std::sin(kTwoPi * Cycle(t, period) + phase);
    }

    // The gust, 0..1: a squared raised cosine, peaking halfway through each kGustS.
    inline float Gust(double t)
    {
        const float r = 0.5f - 0.5f * std::cos(kTwoPi * Cycle(t, kGustS));
        return r * r;
    }
    // The wind's distance: seconds of the plain breeze, so a petal's lap is its speed times
    // this. The integral of 1 + kGustAmp x Gust, exact, so the petals never stop or go back.
    inline double Blown(double t)
    {
        const double laps = std::floor(t / kGustS);
        const double x    = kTwoPiD * (t / kGustS - laps);
        const double part = kGustS / kTwoPiD * (1.5 * x - 2.0 * std::sin(x) + 0.25 * std::sin(2.0 * x)) / 4.0;
        return t + kGustAmp * (0.375 * kGustS * laps + part);
    }

    // How far a stalk at screen x leans at its top, in px per px of height (+ = right): its own
    // slow sway, and the gust arriving later further right.
    inline float Lean(double t, int x, float phase, float sway)
    {
        const double arrive = t - static_cast<double>(x) / static_cast<double>(kWindSpeed);
        return sway * Wave(t, 3.1, phase) + 0.9f * Gust(arrive);
    }

    // The field grows in at the start, left to right: 0..1 at screen x.
    inline float Grown(double t, int x)
    {
        const float at = 0.5f * static_cast<float>(x) / static_cast<float>(kWidth);
        return Smooth(at, at + 0.5f * kGrowS, static_cast<float>(t));
    }

    inline int Cam(double t, double speed) { return static_cast<int>(std::floor(t * speed)); }

    // A stalk h px tall from (x, foot) bending by `top` px at its tip.
    inline void Stalk(Canvas& c, int x, int foot, int n, float h, float top)
    {
        for(int k = 0; k < n; ++k)
        {
            const float f = static_cast<float>(k + 1) / h;
            c.Set(x + Round(top * f * f), foot - k);
        }
    }

    inline void Stamp(Canvas& c, const uint16_t* rows, int size, int cx, int cy)
    {
        for(int j = 0; j < size; ++j)
            for(int i = 0; i < size; ++i)
                if((rows[j] >> i) & 1)
                    c.Set(cx - size / 2 + i, cy - size / 2 + j);
    }

    // The far bank's foot at world x: low rolling ground, kFarY up to 3 px higher.
    inline int FarFoot(int w)
    {
        const float x = static_cast<float>(w);
        return kFarY - Round(1.4f + 0.9f * std::sin(kTwoPi * x / 97.0f) + 0.6f * std::sin(kTwoPi * x / 41.0f));
    }

    // The far bank, at half the pan: tufts 1-3 px on low rolling ground.
    inline void FarBank(Canvas& c, double t)
    {
        const int cam = Cam(t, 0.5 * kPan);
        for(int k = cam / kTuftGap - 1; k <= (cam + kWidth) / kTuftGap + 1; ++k)
        {
            const uint32_t h = Hash(0x46415231u, k); // 'FAR1'
            const int      w = k * kTuftGap + static_cast<int>(h % 3u) - 1;
            const int      x = w - cam;
            const float    g = Grown(t, x);
            const float    hf = 1.0f + static_cast<float>((h >> 4) % 3u);
            const int      n = Round(hf * g);
            Stalk(c, x, FarFoot(w), n, hf, 0.5f * Lean(t, x, Unit(h) * kTwoPi, 0.3f));
        }
    }

    // The near grass: a blade every 2-4 px, 2-7 px tall, each with its own sway.
    inline void Grass(Canvas& c, double t)
    {
        const int cam = Cam(t, kPan);
        for(int k = cam / kBladeGap - 1; k <= (cam + kWidth) / kBladeGap + 1; ++k)
        {
            const uint32_t h = Hash(0x47524153u, k); // 'GRAS'
            const int      x = k * kBladeGap + static_cast<int>(h & 1u) - cam;
            const float    hf = 2.0f + static_cast<float>((h >> 1) % 6u);
            const int      n  = Round(hf * Grown(t, x));
            Stalk(c, x, kGroundY, n, hf, hf * 0.22f * Lean(t, x, Unit(h) * kTwoPi, 0.5f));
        }
    }

    // Now and then a daisy: a stalk 10-16 px with a leaf, its head nodding in the wind.
    inline void Daisies(Canvas& c, double t)
    {
        const int cam = Cam(t, kPan);
        for(int j = cam / kDaisyLot - 1; j <= (cam + kWidth) / kDaisyLot + 1; ++j)
        {
            const uint32_t h = Hash(0x44535931u, j); // 'DSY1'
            if(h % 100u >= static_cast<uint32_t>(kDaisyPct))
                continue;
            const int   x   = j * kDaisyLot + 10 + static_cast<int>((h >> 8) % static_cast<uint32_t>(kDaisyLot - 20)) - cam;
            const float g   = Grown(t, x);
            const bool  big = ((h >> 20) & 3u) != 0; // three in four full size
            const float len = (big ? 12.0f : 9.0f) + static_cast<float>((h >> 22) % 5u);
            const int   n   = Round(len * g);
            if(n < 1)
                continue;
            const float top = len * 0.18f * Lean(t, x, Unit(h >> 2) * kTwoPi, 0.35f);
            Stalk(c, x, kGroundY, n, len, top);
            const int   leaf = n / 3;
            const int   side = (h >> 25) & 1u ? 1 : -1;
            if(n > 4)
            {
                const float f  = static_cast<float>(leaf + 1) / len;
                const int   lx = x + Round(top * f * f);
                c.Set(lx + side, kGroundY - leaf);
                c.Set(lx + 2 * side, kGroundY - leaf - 1);
            }
            if(g > 0.85f)
            {
                const int hx = x + Round(top), hy = kGroundY - n;
                if(big)
                    Stamp(c, kDaisy, 7, hx, hy - 1);
                else
                    Stamp(c, kSmall, 5, hx, hy - 1);
            }
        }
    }

    // A petal's place on screen, and which way up it is (0-3, kPetal).
    struct Petal
    {
        int x, y, turn;
    };
    inline Petal PetalAt(double t, int i)
    {
        const uint32_t hi   = Hash(0x50455431u, i); // 'PET1'
        const double   v    = 6.0 + 7.0 * static_cast<double>(Unit(hi));  // px per breeze-second
        const double   span = static_cast<double>(kPetalSpan);
        const double   run  = span * static_cast<double>(Unit(hi >> 3)) + v * Blown(t);
        const double   lap  = std::floor(run / span);
        const float    u    = static_cast<float>(run / span - lap); // across the screen, 0..1
        // each lap a new height, fall and bob
        const uint32_t hl   = Hash(hi, static_cast<int32_t>(static_cast<int64_t>(lap) & 0x7FFFFFFF));
        const float    y0   = 1.0f + 13.0f * Unit(hl);
        const float    fall = 3.0f + 7.0f * Unit(hl >> 5);
        const float    bob  = 1.0f + 1.5f * Unit(hl >> 10);
        const double   bobs = 1.7 + 1.4 * static_cast<double>(Unit(hl >> 15));
        const float    y    = y0 + fall * u + bob * Wave(t, bobs, kTwoPi * Unit(hl >> 20));
        const double   spin = (0.5 + 0.8 * static_cast<double>(Unit(hi >> 11))) * Blown(t) + static_cast<double>(Unit(hl));
        const int      turn = static_cast<int>(4.0 * (spin - std::floor(spin))) & 3;
        return {Round(u * static_cast<float>(kPetalSpan)) - 4, Round(y), turn};
    }

    inline void Petals(Canvas& c, double t)
    {
        const float in = Smooth(0.5f * kGrowS, 1.5f * kGrowS, static_cast<float>(t)); // they drift in after
        for(int i = 0; i < kPetals; ++i)
        {
            if(static_cast<float>(i) >= in * static_cast<float>(kPetals))
                break;
            const Petal p = PetalAt(t, i);
            for(const auto& d : kPetal[p.turn])
                c.Set(p.x + d[0], p.y + d[1]);
        }
    }
} // namespace detail

// The saver `ms` after it started.
inline void Draw(Canvas& c, uint32_t ms)
{
    using namespace detail;
    const double t = static_cast<double>(ms) * 0.001;
    c.Clear();
    FarBank(c, t);
    Grass(c, t);
    Daisies(c, t);
    Petals(c, t);
}

} // namespace pollen::ui::saver
