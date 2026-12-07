// Pollen host: a minimal PNG writer (8-bit RGB, stored deflate blocks: no zlib needed).
// Host only.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "core/settings.h" // Crc32

namespace host
{
struct Image
{
    int                  w = 0, h = 0;
    std::vector<uint8_t> rgb;
    Image(int width, int height, uint8_t r = 0, uint8_t g = 0, uint8_t b = 0) : w(width), h(height)
    {
        rgb.resize(size_t(w) * size_t(h) * 3);
        for(size_t i = 0; i < rgb.size(); i += 3)
            rgb[i] = r, rgb[i + 1] = g, rgb[i + 2] = b;
    }
    void Put(int x, int y, const uint8_t c[3])
    {
        if(x < 0 || y < 0 || x >= w || y >= h)
            return;
        uint8_t* p = &rgb[(size_t(y) * size_t(w) + size_t(x)) * 3];
        p[0] = c[0], p[1] = c[1], p[2] = c[2];
    }
    void Fill(int x0, int y0, int x1, int y1, const uint8_t c[3])
    {
        for(int y = y0; y <= y1; ++y)
            for(int x = x0; x <= x1; ++x)
                Put(x, y, c);
    }
};

inline bool WritePng(const char* path, const Image& img)
{
    std::vector<uint8_t> raw;
    for(int y = 0; y < img.h; ++y)
    {
        raw.push_back(0); // no filter
        raw.insert(raw.end(), img.rgb.begin() + std::ptrdiff_t(y) * img.w * 3,
                   img.rgb.begin() + std::ptrdiff_t(y + 1) * img.w * 3);
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    for(size_t at = 0; at < raw.size() || at == 0;)
    {
        const size_t n    = std::min<size_t>(65535, raw.size() - at);
        const bool   last = at + n >= raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(uint8_t(n)), z.push_back(uint8_t(n >> 8));
        z.push_back(uint8_t(~n)), z.push_back(uint8_t(~n >> 8));
        z.insert(z.end(), raw.begin() + std::ptrdiff_t(at), raw.begin() + std::ptrdiff_t(at + n));
        at += n;
        if(last)
            break;
    }
    uint32_t a = 1, b = 0;
    for(uint8_t v : raw)
        a = (a + v) % 65521, b = (b + a) % 65521;
    const uint32_t adler = (b << 16) | a;
    for(int s = 24; s >= 0; s -= 8)
        z.push_back(uint8_t(adler >> s));

    FILE* f = std::fopen(path, "wb");
    if(!f)
        return false;
    auto chunk = [f](const char* type, const std::vector<uint8_t>& d) {
        std::vector<uint8_t> buf(type, type + 4);
        buf.insert(buf.end(), d.begin(), d.end());
        const uint32_t n = uint32_t(d.size()), crc = pollen::core::Crc32(buf.data(), int(buf.size()));
        const uint8_t  len[4] = {uint8_t(n >> 24), uint8_t(n >> 16), uint8_t(n >> 8), uint8_t(n)};
        const uint8_t  c[4]   = {uint8_t(crc >> 24), uint8_t(crc >> 16), uint8_t(crc >> 8), uint8_t(crc)};
        std::fwrite(len, 1, 4, f);
        std::fwrite(buf.data(), 1, buf.size(), f);
        std::fwrite(c, 1, 4, f);
    };
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::fwrite(sig, 1, 8, f);
    std::vector<uint8_t> ihdr = {uint8_t(img.w >> 24), uint8_t(img.w >> 16), uint8_t(img.w >> 8), uint8_t(img.w),
                                 uint8_t(img.h >> 24), uint8_t(img.h >> 16), uint8_t(img.h >> 8), uint8_t(img.h),
                                 8,                    2,                    0,                   0,
                                 0};
    chunk("IHDR", ihdr);
    chunk("IDAT", z);
    chunk("IEND", {});
    return std::fclose(f) == 0;
}
} // namespace host
