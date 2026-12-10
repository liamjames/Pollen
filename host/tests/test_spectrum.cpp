// The spectrum scope's analyser: the FFT, the columns, levels, the join between the two
// FFTs, ballistics. ROADMAP M4's done-when checks.
#include <cmath>
#include <complex>
#include <vector>
#include "dsp/analysis/fft.h"
#include <cstring>
#include "core/scope.h"
#include "dsp/analysis/spectrum.h"
#include "measure.h"
#include "test.h"

using namespace pollen;
using namespace pollen::dsp;

namespace
{
std::vector<float> White(int n, unsigned seed)
{
    std::vector<float> x(static_cast<size_t>(n));
    unsigned           s = seed;
    for(float& v : x)
    {
        s = s * 1664525u + 1013904223u;
        v = float(double(s >> 8) / double(1u << 24) * 2.0 - 1.0);
    }
    return x;
}

// Pink noise of RMS rms: Paul Kellet's filter (within 0.05 dB of -3 dB/oct above 9 Hz).
std::vector<float> Pink(int n, double rms, unsigned seed)
{
    const std::vector<float> w = White(n + 48000, seed);
    std::vector<double>      y(w.size());
    double                   b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    for(size_t i = 0; i < w.size(); ++i)
    {
        const double x = w[i];
        b0             = 0.99886 * b0 + x * 0.0555179;
        b1             = 0.99332 * b1 + x * 0.0750759;
        b2             = 0.96900 * b2 + x * 0.1538520;
        b3             = 0.86650 * b3 + x * 0.3104856;
        b4             = 0.55000 * b4 + x * 0.5329522;
        b5             = -0.7616 * b5 - x * 0.0168980;
        y[i]           = b0 + b1 + b2 + b3 + b4 + b5 + b6 + x * 0.5362;
        b6             = x * 0.115926;
    }
    y.erase(y.begin(), y.begin() + 48000); // settled
    double p = 0;
    for(double v : y)
        p += v * v;
    const double g = rms / std::sqrt(p / double(y.size()));
    std::vector<float> out(y.size());
    for(size_t i = 0; i < y.size(); ++i)
        out[i] = float(y[i] * g);
    return out;
}

void Feed(Spectrum<>& s, const std::vector<float>& x)
{
    for(size_t i = 0; i < x.size(); i += 512)
        s.Push(&x[i], int(std::min<size_t>(512, x.size() - i)));
}

// The share of Pink()'s power between 20 Hz and 20 kHz (the filter's own response).
double PinkInBand()
{
    const double g[6] = {0.0555179, 0.0750759, 0.1538520, 0.3104856, 0.5329522, -0.0168980};
    const double a[6] = {0.99886, 0.99332, 0.96900, 0.86650, 0.55000, -0.7616};
    double       in = 0, all = 0;
    for(int i = 1; i < 24000; ++i)
    {
        const double               w = 2.0 * 3.14159265358979323846 * i / 48000.0;
        const std::complex<double> z = std::polar(1.0, -w);
        std::complex<double>       h = 0.5362 + 0.115926 * z;
        for(int k = 0; k < 6; ++k)
            h += g[k] / (1.0 - a[k] * z);
        const double p = std::norm(h);
        all += p;
        in += (i >= 20 && i <= 20000) ? p : 0.0;
    }
    return in / all;
}

// Average power per column over every frame of x (after the first second), in dB.
std::vector<double> MeanColumns(Spectrum<>& s, const std::vector<float>& x)
{
    std::vector<double> p(spectrum::kColumns, 0.0);
    int                 frames = 0;
    for(size_t i = 0; i < x.size(); i += 512)
        if(s.Push(&x[i], int(std::min<size_t>(512, x.size() - i))) && i > 48000)
        {
            for(int c = 0; c < spectrum::kColumns; ++c)
                p[size_t(c)] += std::pow(10.0, s.Raw()[c] / 10.0);
            ++frames;
        }
    for(double& v : p)
        v = 10.0 * std::log10(v / frames);
    return p;
}
} // namespace

