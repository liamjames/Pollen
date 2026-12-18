// The screen saver (ui/saver.h, Ui's saver): no pixel stands still, a frame is its time
// alone, the petals only go forwards, and when it starts and how a touch wakes it.
#include <chrono>
#include <cmath>
#include <vector>
#include "core/params.h"
#include "test.h"
#include "ui/saver.h"
#include "ui/ui.h"

using namespace pollen;
using core::ParamId;
using ui::Ev;
namespace sv = ui::saver;

namespace
{
struct NullHost : ui::UiHost
{
    void InitAll() override {}
    bool LoadPreset(int, int) override { return true; }
    bool SavePreset(int) override { return true; }
    bool UserSlot(int, int&) const override { return false; }
};

int Lit(const ui::Canvas& c)
{
    int n = 0;
    for(int y = 0; y < ui::kHeight; ++y)
        for(int x = 0; x < ui::kWidth; ++x)
            n += c.Get(x, y) ? 1 : 0;
    return n;
}
} // namespace

// Burn-in: over 20 minutes of frames, how long each pixel is lit, in all and at a stretch.
TEST(saver_nothing_stands_still)
{
    constexpr uint32_t kRunMs = 20 * 60 * 1000;
    constexpr int      kN     = ui::kWidth * ui::kHeight;
    std::vector<uint32_t> on(kN, 0), run(kN, 0), longest(kN, 0);
    int                   frames = 0, top = ui::kHeight, least = kN, most = 0;
    for(uint32_t ms = 0; ms < kRunMs; ms += sv::kFrameMs, ++frames)
    {
        ui::Canvas c;
        sv::Draw(c, ms);
        const int lit = Lit(c);
        if(ms > 3000) // grown in
        {
            least = lit < least ? lit : least;
            most  = lit > most ? lit : most;
        }
        for(int y = 0; y < ui::kHeight; ++y)
            for(int x = 0; x < ui::kWidth; ++x)
            {
                const int i = y * ui::kWidth + x;
                if(c.Get(x, y))
                {
                    top = y < top ? y : top;
                    ++on[i];
                    longest[i] = ++run[i] > longest[i] ? run[i] : longest[i];
                }
                else
                    run[i] = 0;
            }
    }
    float duty = 0.0f, stretch = 0.0f, mean = 0.0f;
    for(int i = 0; i < kN; ++i)
    {
        const float d = static_cast<float>(on[i]) / static_cast<float>(frames);
        duty          = d > duty ? d : duty;
        mean += d / static_cast<float>(kN);
        const float s = static_cast<float>(longest[i] * sv::kFrameMs) * 0.001f;
        stretch       = s > stretch ? s : stretch;
    }
    CHECK(duty < 0.5f);     // no pixel lit most of the time
    CHECK(stretch < 20.0f); // nor for long at a stretch
    CHECK(least > 60 && most < 600); // a field, never empty, never a wall of light
    METRIC("saver: 20 min, busiest pixel lit %.0f%% of the time, longest stretch %.1f s, mean %.1f%% of the screen lit; "
           "%d-%d pixels a frame, nothing above row %d",
           static_cast<double>(duty * 100.0f), static_cast<double>(stretch), static_cast<double>(mean * 100.0f), least,
           most, top);
}

TEST(saver_frame_is_its_time_alone)
{
    // the same time draws the same frame whatever came before; days in, still a field
    ui::Canvas a, b, c;
    sv::Draw(a, 61234);
    sv::Draw(b, 5);
    sv::Draw(b, 61234);
    CHECK(a == b);
    sv::Draw(c, 30u * 24u * 3600u * 1000u); // 30 days
    CHECK(Lit(c) > 60);
    // and a frame is cheap: the M7 has 100 ms
    const auto t0 = std::chrono::steady_clock::now();
    for(uint32_t ms = 0; ms < 600000; ms += sv::kFrameMs)
        sv::Draw(a, ms);
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 6000.0;
    METRIC("saver: %.1f us a frame on the host (sanitisers on)", us);
}

