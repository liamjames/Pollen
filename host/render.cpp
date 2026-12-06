// Pollen host render: WAV in -> Pollen (dsp/engine.h) -> WAV out.
//
//   render IN.wav OUT.wav [--preset NAME] [key=value ...] [--pcm24] [--no-align]
//   render --list
//
// IN: 48 kHz PCM (16, 24 or 32-bit) or 32-bit float, mono or stereo. Other rates: convert
// first (e.g. ffmpeg -i x.wav -ar 48000 x48.wav). OUT: 32-bit float (default) or 24-bit.
// By default the output is aligned with the input: the engine's Latency() is removed
// from the start, and the tail is flushed with silence, so in and out line up sample
// for sample for A/B. Prints the peaks and the gain-reduction figures.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "host/presets.h"

namespace
{
struct Wav
{
    int                rate = 48000;
    std::vector<float> l, r;
};

uint32_t U32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }
uint16_t U16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }

bool ReadWav(const char* path, Wav& w, std::string& err)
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

void Put16(std::vector<uint8_t>& o, uint32_t v) { o.push_back(uint8_t(v)), o.push_back(uint8_t(v >> 8)); }
void Put32(std::vector<uint8_t>& o, uint32_t v) { Put16(o, v & 0xFFFF), Put16(o, v >> 16); }

bool WriteWav(const char* path, const Wav& w, bool pcm24)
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

double Db(double x) { return 20.0 * std::log10(x + 1e-30); }

int Usage()
{
    std::fprintf(stderr,
                 "usage: render IN.wav OUT.wav [--preset NAME] [key=value ...] [--pcm24] [--no-align]\n"
                 "       render --list\n\nkeys:\n%s",
                 host::kKeyHelp);
    return 2;
}
} // namespace

int main(int argc, char** argv)
{
    if(argc == 2 && std::string(argv[1]) == "--list")
    {
        int                 n;
        const host::Preset* p = host::Presets(&n);
        for(int i = 0; i < n; ++i)
            std::printf("%-8s %s\n", p[i].name, p[i].about);
        return 0;
    }
    if(argc < 3)
        return Usage();
    pollen::EngineParams params = host::Base();
    std::string          preset = "(base)";
    bool                 pcm24 = false, align = true;
    for(int i = 3; i < argc; ++i)
    {
        const std::string a = argv[i];
        if(a == "--pcm24")
            pcm24 = true;
        else if(a == "--no-align")
            align = false;
        else if(a == "--preset" && i + 1 < argc)
        {
            const host::Preset* p = host::FindPreset(argv[++i]);
            if(!p)
                return std::fprintf(stderr, "unknown preset %s (render --list)\n", argv[i]), 2;
            params = p->make();
            preset = p->name;
        }
        else if(a.find('=') != std::string::npos)
        {
            if(!host::SetKey(params, a.substr(0, a.find('=')), a.substr(a.find('=') + 1)))
                return std::fprintf(stderr, "bad setting %s\n", a.c_str()), Usage();
        }
        else
            return Usage();
    }

    Wav         in;
    std::string err;
    if(!ReadWav(argv[1], in, err))
        return std::fprintf(stderr, "%s: %s\n", argv[1], err.c_str()), 1;
    if(in.rate != 48000)
        return std::fprintf(stderr, "%s: %d Hz; Pollen runs at 48 kHz (convert first)\n", argv[1], in.rate), 1;

    static pollen::Engine e;
    e.Init();
    e.Set(params);
    e.Snap();
    const size_t n     = in.l.size();
    const size_t lat   = align ? size_t(e.Latency()) : 0;
    const size_t total = n + lat;
    std::vector<float> il(total, 0.0f), ir(total, 0.0f), ol(total), orr(total);
    std::copy(in.l.begin(), in.l.end(), il.begin());
    std::copy(in.r.begin(), in.r.end(), ir.begin());

    double gr_sum[3] = {}, gr_max[3] = {}, lim_sum = 0, lim_max = 0, in_pk = 0, out_pk = 0;
    size_t blocks = 0;
    for(size_t i = 0; i < total; i += 48)
    {
        const int           k      = int(std::min<size_t>(48, total - i));
        const float*        src[2] = {&il[i], &ir[i]};
        float*              dst[2] = {&ol[i], &orr[i]};
        pollen::EngineMeters m;
        e.Process(src, dst, k, m);
        for(int b = 0; b < 3; ++b)
        {
            gr_sum[b] += m.band_gr_db[b];
            gr_max[b] = std::fmax(gr_max[b], m.band_gr_db[b]);
        }
        lim_sum += m.limiter_gr_db;
        lim_max = std::fmax(lim_max, m.limiter_gr_db);
        in_pk   = std::fmax(in_pk, std::fmax(m.in_peak[0], m.in_peak[1]));
        out_pk  = std::fmax(out_pk, std::fmax(m.out_peak[0], m.out_peak[1]));
        ++blocks;
    }

    Wav out;
    out.l.assign(ol.begin() + long(lat), ol.end());
    out.r.assign(orr.begin() + long(lat), orr.end());
    if(!WriteWav(argv[2], out, pcm24))
        return std::fprintf(stderr, "%s: can't write\n", argv[2]), 1;
    std::printf("%s -> %s  preset %s  latency %d samples%s\n", argv[1], argv[2], preset.c_str(), e.Latency(),
                align ? " (removed)" : "");
    std::printf("  peak in %.2f dBFS, out %.2f dBFS\n", Db(in_pk), Db(out_pk));
    std::printf("  band GR mean/max dB: low %.1f/%.1f  mid %.1f/%.1f  high %.1f/%.1f   limiter %.1f/%.1f\n",
                gr_sum[0] / blocks, gr_max[0], gr_sum[1] / blocks, gr_max[1], gr_sum[2] / blocks, gr_max[2],
                lim_sum / blocks, lim_max);
    return 0;
}
