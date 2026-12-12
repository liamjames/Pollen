// Pollen host render: WAV in -> Pollen (dsp/engine.h) -> WAV out.
//
//   render IN.wav OUT.wav [--preset NAME] [key=value ...] [--pcm24] [--no-align]
//          [--bpm 120] [--trig 2.0,4.5] [--hold 2.0:3.1,...] [--chance 50] [--type ROLL]
//          [--var 50] [--grid 1/16] [--length 1/4] [--quant grid] [--decay 0] [--pitch 0]
//          [--filter lp] [--famt 50] [--crush 0] [--mix insert] [--smooth 2] [--random 0]
//   render --list
//
// The glitch (M6, dsp/glitch/glitch.h) runs before the chain when any of its options is
// given, on a steady clock at --bpm from the file's first sample (beat 1 there): --trig
// presses FREEZE in ONE SHOT (LENGTH long), --hold holds it in MOMENT from:to (seconds),
// --chance rolls on each LENGTH line. GRID and LENGTH take 1/64 .. 1/1 with T (triplet)
// or D (dotted), or BAR, 2BAR, 4BAR; percentages are 0-100.
//
// IN: 48 kHz PCM (16, 24 or 32-bit) or 32-bit float, mono or stereo. Other rates: convert
// first (e.g. ffmpeg -i x.wav -ar 48000 x48.wav). OUT: 32-bit float (default) or 24-bit.
// By default the output is aligned with the input: the engine's Latency() is removed
// from the start, and the tail is flushed with silence, so in and out line up sample
// for sample for A/B. Prints the peaks and the gain-reduction figures.
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include "dsp/glitch/glitch.h"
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

// A note length in beats: 1/16 = 0.25, 1/8T, 1/4D, BAR (4 beats), 2BAR, 4BAR.
bool NoteBeats(std::string v, double& beats)
{
    for(char& c : v)
        c = char(std::toupper(static_cast<unsigned char>(c)));
    if(v == "BAR" || v == "1BAR")
        return beats = 4.0, true;
    if(v == "2BAR")
        return beats = 8.0, true;
    if(v == "4BAR")
        return beats = 16.0, true;
    double mul = 1.0;
    if(!v.empty() && v.back() == 'T')
        mul = 2.0 / 3.0, v.pop_back();
    else if(!v.empty() && v.back() == 'D')
        mul = 1.5, v.pop_back();
    const size_t sl = v.find('/');
    if(sl == std::string::npos)
        return false;
    const double num = std::atof(v.substr(0, sl).c_str()), den = std::atof(v.substr(sl + 1).c_str());
    if(num <= 0 || den <= 0)
        return false;
    beats = 4.0 * num / den * mul;
    return true;
}

std::vector<double> Times(const std::string& v)
{
    std::vector<double> t;
    size_t              at = 0;
    while(at < v.size())
    {
        size_t e = v.find(',', at);
        if(e == std::string::npos)
            e = v.size();
        t.push_back(std::atof(v.substr(at, e - at).c_str()));
        at = e + 1;
    }
    return t;
}

struct GlitchRun
{
    bool                                 on  = false;
    double                               bpm = 120.0;
    std::vector<double>                  trig;
    std::vector<std::pair<double, double>> hold;
    pollen::dsp::glitch::GlitchSettings  s;
};