TEST(fft_matches_the_dft_with_cmsis_packing)
{
    static RealFft<1024> fft;
    fft.Init();
    std::vector<float> x = White(1024, 7), in = x, out(1024);
    fft.Forward(in.data(), out.data());
    double worst = 0, top = 0;
    for(int k = 0; k <= 512; ++k)
    {
        std::complex<double> X = 0;
        for(int n = 0; n < 1024; ++n)
            X += double(x[size_t(n)]) * std::polar(1.0, -2.0 * 3.14159265358979323846 * k * n / 1024.0);
        std::complex<double> got = k == 0 ? std::complex<double>(out[0], 0)
                                 : k == 512 ? std::complex<double>(out[1], 0)
                                            : std::complex<double>(out[size_t(2 * k)], out[size_t(2 * k + 1)]);
        worst = std::max(worst, std::abs(got - X));
        top   = std::max(top, std::abs(X));
    }
    METRIC("RealFft<1024> against a double DFT of white noise: worst error %.2g of the largest bin (%.1f)", worst / top,
           top);
    CHECK(worst / top < 1e-5);
}

TEST(spectrum_sines_land_in_their_column)
{
    // ROADMAP M4: a sine at 10 test frequencies lands in the right column, +-1.
    static Spectrum<> s;
    s.Init();
    CHECK(s.Weights() <= spectrum::kMaxW);
    const double freqs[] = {25, 40, 63, 110, 250, 700, 1500, 4000, 9000, 17000};
    int          worst   = 0;
    for(double f : freqs)
    {
        s.Reset();
        const std::vector<float> x = measure::Sine(f, 0.5, 48000);
        Feed(s, x);
        int best = 0;
        for(int c = 1; c < spectrum::kColumns; ++c)
            best = s.Raw()[c] > s.Raw()[best] ? c : best;
        const int want = spectrum::HzColumn(f);
        worst          = std::max(worst, std::abs(best - want));
        METRIC("%6.0f Hz: column %3d (expected %3d, %.0f Hz), %+.1f dB", f, best, want, spectrum::ColumnHz(want),
               double(s.Raw()[best]));
    }
    METRIC("sines: worst column error %d (target 1); weights %d of %d; the low FFT has columns 0-%d", worst,
           s.Weights(), spectrum::kMaxW, s.Split() - 1);
    CHECK(worst <= 1);
}

TEST(spectrum_pink_noise_is_flat_and_joins_without_a_step)
{
    // ROADMAP M4: pink noise flat +-1.5 dB with 3 dB/oct tilt; no step at the hand-over
    // between the two FFTs. Pink of RMS -20 dBFS reads -20 dB.
    static Spectrum<> s;
    s.Init();
    const std::vector<float>  x = Pink(48000 * 30, 0.1, 3);
    const std::vector<double> p = MeanColumns(s, x);
    double lo = 1e9, hi = -1e9, mean = 0;
    for(int c = 0; c < spectrum::kColumns; ++c)
    {
        const double v = Spectrum<>::Read(float(p[size_t(c)]), c, spectrum::kPink);
        lo             = std::min(lo, v);
        hi             = std::max(hi, v);
        mean += v / spectrum::kColumns;
    }
    const int    j    = s.Split();
    auto         at   = [&](int c) { return Spectrum<>::Read(float(p[size_t(c)]), c, spectrum::kPink); };
    const double step = (at(j) - at(j - 1)) - 0.5 * ((at(j - 1) - at(j - 2)) + (at(j + 1) - at(j)));
    METRIC("pink -20 dBFS, tilt 3 dB/oct, 30 s: columns %.2f to %.2f dB (mean %.2f); spread %.2f dB (target +-1.5)",
           lo, hi, mean, hi - lo);
    METRIC("join at column %d (%.0f Hz): step %+.2f dB against its neighbours' slope", j, spectrum::ColumnHz(j), step);
    CHECK(hi - mean <= 1.5 && mean - lo <= 1.5);
    const double want = -20.0 + 10.0 * std::log10(PinkInBand()); // the test noise's power in 20 Hz-20 kHz
    METRIC("pink's level in 20 Hz-20 kHz %.2f dB: mean column error %+.2f dB", want, mean - want);
    CHECK(std::fabs(mean - want) < 0.5);
    CHECK(std::fabs(step) < 0.5);
}

