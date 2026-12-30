// Pollen UI: the 128 x 32 1-bit framebuffer and its drawing. Platform-free.
//
// 512 bytes in the SSD1306's page order (byte = x + 128 * (y / 8), bit = y % 8), so the
// firmware sends it as it is and the host turns it into a PNG.
//
// Text follows libDaisy's WriteString, so what fits here fits on the module: every glyph
// paints its whole cell, background included, and a character that would cross the edge
// is not drawn at all (nor anything after it). Text() adds a right edge (UX.md: every
// text region has one), and InvText() the 1 px lit margin inverse text needs.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include "ui/fonts.h"

namespace pollen::ui
{
constexpr int kWidth = 128, kHeight = 32;

class Canvas
{
  public:
    Canvas() { Clear(); }

    void Clear() { std::memset(buf_, 0, sizeof(buf_)); }
    const uint8_t* Data() const { return buf_; }
    static constexpr int Bytes() { return kWidth * kHeight / 8; }
    bool operator==(const Canvas& o) const { return std::memcmp(buf_, o.buf_, sizeof(buf_)) == 0; }
    bool operator!=(const Canvas& o) const { return !(*this == o); }

    void Set(int x, int y, bool on = true)
    {
        if(x < 0 || x >= kWidth || y < 0 || y >= kHeight)
            return;
        const uint8_t bit = static_cast<uint8_t>(1u << (y & 7));
        uint8_t&      b   = buf_[x + kWidth * (y >> 3)];
        b                 = on ? static_cast<uint8_t>(b | bit) : static_cast<uint8_t>(b & ~bit);
    }
    bool Get(int x, int y) const
    {
        return x >= 0 && x < kWidth && y >= 0 && y < kHeight && ((buf_[x + kWidth * (y >> 3)] >> (y & 7)) & 1);
    }
    void Xor(int x, int y)
    {
        if(x >= 0 && x < kWidth && y >= 0 && y < kHeight)
            buf_[x + kWidth * (y >> 3)] ^= static_cast<uint8_t>(1u << (y & 7));
    }

    // The whole picture dx to the right and dy down (each 0 or more); what leaves is lost.
    void Shift(int dx, int dy)
    {
        for(int y = kHeight - 1; y >= 0; --y)
            for(int x = kWidth - 1; x >= 0; --x)
                Set(x, y, Get(x - dx, y - dy));
    }

    void Rect(int x0, int y0, int x1, int y1, bool fill = false, bool on = true)
    {
        for(int y = y0; y <= y1; ++y)
            for(int x = x0; x <= x1; ++x)
                if(fill || x == x0 || x == x1 || y == y0 || y == y1)
                    Set(x, y, on);
    }
    void HLine(int x0, int x1, int y, int step = 1, bool on = true)
    {
        for(int x = x0; x <= x1; x += step)
            Set(x, y, on);
    }
    void VLine(int x, int y0, int y1, int step = 1, bool on = true)
    {
        for(int y = y0; y <= y1; y += step)
            Set(x, y, on);
    }

    // A straight line, both ends included (the mock-ups' line, with C rounding).
    void Line(int x0, int y0, int x1, int y1, bool on = true)
    {
        const int dx = x1 - x0, dy = y1 - y0;
        int       n  = dx < 0 ? -dx : dx;
        n            = (dy < 0 ? -dy : dy) > n ? (dy < 0 ? -dy : dy) : n;
        n            = n < 1 ? 1 : n;
        for(int i = 0; i <= n; ++i)
            Set(static_cast<int>(std::lround(x0 + static_cast<double>(dx) * i / n)),
                static_cast<int>(std::lround(y0 + static_cast<double>(dy) * i / n)), on);
    }

    static int Width(const char* s, const Font& f) { return static_cast<int>(std::strlen(s)) * f.width; }

    // Draws `s` from (x, y) until a character would cross `right` (exclusive) or the
    // bottom; returns the x after the last character drawn.
    int Text(int x, int y, const char* s, const Font& f, bool on = true, int right = kWidth)
    {
        if(right > kWidth)
            right = kWidth;
        for(; *s; ++s)
        {
            const int c = static_cast<unsigned char>(*s);
            if(c < 32 || c > 126)
                continue;
            if(x + f.width > right || y + f.height > kHeight)
                break;
            const uint16_t* g = f.data + (c - 32) * f.height;
            for(int i = 0; i < f.height; ++i)
                for(int j = 0; j < f.width; ++j)
                    Set(x + j, y + i, ((g[i] << j) & 0x8000) ? on : !on);
            x += f.width;
        }
        return x;
    }

    // Inverse text in a lit box with a 1 px margin all round; returns the x after the box.
    int InvText(int x, int y, const char* s, const Font& f)
    {
        Rect(x, y, x + Width(s, f) + 1, y + f.height, true);
        return Text(x + 1, y + 1, s, f, false) + 1;
    }

  private:
    uint8_t buf_[kWidth * kHeight / 8];
};

} // namespace pollen::ui