// One option of the glitch's; false if it isn't one.
bool GlitchOption(GlitchRun& g, const std::string& a, const std::string& v, bool& bad)
{
    using namespace pollen::dsp::glitch;
    const auto pct = [&](float& out) { out = float(std::atof(v.c_str()) / 100.0); };
    std::string up = v;
    for(char& c : up)
        c = char(std::toupper(static_cast<unsigned char>(c)));
    bad = false;
    if(a == "--bpm")
        g.bpm = std::atof(v.c_str());
    else if(a == "--trig")
        g.trig = Times(v), g.s.schedule.trigger = Trigger::kOneShot;
    else if(a == "--hold")
    {
        size_t at = 0;
        while(at < v.size())
        {
            size_t e = v.find(',', at);
            if(e == std::string::npos)
                e = v.size();
            const std::string pr = v.substr(at, e - at);
            const size_t      c  = pr.find(':');
            if(c == std::string::npos)
                return bad = true, true;
            g.hold.push_back({std::atof(pr.substr(0, c).c_str()), std::atof(pr.substr(c + 1).c_str())});
            at = e + 1;
        }
        g.s.schedule.trigger = Trigger::kMoment;
    }
    else if(a == "--chance")
        pct(g.s.schedule.chance);
    else if(a == "--type")
    {
        bad = true;
        for(int i = 0; i < kNumTypes; ++i)
            if(up == kTypeNames[i])
                g.s.type = static_cast<Type>(i), bad = false;
    }
    else if(a == "--var")
        pct(g.s.variation);
    else if(a == "--random")
        pct(g.s.random);
    else if(a == "--grid")
        bad = !NoteBeats(v, g.s.schedule.grid_beats);
    else if(a == "--length")
        bad = !NoteBeats(v, g.s.schedule.length_beats);
    else if(a == "--quant")
    {
        if(up == "OFF")
            g.s.schedule.quantise = Quantise::kOff;
        else if(up == "GRID")
            g.s.schedule.quantise = Quantise::kGrid;
        else if(up == "BEAT")
            g.s.schedule.quantise = Quantise::kBeat;
        else if(up == "BAR")
            g.s.schedule.quantise = Quantise::kBar;
        else
            bad = true;
    }
    else if(a == "--decay")
        pct(g.s.decay);
    else if(a == "--pitch")
        g.s.pitch_st = float(std::atof(v.c_str()));
    else if(a == "--filter")
        g.s.filter = up == "LP" ? Filter::kLp : up == "HP" ? Filter::kHp : Filter::kOff;
    else if(a == "--famt")
        pct(g.s.filter_amt);
    else if(a == "--crush")
        pct(g.s.crush);
    else if(a == "--mix")
        g.s.mix = up == "MIX" ? MixMode::kMix : up == "GATE" ? MixMode::kGate : MixMode::kInsert;
    else if(a == "--smooth")
        g.s.smooth_ms = float(std::atof(v.c_str()));
    else
        return false;
    g.on = true;
    return true;
}

// The glitch over the whole file, in place, on a steady clock.
uint32_t RunGlitch(GlitchRun& g, std::vector<float>& l, std::vector<float>& r)
{
    using namespace pollen::dsp::glitch;
    static std::vector<float> ring(2u << 21);
    static Glitch             gl;
    gl.Init(48000.0f, ring.data(), 1u << 21, 2026u);
    gl.Set(g.s);
    const double spb = 60.0 * 48000.0 / g.bpm;
    const auto   at  = [](double s) { return long(std::lround(s * 48000.0)); };
    for(size_t b = 0; b + 48 <= l.size(); b += 48)
    {
        GridIn grid;
        grid.beat = double(b) / spb;
        grid.spb  = spb;
        GateIn gate;
        const long lo = long(b), hi = long(b) + 48;
        for(double t : g.trig)
            if(at(t) >= lo && at(t) < hi)
                gate.press = int(at(t) - lo);
        for(const auto& h : g.hold)
        {
            if(at(h.first) >= lo && at(h.first) < hi)
                gate.press = int(at(h.first) - lo);
            if(at(h.second) >= lo && at(h.second) < hi)
                gate.release = int(at(h.second) - lo);
        }
        gl.Process(&l[b], &r[b], 48, grid, gate);
    }
    return gl.Schedule().Starts();
}

int Usage()
{
    std::fprintf(stderr,
                 "usage: render IN.wav OUT.wav [--preset NAME] [key=value ...] [--pcm24] [--no-align]\n"
                 "              [glitch: --bpm --trig --hold --chance --type --var --grid --length --quant\n"
                 "               --decay --pitch --filter --famt --crush --mix --smooth --random]\n"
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
    GlitchRun            glitch;
    for(int i = 3; i < argc; ++i)
    {
        const std::string a = argv[i];
        bool              bad = false;
        if(i + 1 < argc && GlitchOption(glitch, a, argv[i + 1], bad))
        {
            if(bad)
                return std::fprintf(stderr, "bad value for %s: %s\n", a.c_str(), argv[i + 1]), Usage();
            ++i;
        }
        else if(a == "--pcm24")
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
    uint32_t glitches = 0;
    if(glitch.on)
        glitches = RunGlitch(glitch, il, ir);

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
    if(glitch.on)
        std::printf("  glitch %s, %u glitches at %.1f BPM\n", pollen::dsp::glitch::kTypeNames[int(glitch.s.type)],
                    glitches, glitch.bpm);
    std::printf("  peak in %.2f dBFS, out %.2f dBFS\n", Db(in_pk), Db(out_pk));
    std::printf("  band GR mean/max dB: low %.1f/%.1f  mid %.1f/%.1f  high %.1f/%.1f   limiter %.1f/%.1f\n",
                gr_sum[0] / blocks, gr_max[0], gr_sum[1] / blocks, gr_max[1], gr_sum[2] / blocks, gr_max[2],
                lim_sum / blocks, lim_max);
    return 0;
}
