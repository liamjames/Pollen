// Pollen host: the rolling targets (core/match.h) on real recordings. Host only.
//
//   match measure A.wav [B.wav ...] [--from S] [--len S]
//       What a reference record would hold for each file: loudness, peak to loudness ratio
//       (PLR), side/mid, the slow and fast loudness spreads, and how far each figure wanders
//       when it is taken over a rolling 8 s (as Pollen's rolling targets are).
//   match drill REF.wav IN.wav [--preset NAME] [key=value ...] [--from S] [--rounds N]
//       MATCH.md's drill, offline: REF is the preset's reference (taken over 30 s), IN runs
//       through the engine; each round measures the last 8 s like the module, works out the
//       IN, tone (TILT, LOW, MID, HIGH) and LIMIT targets, turns the knobs to them, and
//       measures again. Prints how close each round gets, and the settings for `render`.
//   match comp IN.wav [--preset NAME] [key=value ...] [--from S]
//       COMP's drive from 0 to 24 dB against the loudness spreads (the COMP target's candidates).
//
// 48 kHz WAV (convert first: ffmpeg -i x.flac -ar 48000 -c:a pcm_f32le x.wav).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "core/match.h"
#include "dsp/analysis/spectrum.h"
#include "host/presets.h"
#include "host/wav.h"

