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
    kNone,    // a dash (unused since the internal tempo moves the pips, plan C2)
    kLocking, // all outlined
    kLocked,  // the current beat filled (a clock, held or not, or the internal tempo)
};

namespace layout
{
    constexpr int kNameRight  = 104; // header text ends before the glitch marker
    constexpr int kFocusRight = 77;  // focus value and footer end before the panel
    constexpr int kPipsX      = 111;
    constexpr int kFooterY    = 26;
} // namespace layout

// 3 x 3 pips at x 111-126, one a beat: the current beat filled, the rest outlined. Up to
// four on one row (y 1-3); bars of 5-8 beats on two rows (y 1-3 and 5-7); longer bars
// count their beat modulo 8 on the two rows (plan C3). `beat` is 0 .. pips - 1.
inline int PipCount(int beats) { return beats < 1 ? 1 : beats > 8 ? 8 : beats; }
inline void BeatPips(Canvas& c, Beat state, int beat, int beats = 4)
{
    if(state == Beat::kNone)
    {
        c.HLine(layout::kPipsX + 5, layout::kPipsX + 9, 2);
        return;
    }
    const int n = PipCount(beats);
    for(int b = 0; b < n; ++b)
    {
        const int  x0   = layout::kPipsX + (b % 4) * 4;
        const int  y0   = 1 + (b / 4) * 4;
        const bool fill = state == Beat::kLocked && b == beat;
        c.Rect(x0, y0, x0 + 2, y0 + 2, fill);
        if(!fill)
            c.Set(x0 + 1, y0 + 1, false);
    }
}

// Inverted page tag (outlined when the page's block is off), then the parameter name.
inline void Header(Canvas& c, const char* tag, const char* name, bool block_on, Beat beat, int beat_no,
                   bool glitch = false, int beats = 4)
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
    BeatPips(c, beat, beat_no, beats);
}

// The parameter being edited, big, its unit small at the baseline.
inline void FocusValue(Canvas& c, const char* value, const char* unit)
{
    const int x = c.Text(0, 10, value, kFont11x18, true, layout::kFocusRight);
    if(unit && *unit)
        c.Text(x + 1, 18, unit, kFont6x8, true, layout::kFocusRight);
}

// "n/N" (1-based) into buf (8 bytes is enough for 99/99); returns buf.
inline const char* ItemPos(char* buf, int index, int count)
{
    char* p   = buf;
    auto  put = [&p](int v) {
        if(v >= 10)
            *p++ = static_cast<char>('0' + v / 10);
        *p++ = static_cast<char>('0' + v % 10);
    };
    put(index + 1);
    *p++ = '/';
    put(count);
    *p = '\0';
    return buf;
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
        char buf[8];
        x = c.Text(0, layout::kFooterY, ItemPos(buf, index, count), kFont4x6);
    }
    c.Text(x + 4, layout::kFooterY, next, kFont4x6, true, layout::kFocusRight);
}

// The page tab strip (UX.md, Navigation): while the left encoder turns, the header shows
// the ring. The current page's tag is inverse and centred (outlined if its block is off),
// up to two tags each side in 6x8, wrapping round. `tags` are the enabled pages in ring
// order. The other tags sit a row above the current one's text, so their cells end at row 7
// and two dark rows part them from the rule. With `rule` it takes rows 0-9 and row 9 is the
// page rule: a dot per page, a dash for the current one. Without (HOME, whose meters start
// at row 8) it leaves row 8 alone but for the current tag's box.
inline void TabStrip(Canvas& c, const char* const* tags, int count, int index, bool on, bool rule)
{
    c.Rect(0, 0, kWidth - 1, rule ? 9 : 7, true, false);
    if(count <= 0)
        return;
    const char* cur = tags[index];
    const int   w   = Canvas::Width(cur, kFont6x8) + 2; // the box, margins included
    const int   cx  = kWidth / 2 - w / 2;
    if(on)
        c.InvText(cx, 0, cur, kFont6x8);
    else
    {
        c.Rect(cx, 0, cx + w - 1, 8, true, false);
        c.Rect(cx, 0, cx + w - 1, 8);
        c.Text(cx + 1, 1, cur, kFont6x8);
    }
    const int side = count - 1 < 4 ? (count - 1) / 2 : 2; // never the same tag twice
    int       r = cx + w + 4, l = cx - 4;
    for(int k = 1; k <= side; ++k)
    {
        r = c.Text(r, 0, tags[(index + k) % count], kFont6x8) + 4;
        const char* t = tags[(index - k + count) % count];
        l -= Canvas::Width(t, kFont6x8);
        c.Text(l, 0, t, kFont6x8);
        l -= 4;
    }
    if(!rule)
        return;
    for(int i = 0; i < count; ++i)
    {
        const int a = i * kWidth / count, b = (i + 1) * kWidth / count - 1;
        if(i == index)
            c.HLine(a, b - 1, 9);
        else
            c.Set((a + b) / 2, 9);
    }
}

// The panel's dotted divider; the panel is x 80-127, y 11-31.
inline void Panel(Canvas& c) { c.VLine(78, 12, 31, 2); }

inline void PanelOff(Canvas& c) { c.Text(91, 15, "OFF", kFont7x10); }

// A notice: a centred inverse box over the screen; in the small font if it's too long
// (`CC23 CH16 > GLT FILTER`).
inline void Notice(Canvas& c, const char* text)
{
    c.Rect(8, 10, 119, 25, true);
    c.Rect(9, 11, 118, 24, false, false);
    const int w = Canvas::Width(text, kFont6x8);
    if(w <= 102) // 17 characters: the box holds 18, touching its line
        c.Text((kWidth - w) / 2, 14, text, kFont6x8, false, 118);
    else
        c.Text((kWidth - Canvas::Width(text, kFont4x6)) / 2, 15, text, kFont4x6, false, 118);
}

// The three-turn confirm's states, as the focus value shows them.
inline const char* ConfirmText(int step)
{
    static const char* const kSteps[] = {"-", ">", ">>", "GO"};
    return kSteps[step < 0 ? 0 : step > 3 ? 3 : step];
}

} // namespace pollen::ui