TEST(spectrum_ballistics_rise_at_once_and_fall_at_fall)
{
    static Spectrum<> s;
    s.Init();
    s.SetFall(20.0f);
    const int                c = spectrum::HzColumn(1000);
    const std::vector<float> on = measure::Sine(1000, 0.5, 48000);
    Feed(s, on);
    const float top = s.Live()[c];
    CHECK(s.Live()[c] == s.Raw()[c]);
    std::vector<float> silence(512, 0.0f);
    for(int i = 0; i < 24; ++i) // half a second: the windows clear of the tone
        s.Push(silence.data(), 512);
    const float    a  = s.Live()[c];
    const uint32_t f0 = s.Frames();
    for(int i = 0; i < 94; ++i) // about 1 s
        s.Push(silence.data(), 512);
    const float rate   = (a - s.Live()[c]) / (float(s.Frames() - f0) * s.FrameSeconds());
    const float frames = 1.0f / s.FrameSeconds();
    METRIC("FALL 20 dB/s: tone %.1f dB, falling %.2f dB/s in silence; %.1f frames a second", double(top), double(rate),
           double(frames));
    CHECK(std::fabs(rate - 20.0f) < 0.01f);
    CHECK(frames >= 20.0f);
}

TEST(spectrum_low_band_rejects_what_the_decimator_would_fold)
{
    // Tones that fold into the low FFT's columns at 6 kHz (5 kHz -> 1 kHz, 6.1 kHz -> 100 Hz,
    // 12.05 kHz -> 50 Hz) stay 60 dB under their own column there.
    static Spectrum<> s;
    s.Init();
    double worst = -1e9;
    for(double f : {5000.0, 6100.0, 12050.0, 18200.0})
    {
        s.Reset();
        const std::vector<float> x = measure::Sine(f, 0.5, 48000);
        Feed(s, x);
        float low = -1e9f;
        for(int c = 0; c < s.Split(); ++c)
            low = std::max(low, s.Raw()[c]);
        const double rel = double(low - s.Raw()[spectrum::HzColumn(f)]);
        worst            = std::max(worst, rel);
        METRIC("%7.0f Hz: loudest low-band column %+.1f dB re the tone's column", f, rel);
    }
    CHECK(worst < -60.0);
}

