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
} // namespace measure
