// The power-up splash (ui/splash.h): where each part may draw, when the word is whole,
// and that a frame depends on its time alone.
#include <chrono>
#include <cstring>
#include "test.h"
#include "ui/splash.h"

using namespace pollen;
namespace sp = ui::splash;

namespace
{
constexpr uint32_t kEndMs = sp::kDurationMs + 3000; // a safe boot's hold keeps it moving

ui::Canvas Word()
{
    ui::Canvas c;
    c.Clear();
    c.Text(sp::detail::kWordX, sp::detail::kWordY, "POLLEN", ui::kFont11x18);
    return c;
}

// The lit pixels' bounds over every frame of one part.
struct Box
{
    int x0 = ui::kWidth, y0 = ui::kHeight, x1 = -1, y1 = -1;
    void Add(const ui::Canvas& c)
    {
        for(int y = 0; y < ui::kHeight; ++y)
            for(int x = 0; x < ui::kWidth; ++x)
                if(c.Get(x, y))
                {
                    x0 = x < x0 ? x : x0;
                    x1 = x > x1 ? x : x1;
                    y0 = y < y0 ? y : y0;
                    y1 = y > y1 ? y : y1;
                }
    }
};
} // namespace

TEST(splash_parts_keep_to_their_places)
{
    Box flower, grass;
    for(uint32_t ms = 0; ms <= kEndMs; ms += 5)
    {
        const float t = static_cast<float>(ms) * 0.001f;
        ui::Canvas  c;
        c.Clear();
        sp::detail::Flower(c, t);
        flower.Add(c);
        c.Clear();
        sp::detail::Grass(c, t);
        grass.Add(c);
    }
    const int word_x0 = sp::detail::kWordX;
    const int word_y1 = sp::detail::kWordY + ui::kFont11x18.height - 1;
    CHECK(flower.x0 >= 0 && flower.x1 < word_x0); // clear of the word, never off the left edge
    CHECK(grass.y0 > word_y1 + 2 && grass.y1 == ui::kHeight - 1);
    METRIC("splash: flower x %d-%d y %d-%d; grass y %d-%d (word x from %d, rows to %d)", flower.x0, flower.x1,
           flower.y0, flower.y1, grass.y0, grass.y1, word_x0, word_y1);
}

TEST(splash_grains_make_the_word)
{
    const ui::Canvas word = Word();
    int              grains = 0, first_ms = -1, whole_ms = -1;
    for(int y = 0; y < ui::kHeight; ++y)
        for(int x = 0; x < ui::kWidth; ++x)
            grains += word.Get(x, y) ? 1 : 0;
    for(uint32_t ms = 0; ms <= kEndMs; ms += 5)
    {
        ui::Canvas c;
        c.Clear();
        sp::detail::Grains(c, static_cast<float>(ms) * 0.001f);
        bool any = false;
        for(int y = 0; y < ui::kHeight && !any; ++y)
            for(int x = 0; x < ui::kWidth && !any; ++x)
                any = c.Get(x, y);
        if(any && first_ms < 0)
            first_ms = static_cast<int>(ms);
        if(c == word && whole_ms < 0)
            whole_ms = static_cast<int>(ms);
        if(whole_ms >= 0)
            CHECK(c == word); // and stays whole
    }
    CHECK(first_ms >= 1000 && whole_ms > 0 && whole_ms <= 2600);
    METRIC("splash: %d grains, the first at %d ms, the word whole at %d ms", grains, first_ms, whole_ms);
}

TEST(splash_last_frame)
{
    ui::Canvas c, d;
    sp::Draw(c, sp::kDurationMs, "V0.1");
    const ui::Canvas word = Word();
    for(int y = 0; y < ui::kHeight; ++y)
        for(int x = sp::detail::kWordX; x < sp::detail::kWordX + 66; ++x)
            if(word.Get(x, y))
                CHECK(c.Get(x, y));
    // the version, whole, at x 83: the longest that fits is 11 characters
    d.Clear();
    d.Text(sp::detail::kVerX, sp::detail::kVerY, "V0.1", ui::kFont4x6);
    for(int y = sp::detail::kVerY; y < sp::detail::kVerY + 6; ++y)
        for(int x = sp::detail::kVerX; x < sp::detail::kVerX + 16; ++x)
            CHECK(c.Get(x, y) == d.Get(x, y));
    CHECK(sp::detail::kVerX + 11 * ui::kFont4x6.width <= ui::kWidth);
}

TEST(splash_frame_is_its_time_alone)
{
    ui::Canvas a, b;
    sp::Draw(a, 1500, "V0.1");
    for(uint32_t ms = 0; ms <= kEndMs; ms += 97)
        sp::Draw(b, ms, "V0.1");
    sp::Draw(b, 1500, "V0.1");
    CHECK(a == b);
    // something moves from one frame to the next all the way through (the grass at least)
    int still = 0;
    for(uint32_t ms = sp::kFrameMs; ms <= kEndMs; ms += sp::kFrameMs)
    {
        sp::Draw(a, ms - sp::kFrameMs, "V0.1");
        sp::Draw(b, ms, "V0.1");
        still += a == b ? 1 : 0;
    }
    METRIC("splash: %d of %u frames unchanged from the one before", still, kEndMs / sp::kFrameMs);
    CHECK(still < 10);
}

TEST(splash_draw_time)
{
    ui::Canvas c;
    double     worst = 0.0;
    for(uint32_t ms = 0; ms <= sp::kDurationMs; ms += sp::kFrameMs)
    {
        const auto t0 = std::chrono::steady_clock::now();
        sp::Draw(c, ms, "V0.1");
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        worst           = us > worst ? us : worst;
    }
    METRIC("splash: worst frame %.0f us to draw on this computer (sanitisers on)", worst);
}
