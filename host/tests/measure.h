// Pollen host tests: measurement helpers (double precision).
#pragma once
#include <cmath>
#include <complex>
#include <vector>

namespace measure
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kFs = 48000.0;

// n log-spaced frequencies from f0 to f1 inclusive.
inline std::vector<double> LogFreqs(double f0, double f1, int n)
{
    std::vector<double> f(n);
    for(int i = 0; i < n; ++i)
        f[i] = f0 * std::pow(f1 / f0, i / double(n - 1));
    return f;
}

// DTFT of h at frequency hz.
inline std::complex<double> DftAt(const std::vector<float>& h, double hz, double fs = kFs)
{
    const double         w = 2.0 * kPi * hz / fs;
    std::complex<double> acc(0.0, 0.0), rot = std::polar(1.0, -w), z(1.0, 0.0);
    for(size_t i = 0; i < h.size(); ++i)
    {
        acc += double(h[i]) * z;
        z *= rot;
        if((i & 1023) == 1023) // renormalise the rotating phasor
            z = std::polar(1.0, -w * double(i + 1));
    }
    return acc;
}

inline double Db(double mag) { return 20.0 * std::log10(mag + 1e-300); }
inline double Db(std::complex<double> h) { return Db(std::abs(h)); }

// Sine of amplitude amp, frequency hz, n samples.
inline std::vector<float> Sine(double hz, double amp, int n, double fs = kFs)
{
    std::vector<float> x(n);
    for(int i = 0; i < n; ++i)
        x[i] = float(amp * std::sin(2.0 * kPi * hz * i / fs));
    return x;
}

inline double Peak(const std::vector<float>& x, size_t from = 0)
{
    double p = 0.0;
    for(size_t i = from; i < x.size(); ++i)
        p = std::fmax(p, std::fabs(double(x[i])));
    return p;
}

// Amplitude spectrum of x[from .. from + n) (n a power of two), 4-term Blackman-Harris
// window, scaled so a sine of amplitude A reads A at its peak bin. Bin k is k fs / n Hz.
// Sidelobes are below -92 dB, so components 92 dB apart can be told apart.
inline std::vector<double> Spectrum(const std::vector<float>& x, size_t from, int n)
{
    std::vector<std::complex<double>> a(n);
    double                            wsum = 0;
    for(int i = 0; i < n; ++i)
    {
        const double t = 2.0 * kPi * i / n;
        const double w = 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t);
        a[i]           = w * double(x[from + i]);
        wsum += w;
    }
    for(int i = 1, j = 0; i < n; ++i) // bit reversal
    {
        int bit = n >> 1;
        for(; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if(i < j)
            std::swap(a[i], a[j]);
    }
    for(int len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> wl = std::polar(1.0, -2.0 * kPi / len);
        for(int i = 0; i < n; i += len)
        {
            std::complex<double> w = 1.0;
            for(int k = 0; k < len / 2; ++k, w *= wl)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k]           = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
    std::vector<double> m(n / 2 + 1);
    for(int k = 0; k <= n / 2; ++k)
        m[k] = 2.0 * std::abs(a[k]) / wsum;
    return m;
}

// Largest bin within +-4 bins of hz (a windowed sine's main lobe).
inline double ToneAmp(const std::vector<double>& m, double hz, int n, double fs = kFs)
{
    const int k = int(std::lround(hz * n / fs));
    double    a = 0;
    for(int j = k - 4; j <= k + 4; ++j)
        if(j >= 0 && j < int(m.size()))
            a = std::fmax(a, m[j]);
    return a;
}

// Largest bin between f0 and f1, skipping +-5 bins around each frequency in skip.
inline double MaxBetween(const std::vector<double>& m, double f0, double f1, const std::vector<double>& skip, int n,
                         double fs = kFs)
{
    double a = 0;
    for(int k = int(f0 * n / fs); k <= int(f1 * n / fs) && k < int(m.size()); ++k)
    {
        bool near = false;
        for(double f : skip)
            near = near || std::abs(k - f * n / fs) <= 5.0;
        if(!near)
            a = std::fmax(a, m[k]);
    }
    return a;
}
} // namespace measure