namespace
{
namespace m = pollen::core::match;
constexpr int    kCols    = pollen::core::ScopeData::kColumns;
constexpr double kFs      = 48000.0;
constexpr double kPreroll = 3.0; // seconds run before a measurement, for the chain to settle

struct Clip
{
    std::vector<float> l, r;
    size_t             size() const { return l.size(); }
};

Clip Cut(const host::Wav& w, double from_s, double len_s)
{
    const size_t a = std::min(w.l.size(), size_t(std::max(0.0, from_s) * kFs));
    const size_t b = std::min(w.l.size(), a + size_t(len_s * kFs));
    Clip         c;
    c.l.assign(w.l.begin() + long(a), w.l.begin() + long(b));
    c.r.assign(w.r.begin() + long(a), w.r.begin() + long(b));
    return c;
}

double Db10(double p) { return 10.0 * std::log10(p + 1e-30); }

// Mean square of the mono power, 0.5 (l^2 + r^2), over [a, b).
double Power(const Clip& c, size_t a, size_t b)
{
    double s = 0.0;
    for(size_t i = a; i < b; ++i)
        s += 0.5 * (double(c.l[i]) * c.l[i] + double(c.r[i]) * c.r[i]);
    return b > a ? s / double(b - a) : 0.0;
}

// Loudness windows of `win_s` every `hop_s`; windows more than 20 dB under the mean are
// left out (breaks and fades aren't the programme's range).
std::vector<double> Levels(const Clip& c, size_t a, size_t b, double win_s, double hop_s)
{
    std::vector<double> v;
    const size_t        w = size_t(win_s * kFs), h = size_t(hop_s * kFs);
    for(size_t i = a; i + w <= b; i += h)
        v.push_back(Db10(Power(c, i, i + w)));
    const double mean = Db10(Power(c, a, b));
    v.erase(std::remove_if(v.begin(), v.end(), [&](double x) { return x < mean - 20.0; }), v.end());
    return v;
}

double Pct(std::vector<double> v, double p)
{
    if(v.empty())
        return 0.0;
    std::sort(v.begin(), v.end());
    return v[size_t(std::lround(p * double(v.size() - 1)))];
}

double Std(const std::vector<double>& v)
{
    if(v.size() < 2)
        return 0.0;
    double m0 = 0.0, s = 0.0;
    for(double x : v)
        m0 += x;
    m0 /= double(v.size());
    for(double x : v)
        s += (x - m0) * (x - m0);
    return std::sqrt(s / double(v.size()));
}

struct Measure
{
    float  spec[kCols] = {}; // the analyser's columns, mean power over the span (dB)
    double loud = 0, peak = 0, plr = 0, side_mid = 0;
    double s400 = 0; // spread (sd) of 400 ms levels: the slow loudness range
    double s50  = 0; // spread of 50 ms levels: the fast one (MATCH.md: not monotonic in COMP)
    double lra3 = 0; // p95 - p10 of 3 s levels (only meaningful over 30 s and more)
};

Measure Measure_(const Clip& c, size_t a, size_t b)
{
    Measure x;
    double  pk = 0.0, side = 0.0, mid = 0.0;
    for(size_t i = a; i < b; ++i)
    {
        pk = std::max({pk, std::fabs(double(c.l[i])), std::fabs(double(c.r[i]))});
        const double s = 0.5 * (double(c.l[i]) - c.r[i]), md = 0.5 * (double(c.l[i]) + c.r[i]);
        side += s * s;
        mid += md * md;
    }
    x.loud     = Db10(Power(c, a, b));
    x.peak     = 20.0 * std::log10(pk + 1e-30);
    x.plr      = x.peak - x.loud;
    x.side_mid = mid > 0.0 ? side / mid : 0.0;
    x.s400     = Std(Levels(c, a, b, 0.4, 0.1));
    x.s50      = Std(Levels(c, a, b, 0.05, 0.05));
    const auto l3 = Levels(c, a, b, 3.0, 1.0);
    x.lra3     = Pct(l3, 0.95) - Pct(l3, 0.10);

    static pollen::dsp::Spectrum<> sp;
    sp.Init(float(kFs));
    std::vector<float> mono(b - a);
    for(size_t i = a; i < b; ++i)
        mono[i - a] = 0.5f * (c.l[i] + c.r[i]);
    double acc[kCols] = {};
    int    frames     = 0;
    for(size_t i = 0; i < mono.size(); i += 512)
        if(sp.Push(&mono[i], int(std::min<size_t>(512, mono.size() - i))))
        {
            for(int k = 0; k < kCols; ++k)
                acc[k] += std::pow(10.0, double(sp.Raw()[k]) / 10.0);
            ++frames;
        }
    for(int k = 0; k < kCols; ++k)
        x.spec[k] = float(Db10(acc[k] / std::max(frames, 1)));
    return x;
}

Measure MeasureAll(const Clip& c) { return Measure_(c, 0, c.size()); }

// The engine over a clip; output aligned with the input (latency removed).
Clip Run(const pollen::EngineParams& p, const Clip& in)
{
    static pollen::Engine e;
    e.Init();
    e.Set(p);
    e.Snap();
    const size_t       lat = size_t(e.Latency()), total = in.size() + lat;
    std::vector<float> il(total, 0.0f), ir(total, 0.0f), ol(total), orr(total);
    std::copy(in.l.begin(), in.l.end(), il.begin());
    std::copy(in.r.begin(), in.r.end(), ir.begin());
    for(size_t i = 0; i < total; i += 48)
    {
        const int            k      = int(std::min<size_t>(48, total - i));
        const float*         src[2] = {&il[i], &ir[i]};
        float*               dst[2] = {&ol[i], &orr[i]};
        pollen::EngineMeters mt;
        e.Process(src, dst, k, mt);
    }
    Clip o;
    o.l.assign(ol.begin() + long(lat), ol.end());
    o.r.assign(orr.begin() + long(lat), orr.end());
    return o;
}

void Windows(const Clip& c, size_t a, size_t b, m::LimiterWindows& w)
{
    w.Clear();
    for(size_t i = a; i + 240 <= b; i += 240)
    {
        float pk = 0.0f, pw = 0.0f;
        for(size_t j = i; j < i + 240; ++j)
        {
            pk = std::max({pk, std::fabs(c.l[j]), std::fabs(c.r[j])});
            pw += 0.5f * (c.l[j] * c.l[j] + c.r[j] * c.r[j]);
        }
        w.Push(pk, pw / 240.0f);
    }
}

// The reference's shape against the live one, levels matched over 100 Hz-5 kHz (NORMALISE).
// Columns at the floor in either, and under 30 Hz, don't count.
double ToneDiff(const Measure& ref, const Measure& live, float* diff, bool* valid)
{
    double off = 0.0;
    int    n   = 0;
    for(int c = 0; c < kCols; ++c)
        if(pollen::core::InNormBand(c))
            off += double(live.spec[c] - ref.spec[c]), ++n;
    off /= n;
    double s = 0.0;
    int    k = 0;
    for(int c = 0; c < kCols; ++c)
    {
        diff[c]  = float(double(ref.spec[c]) + off - double(live.spec[c]));
        valid[c] = live.spec[c] > -100.0f && ref.spec[c] > -100.0f && pollen::core::ScopeColumnHz(c) >= 30.0;
        if(valid[c] && pollen::core::ScopeColumnHz(c) <= 16000.0)
            s += double(diff[c]) * diff[c], ++k;
    }
    return std::sqrt(s / std::max(k, 1));
}

bool Options(int argc, char** argv, int from, pollen::EngineParams& p, std::string& preset, double& at, int& rounds,
             std::vector<std::string>& files)
{
    for(int i = from; i < argc; ++i)
    {
        const std::string a = argv[i];
        if(a == "--preset" && i + 1 < argc)
        {
            const host::Preset* pr = host::FindPreset(argv[++i]);
            if(!pr)
                return std::fprintf(stderr, "unknown preset %s\n", argv[i]), false;
            p      = pr->make();
            preset = pr->name;
        }
        else if(a == "--from" && i + 1 < argc)
            at = std::atof(argv[++i]);
        else if(a == "--rounds" && i + 1 < argc)
            rounds = std::atoi(argv[++i]);
        else if(a.find('=') != std::string::npos)
        {
            if(!host::SetKey(p, a.substr(0, a.find('=')), a.substr(a.find('=') + 1)))
                return std::fprintf(stderr, "bad setting %s\n", a.c_str()), false;
        }
        else
            files.push_back(a);
    }
    return true;
}

bool Load(const std::string& path, host::Wav& w)
{
    std::string err;
    if(!host::ReadWav(path.c_str(), w, err))
        return std::fprintf(stderr, "%s: %s\n", path.c_str(), err.c_str()), false;
    if(w.rate != 48000)
        return std::fprintf(stderr, "%s: %d Hz, need 48 kHz\n", path.c_str(), w.rate), false;
    return true;
}

// Where to start when --from isn't given: 40% of the way in (past most intros).
double Start(const host::Wav& w, double at) { return at >= 0.0 ? at : 0.4 * double(w.l.size()) / kFs; }

int CmdMeasure(const std::vector<std::string>& files, double at)
{
    std::printf("%-44s %6s %6s %6s %5s | %5s %5s %5s | rolling 8 s, p10-p90: %-11s %-11s %-11s %-9s\n", "file",
                "LOUD", "PEAK", "PLR", "S/M", "S400", "S50", "LRA3", "PLR", "S400", "TILT*", "LOUD");
    for(const auto& f : files)
    {
        host::Wav w;
        if(!Load(f, w))
            return 1;
        const Clip    c = Cut(w, Start(w, at), 30.0);
        const Measure x = MeasureAll(c);
        // The figures over a rolling 8 s through the whole track (hop 2 s, loud parts only).
        const Clip          all = Cut(w, 0.0, 1e9);
        std::vector<double> plr, s400, tilt, loud;
        const double        whole = Db10(Power(all, 0, all.size()));
        for(size_t i = 0; i + size_t(8 * kFs) <= all.size(); i += size_t(2 * kFs))
        {
            const Measure r = Measure_(all, i, i + size_t(8 * kFs));
            if(r.loud < whole - 6.0)
                continue;
            plr.push_back(r.plr);
            s400.push_back(r.s400);
            loud.push_back(r.loud);
            // TILT* : the slope (dB/octave) of the spectrum over 200 Hz-5 kHz, a quick tone figure
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            int    n  = 0;
            for(int k = 0; k < kCols; ++k)
            {
                const double hz = pollen::core::ScopeColumnHz(k);
                if(hz < 200 || hz > 5000)
                    continue;
                const double xo = std::log2(hz / 1000.0), y = r.spec[k];
                sx += xo, sy += y, sxx += xo * xo, sxy += xo * y, ++n;
            }
            tilt.push_back((n * sxy - sx * sy) / (n * sxx - sx * sx));
        }
        std::string name = f.substr(f.find_last_of('/') + 1);
        if(name.size() > 44)
            name.resize(44);
        auto rng = [](const std::vector<double>& v) {
            static char b[4][32];
            static int  k = 0;
            k             = (k + 1) & 3;
            std::snprintf(b[k], 32, "%5.1f-%5.1f", Pct(v, 0.1), Pct(v, 0.9));
            return b[k];
        };
        std::printf("%-44s %6.1f %6.1f %6.1f %5.2f | %5.2f %5.2f %5.1f | %s %s %s %s\n", name.c_str(), x.loud, x.peak,
                    x.plr, x.side_mid, x.s400, x.s50, x.lra3, rng(plr), rng(s400), rng(tilt), rng(loud));
    }
    return 0;
}

int CmdDrill(const std::string& ref_path, const std::string& in_path, pollen::EngineParams p, const std::string& preset,
             double at, int rounds)
{
    host::Wav rw, iw;
    if(!Load(ref_path, rw) || !Load(in_path, iw))
        return 1;
    const Measure ref = MeasureAll(Cut(rw, Start(rw, 0.4 * double(rw.l.size()) / kFs), 30.0));
    const double  t0  = Start(iw, at);
    // Pollen's live figures: the last 8 s; the check: 30 s from the same place.
    const Clip   live_in = Cut(iw, t0 - kPreroll, kPreroll + 8.0);
    const Clip   long_in = Cut(iw, t0 - kPreroll, kPreroll + 30.0);
    const size_t a       = size_t(kPreroll * kFs);

    std::printf("reference %s: loud %.1f PLR %.1f S/M %.2f S400 %.2f\n", ref_path.c_str(), ref.loud, ref.plr,
                ref.side_mid, ref.s400);
    // IN (mini L): the input's level, before the chain, to the presets' -18 dBFS.
    const Measure pre = Measure_(live_in, a, live_in.size());
    p.trim_db         = std::clamp(m::InputGainTarget(float(pre.loud)), -24.0f, 24.0f);
    std::printf("input %s (%s): loud %.1f dBFS -> IN %+.1f dB\n", in_path.c_str(), preset.c_str(), pre.loud,
                double(p.trim_db));
    float diff[kCols];
    bool  valid[kCols];
    for(int round = 0; round <= rounds; ++round)
    {
        const Clip    out = Run(p, live_in);
        const Measure x   = Measure_(out, a, out.size());
        const double  tone_err = ToneDiff(ref, x, diff, valid);
        const Clip    lo  = Run(p, long_in);
        const Measure xl  = Measure_(lo, a, lo.size());
        float         dl[kCols];
        bool          vl[kCols];
        const double  tone_err_long = ToneDiff(ref, xl, dl, vl);
        std::printf("  round %d: tone residual %.2f dB (30 s: %.2f)  PLR %.1f vs %.1f (30 s: %.1f)  S400 %.2f vs %.2f  "
                    "S/M %.2f vs %.2f -> WIDTH %.0f%%\n",
                    round, tone_err, tone_err_long, x.plr, ref.plr, xl.plr, x.s400, ref.s400, x.side_mid,
                    ref.side_mid, 100.0 * double(m::WidthTarget(float(ref.side_mid), float(x.side_mid))));
        std::printf("           still to go (reference minus live, dB) at 31 63 125 250 500 1k 2k 4k 8k 16k Hz:");
        for(double hz = 31.25; hz < 17000.0; hz *= 2.0)
            std::printf(" %+.0f", double(diff[pollen::dsp::spectrum::HzColumn(hz)]));
        std::printf("\n");
        if(round == rounds)
            break;
        // TONE: the four controls' targets from the difference.
        const m::ToneBands bands{p.eq.low_hz, p.eq.bell_hz, p.eq.bell_q, p.eq.high_hz};
        const m::ToneGains now{p.eq.tilt_db, p.eq.low_db, p.eq.bell_db, p.eq.high_db};
        const m::ToneGains g = m::FitTone(diff, valid, bands, now, 12.0);
        // LIMIT: the drive for the reference's crest, from the limiter's input now.
        pollen::EngineParams pin = p;
        pin.limiter_bypass       = true;
        const Clip        lim_in = Run(pin, live_in);
        m::LimiterWindows w;
        Windows(lim_in, a, lim_in.size(), w);
        const m::DriveTarget d = m::SolveLimitDrive(w, float(ref.plr), float(x.plr), p.limiter.drive_db,
                                                    p.limiter.ceiling_db, p.limiter.release_ms);
        std::printf("           targets: TILT %+.1f LOW %+.1f MID %+.1f HIGH %+.1f  LIMIT %.1f dB%s\n", g.tilt, g.low,
                    g.mid, g.high, double(d.drive), d.reachable ? "" : " (past the floor)");
        p.eq.tilt_db       = float(g.tilt);
        p.eq.low_db        = float(g.low);
        p.eq.bell_db       = float(g.mid);
        p.eq.high_db       = float(g.high);
        p.limiter.drive_db = d.drive;
    }
    std::printf("render: trim=%.1f eq.tilt_db=%.1f eq.low_db=%.1f eq.bell_db=%.1f eq.high_db=%.1f limit.drive=%.1f\n",
                double(p.trim_db), double(p.eq.tilt_db), double(p.eq.low_db), double(p.eq.bell_db),
                double(p.eq.high_db), double(p.limiter.drive_db));
    return 0;
}

int CmdComp(const std::string& in_path, pollen::EngineParams p, double at)
{
    host::Wav iw;
    if(!Load(in_path, iw))
        return 1;
    const Clip   in = Cut(iw, Start(iw, at) - kPreroll, kPreroll + 8.0);
    const size_t a  = size_t(kPreroll * kFs);
    std::printf("%s\n  COMP  S400  S50   PLR   (limiter off)\n", in_path.c_str());
    p.limiter_bypass = true;
    for(float drive = 0.0f; drive <= 24.0f; drive += 4.0f)
    {
        p.comp.drive_db   = drive;
        const Measure x   = Measure_(Run(p, in), a, in.size());
        std::printf("  %4.0f  %5.2f %5.2f %5.1f\n", double(drive), x.s400, x.s50, x.plr);
    }
    return 0;
}

int Usage()
{
    std::fprintf(stderr, "usage: match measure A.wav [B.wav ...] [--from S]\n"
                         "       match drill REF.wav IN.wav [--preset NAME] [key=value ...] [--from S] [--rounds N]\n"
                         "       match comp IN.wav [--preset NAME] [key=value ...] [--from S]\n");
    return 2;
}
} // namespace

int main(int argc, char** argv)
{
    if(argc < 3)
        return Usage();
    const std::string        cmd = argv[1];
    pollen::EngineParams     p   = host::Base();
    std::string              preset = "(base)";
    double                   at     = -1.0;
    int                      rounds = 3;
    std::vector<std::string> files;
    if(!Options(argc, argv, 2, p, preset, at, rounds, files))
        return 2;
    if(cmd == "measure" && !files.empty())
        return CmdMeasure(files, at);
    if(cmd == "drill" && files.size() == 2)
        return CmdDrill(files[0], files[1], p, preset, at, rounds);
    if(cmd == "comp" && files.size() == 1)
        return CmdComp(files[0], p, at);
    return Usage();
}
