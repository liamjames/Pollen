// WAV files for the host tools (render, match): 48 kHz PCM 16/24/32 or float 32 in, float 32
// or PCM 24 out, mono read as stereo.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace host
{
struct Wav
{
    int                rate = 48000;
    std::vector<float> l, r;
};

inline uint32_t U32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }
inline uint16_t U16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }

inline bool ReadWav(const char* path, Wav& w, std::string& err)
{
    FILE* f = std::fopen(path, "rb");
    if(!f)
        return err = "can't open", false;
    std::vector<uint8_t> d;
    uint8_t              buf[65536];
    size_t               got;
    while((got = std::fread(buf, 1, sizeof buf, f)) > 0)
        d.insert(d.end(), buf, buf + got);
    std::fclose(f);
    if(d.size() < 12 || std::string(d.begin(), d.begin() + 4) != "RIFF" || std::string(d.begin() + 8, d.begin() + 12) != "WAVE")
        return err = "not a RIFF/WAVE file", false;
    int fmt = 0, ch = 0, bits = 0;
    for(size_t at = 12; at + 8 <= d.size();)
    {
        const std::string id(d.begin() + at, d.begin() + at + 4);
        const uint32_t    len = U32(&d[at + 4]);
        const size_t      body = at + 8;
        if(body + len > d.size() && id != "data")
            return err = "truncated chunk " + id, false;
        if(id == "fmt ")
        {
            fmt    = U16(&d[body]);
            ch     = U16(&d[body + 2]);
            w.rate = int(U32(&d[body + 4]));
            bits   = U16(&d[body + 14]);
            if(fmt == 0xFFFE && len >= 26) // WAVE_FORMAT_EXTENSIBLE: the subformat's first two bytes
                fmt = U16(&d[body + 24]);
        }
        else if(id == "data")
        {
            if(!ch || (ch != 1 && ch != 2))
                return err = "need mono or stereo (fmt before data)", false;
            const bool ok = (fmt == 1 && (bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && bits == 32);
            if(!ok)
                return err = "unsupported sample format (PCM 16/24/32 or float 32)", false;
            const size_t bytes = std::min<size_t>(len, d.size() - body), step = size_t(bits / 8) * ch;
            const size_t n     = bytes / step;
            w.l.resize(n);
            w.r.resize(n);
            for(size_t i = 0; i < n; ++i)
                for(int c = 0; c < ch; ++c)
                {
                    const uint8_t* p = &d[body + i * step + size_t(c) * (bits / 8)];
                    float          v;
                    if(fmt == 3)
                    {
                        const uint32_t u = U32(p);
                        std::memcpy(&v, &u, 4);
                    }
                    else if(bits == 16)
                        v = float(int16_t(U16(p))) / 32768.0f;
                    else if(bits == 24)
                        v = float(int32_t((uint32_t(p[0]) << 8) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 24)) >> 8)
                            / 8388608.0f;
                    else
                        v = float(double(int32_t(U32(p))) / 2147483648.0);
                    (c == 0 ? w.l : w.r)[i] = v;
                }
            if(ch == 1)
                w.r = w.l;
            return true;
        }
        at = body + len + (len & 1);
    }
    return err = "no data chunk", false;
}

inline void Put16(std::vector<uint8_t>& o, uint32_t v) { o.push_back(uint8_t(v)), o.push_back(uint8_t(v >> 8)); }
inline void Put32(std::vector<uint8_t>& o, uint32_t v) { Put16(o, v & 0xFFFF), Put16(o, v >> 16); }

inline bool WriteWav(const char* path, const Wav& w, bool pcm24)
{
    const uint32_t n = uint32_t(w.l.size()), bps = pcm24 ? 3 : 4, data = n * 2 * bps;
    std::vector<uint8_t> o;
    o.insert(o.end(), {'R', 'I', 'F', 'F'});
    Put32(o, 36 + data);
    o.insert(o.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    Put32(o, 16);
    Put16(o, pcm24 ? 1 : 3);
    Put16(o, 2);
    Put32(o, uint32_t(w.rate));
    Put32(o, uint32_t(w.rate) * 2 * bps);
    Put16(o, uint16_t(2 * bps));
    Put16(o, uint16_t(8 * bps));
    o.insert(o.end(), {'d', 'a', 't', 'a'});
    Put32(o, data);
    for(uint32_t i = 0; i < n; ++i)
        for(int c = 0; c < 2; ++c)
        {
            const float v = (c == 0 ? w.l : w.r)[i];
            if(pcm24)
            {
                const double  s = std::fmax(-1.0, std::fmin(1.0, double(v))) * 8388607.0;
                const int32_t q = int32_t(std::lround(s));
                o.push_back(uint8_t(q)), o.push_back(uint8_t(q >> 8)), o.push_back(uint8_t(q >> 16));
            }
            else
            {
                uint32_t u;
                std::memcpy(&u, &v, 4);
                Put32(o, u);
            }
        }
    FILE* f = std::fopen(path, "wb");
    if(!f)
        return false;
    const bool ok = std::fwrite(o.data(), 1, o.size(), f) == o.size();
    return std::fclose(f) == 0 && ok;
}
} // namespace host
