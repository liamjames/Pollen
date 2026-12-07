// Pollen UI: the pieces every page is built from (UX.md, Screen anatomy). Platform-free.
// Coordinates and fonts match tools/ux_mock.py, which drew the mock-ups in docs/ux.
#pragma once
#include <cstring>
#include "ui/canvas.h"

namespace pollen::ui
{
// Clock state for the beat pips.
enum class Beat : uint8_t
{
    kNone,    // no clock: a dash
    kLocking, // all four outlined
    kLocked,  // the current beat filled
};

namespace layout
{
    constexpr int kNameRight  = 104; // header text ends before the glitch marker
    constexpr int kFocusRight = 77;  // focus value and footer end before the panel
    constexpr int kPipsX      = 111;
    constexpr int kFooterY    = 26;
} // namespace layout

// Four 3 x 3 pips at x 111-126: the current beat filled, the rest outlined.
inline void BeatPips(Canvas& c, Beat state, int beat)
{
    if(state == Beat::kNone)
    {
        c.HLine(layout::kPipsX + 5, layout::kPipsX + 9, 2);
        return;
    }
    for(int b = 0; b < 4; ++b)
    {
        const int  x0   = layout::kPipsX + b * 4;
        const bool fill = state == Beat::kLocked && b == beat;
        c.Rect(x0, 1, x0 + 2, 3, fill);
        if(!fill)
            c.Set(x0 + 1, 2, false);
    }
}

// Inverted page tag (outlined when the page's block is off), then the parameter name.
inline void Header(Canvas& c, const char* tag, const char* name, bool block_on, Beat beat, int beat_no,
                   bool glitch = false)
{
    int x;
    if(block_on)
        x = c.InvText(0, 0, tag, kFont6x8);
    else
    {
        const int w = Canvas::Width(tag, kFont6x8);
        c.Rect(0, 0, w + 3, 9);
        c.Text(2, 1, tag, kFont6x8);
        x = w + 4;
    }
    c.Text(x + 3, 1, name, kFont6x8, true, layout::kNameRight);
    if(glitch)
        c.Rect(105, 1, 108, 4, true);
    BeatPips(c, beat, beat_no);
}

// The parameter being edited, big, its unit small at the baseline.
inline void FocusValue(Canvas& c, const char* value, const char* unit)
{
    const int x = c.Text(0, 10, value, kFont11x18, true, layout::kFocusRight);
    if(unit && *unit)
        c.Text(x + 1, 18, unit, kFont6x8, true, layout::kFocusRight);
}

// Position among the page's items (dots up to 5, else n/N), then the next item.
inline void Footer(Canvas& c, int index, int count, const char* next)
{
    int x = 0;
    if(count <= 5)
    {
        for(int i = 0; i < count; ++i)
        {
            if(i == index)
                c.Rect(x, 27, x + 2, 29, true);
            else
                c.Set(x + 1, 28);
            x += 4;
        }
    }
    else
    {
        char buf[8], *p = buf;
        auto put        = [&p](int v) {
            if(v >= 10)
                *p++ = static_cast<char>('0' + v / 10);
            *p++ = static_cast<char>('0' + v % 10);
        };
        put(index + 1);
        *p++ = '/';
        put(count);
        *p = '\0';
        x  = c.Text(0, layout::kFooterY, buf, kFont4x6);
    }
    c.Text(x + 4, layout::kFooterY, next, kFont4x6, true, layout::kFocusRight);
}

// The panel's dotted divider; the panel is x 80-127, y 11-31.
inline void Panel(Canvas& c) { c.VLine(78, 12, 31, 2); }

inline void PanelOff(Canvas& c) { c.Text(91, 15, "OFF", kFont7x10); }

// A notice: a centred inverse box over the screen.
inline void Notice(Canvas& c, const char* text)
{
    c.Rect(8, 10, 119, 25, true);
    c.Rect(9, 11, 118, 24, false, false);
    const int w = Canvas::Width(text, kFont6x8);
    c.Text((kWidth - w) / 2, 14, text, kFont6x8, false, 118);
}

// SYSTEM -> UPDATE, just before the reset into the Daisy bootloader: the screen is all
// that tells the player the module is waiting for USB and hasn't hung (the OLED keeps
// this frame while the bootloader runs; it can't draw).
inline void UpdateMode(Canvas& c)
{
    c.Clear();
    c.Text(0, 0, "UPDATE", kFont11x18);
    c.Text(72, 2, "WAITING", kFont4x6);
    c.Text(72, 9, "FOR USB", kFont4x6);
    c.Text(0, 20, "SEND POLLEN.BIN (DFU)", kFont4x6);
    c.Text(0, 26, "POWER OFF AND ON: EXIT", kFont4x6);
}

// The three-turn confirm's states, as the focus value shows them.
inline const char* ConfirmText(int step)
{
    static const char* const kSteps[] = {"-", ">", ">>", "GO"};
    return kSteps[step < 0 ? 0 : step > 3 ? 3 : step];
}

} // namespace pollen::ui