// The petals ride the wind's distance: it only grows, faster in a gust, with no jump where
// one gust cycle meets the next.
TEST(saver_petals_only_go_forwards)
{
    double prev = sv::detail::Blown(0.0), slow = 1e9, fast = 0.0, jump = 0.0;
    for(double t = 0.01; t < 200.0; t += 0.01)
    {
        const double b = sv::detail::Blown(t);
        const double v = (b - prev) / 0.01;
        slow           = v < slow ? v : slow;
        fast           = v > fast ? v : fast;
        prev           = b;
    }
    for(int k = 1; k < 8; ++k)
    {
        const double at = k * sv::detail::kGustS;
        const double d  = std::fabs(sv::detail::Blown(at + 1e-6) - sv::detail::Blown(at - 1e-6));
        jump            = d > jump ? d : jump;
    }
    CHECK(slow > 0.99 && slow < 1.01);
    CHECK(fast > 3.4 && fast < 3.6);
    CHECK(jump < 1e-3);
    METRIC("saver: the wind from %.2fx to %.2fx the breeze, largest step between gusts %.1e", slow, fast, jump);
}

TEST(saver_starts_and_wakes)
{
    static core::ParamStore s; // big: off the stack
    s.Defaults();
    NullHost         h;
    ui::Ui           u(s, h);
    core::Meters     m;
    ui::Canvas       c;
    const uint32_t   min = 60000;
    uint32_t         t   = 0; // the last touch: power-up
    u.Wake(false, false, t);
    u.Knobs(m.knob, t); // the first call only takes the positions in
    const int32_t page = s.Get(ParamId::kUiPage);
    CHECK(s.Get(ParamId::kSaver) == 10 && !u.Saving());

    // SAVER minutes after the last touch, at a third of the brightness and the idle rate
    u.Draw(c, m, t += 10 * min - 1);
    CHECK(!u.Saving());
    u.Draw(c, m, t += 1);
    CHECK(u.Saving());
    CHECK(u.Brightness() == 3 && u.FrameMs(t) == sv::kFrameMs);
    ui::Canvas field;
    sv::Draw(field, 0);
    CHECK(c == field);

    // a press wakes it and does nothing else, nor does its release's click
    u.Wake(true, false, t += 10);
    CHECK(!u.Saving() && u.Brightness() == s.Get(ParamId::kBrightness));
    u.Wake(false, false, t += 50);
    u.Input({Ev::kClickRight, 0}, t);
    u.Wake(false, false, t += 50);
    u.Input({Ev::kTurnLeft, 1}, t); // still within kWakeMs: dropped
    CHECK(s.Get(ParamId::kUiPage) == page);
    for(int i = 0; i < 10; ++i)
        u.Wake(false, false, t += 50);
    u.Input({Ev::kTurnLeft, 1}, t); // awake now: a turn moves the page
    CHECK(s.Get(ParamId::kUiPage) != page);

    // a turn wakes it too, and is dropped
    u.Wake(false, false, t += 10 * min);
    u.Draw(c, m, t);
    CHECK(u.Saving());
    const int32_t page2 = s.Get(ParamId::kUiPage);
    u.Wake(false, true, t += 10);
    u.Input({Ev::kTurnLeft, 1}, t);
    CHECK(!u.Saving() && s.Get(ParamId::kUiPage) == page2);

    // a knob turned by hand wakes it and shows its touch view
    for(int i = 0; i < 20; ++i)
        u.Wake(false, false, t += 50);
    u.Draw(c, m, t += 10 * min);
    CHECK(u.Saving());
    m.knob[2] += 0.1f;
    u.Knobs(m.knob, t += 33);
    CHECK(!u.Saving() && u.Touching(t));

    // a notice shows over the field
    u.Draw(c, m, t += 10 * min);
    CHECK(u.Saving());
    u.Notice("CLOCK STOPPED", t);
    u.Draw(c, m, t += 33);
    CHECK(u.Saving() && c != field);

    // OFF: never
    s.Set(ParamId::kSaver, 0);
    u.Draw(c, m, t += 10);
    CHECK(!u.Saving());
    u.Draw(c, m, t += 60 * min);
    CHECK(!u.Saving());

    // past the millisecond counter's wrap it stays on until a touch
    s.Set(ParamId::kSaver, 1);
    u.Wake(true, false, t = 0xFFFFFFFFu - 30 * 1000);
    u.Wake(false, false, t += 10);
    for(int i = 0; i < 10; ++i)
        u.Wake(false, false, t += 50);
    u.Draw(c, m, t += min);
    CHECK(u.Saving());
    u.Draw(c, m, t += 40u * 24u * 3600u * 1000u);
    CHECK(u.Saving());
}