TEST(scope_reference_capture_replay_and_normalise)
{
    // ROADMAP M4: capturing a signal and then playing the same signal gives a DIFF within
    // +-0.5 dB. Pink noise's long-term average (10 s) becomes R1 (0.5 dB steps about a
    // 0.1 dB level); another 10 s of pink noise (a new seed) is compared with it.
    using namespace ::pollen::core;
    static Spectrum<> s;
    s.Init(48000.0f);
    s.SetAverage(10.0f);
    Feed(s, Pink(48000 * 12, 0.1, 1));
    static ScopeData d;
    float            avg[ScopeData::kColumns];
    for(int c = 0; c < ScopeData::kColumns; ++c)
        avg[c] = s.Average(c);
    const RefTrace t = MakeReference(avg);
    std::memcpy(d.ref[0], t.shape, sizeof(t.shape));
    d.ref_level[0] = t.level;
    d.ref_valid[0] = true;
    double quant = 0;
    for(int c = 0; c < ScopeData::kColumns; ++c)
        quant = std::fmax(quant, std::fabs(double(RefDb(d, 0, c) - avg[c])));

    // the same signal again (ROADMAP's check), and different pink noise (the averaging's
    // spread: the low columns have few bins, so they wander most)
    static Spectrum<> s2;
    s2.Init(48000.0f);
    s2.SetAverage(10.0f);
    Feed(s2, Pink(48000 * 12, 0.1, 1));
    double worst = 0;
    for(int c = 0; c < ScopeData::kColumns; ++c)
        worst = std::fmax(worst, std::fabs(double(s2.Average(c) - RefDb(d, 0, c))));
    static Spectrum<> s4;
    s4.Init(48000.0f);
    s4.SetAverage(10.0f);
    Feed(s4, Pink(48000 * 12, 0.1, 2));
    double other_lo = 0, other_hi = 0;
    for(int c = 0; c < ScopeData::kColumns; ++c)
    {
        const double e = std::fabs(double(s4.Average(c) - RefDb(d, 0, c)));
        (ScopeColumnHz(c) < 100.0 ? other_lo : other_hi) = std::fmax(ScopeColumnHz(c) < 100.0 ? other_lo : other_hi, e);
    }

    // NORMALISE: the same noise 10 dB quieter reads 10 dB down without it, flat with it
    static Spectrum<> s3;
    s3.Init(48000.0f);
    s3.SetAverage(10.0f);
    Feed(s3, Pink(48000 * 12, 0.1 / 3.1623, 1));
    float quiet[ScopeData::kColumns];
    for(int c = 0; c < ScopeData::kColumns; ++c)
        quiet[c] = s3.Average(c);
    const float off = NormOffset(d, 0, quiet);
    double      norm_worst = 0;
    for(int c = 0; c < ScopeData::kColumns; ++c)
        norm_worst = std::fmax(norm_worst, std::fabs(double(quiet[c] - (RefDb(d, 0, c) + off))));

    // the preset curves: FLAT is pink's slope, WARM and BRIGHT 1 dB/oct either side
    const RefTrace flat = CurveReference(RefFrom::kFlat), warm = CurveReference(RefFrom::kWarm),
                   bright = CurveReference(RefFrom::kBright);
    ScopeData      cd;
    for(int k = 0; k < 3; ++k)
    {
        const RefTrace& r = k == 0 ? flat : k == 1 ? warm : bright;
        std::memcpy(cd.ref[k], r.shape, sizeof(r.shape));
        cd.ref_level[k] = r.level;
    }
    const double decades = 3.0, octs = decades * std::log2(10.0);
    const double flat_slope   = double(RefDb(cd, 0, 0) - RefDb(cd, 0, 127)) / octs;
    const double warm_slope   = double(RefDb(cd, 1, 0) - RefDb(cd, 1, 127)) / octs;
    const double bright_slope = double(RefDb(cd, 2, 0) - RefDb(cd, 2, 127)) / octs;
    METRIC("reference: stored within %.2f dB of the average; the same pink replayed, DIFF worst %.2f dB (ROADMAP: 0.5); "
           "other pink noise %.2f dB above 100 Hz, %.2f below; "
           "10 dB quieter with NORMALISE: offset %.2f dB, worst %.2f dB; curves FLAT %.2f, WARM %.2f, BRIGHT %.2f dB/oct",
           quant, worst, other_hi, other_lo, double(off), norm_worst, flat_slope, warm_slope, bright_slope);
    CHECK(quant <= 0.26 && worst <= 0.5 && std::fabs(double(off) + 10.0) < 0.3 && norm_worst <= 0.5);
    CHECK(std::fabs(flat_slope - 3.0) < 0.02 && std::fabs(warm_slope - 4.0) < 0.02 && std::fabs(bright_slope - 2.0) < 0.02);
}

TEST(scope_band_difference_as_cv)
{
    // SCOPE.md, CV out option: each band's difference from the reference, +-5 V for +-10 dB.
    using namespace ::pollen::core;
    static ScopeData d;
    float            live[ScopeData::kColumns];
    for(int c = 0; c < ScopeData::kColumns; ++c)
    {
        d.ref[0][c]     = 0;
        const double hz = ScopeColumnHz(c);
        live[c]         = hz < 200.0 ? 3.0f : hz < 2000.0 ? -1.0f : 14.0f;
    }
    d.ref_level[0] = 0;
    d.ref_valid[0] = true;
    float diff[3];
    BandDiffs(d, 0, live, 0.0f, 200.0f, 2000.0f, diff);
    const float v[3] = {BandDiffVolts(diff[0]), BandDiffVolts(diff[1]), BandDiffVolts(diff[2])};
    METRIC("band difference CV: +3 / -1 / +14 dB read %.2f / %.2f / %.2f dB, %.2f / %.2f / %.2f V (clamped at 5)",
           double(diff[0]), double(diff[1]), double(diff[2]), double(v[0]), double(v[1]), double(v[2]));
    CHECK(std::fabs(diff[0] - 3.0f) < 1e-4f && std::fabs(diff[1] + 1.0f) < 1e-4f && std::fabs(diff[2] - 14.0f) < 1e-4f);
    CHECK(v[0] == 1.5f && v[1] == -0.5f && v[2] == 5.0f);
}
