// Pollen DSP: the spectrum scope's analyser (SCOPE.md, Spectrum scope). Platform-free,
// main loop only: it never runs in the audio callback.
//
//   samples (48 kHz, from ScopeRing) ──┬── the newest 1024: Hann, FFT ────────────────┐
//                                      └── FIR lowpass, / 8 (6 kHz): the newest 1024: │
//                                          Hann, FFT ─────────────────────────────────┤
//   every 2048 samples (23.4 frames a second): a frame ────────────────────────────────┘
//     columns 0..Split()-1 from the low FFT (5.9 Hz bins, 75% overlap), the rest from the
//     full-band one (46.9 Hz bins, half of the samples). Two FFTs a frame keep the cost
//     down; the ballistics and averaging smooth over what the full-band one skips.
//
// A column is the mean power density over 1/6 octave about its frequency (20 Hz x
// 1000^(c / 127)), the bins' powers linearly interpolated, so columns narrower than a bin
// still read right. Its level in dB (Raw) is scaled so pink noise of RMS R reads 20 log R
// on every column with TILT 3 dB/oct: Read() adds the tilt about 1 kHz, kPink being exactly
// pink's slope. Live() has the meter ballistics (up at once, down FALL dB/s), Average()
// the long-term average (power, over AVG TIME).
//
// The split: the decimator is flat to 1.2 kHz (-70 dB past 4.8 kHz, where it would fold
// below 1.2 kHz), so the low FFT takes every column whose 1/6 octave ends under 1.2 kHz:
// below ~1.1 kHz the full-band FFT has under 3 bins a column.
//
// FFT is RealFft<1024> on the host; the firmware can give it CMSIS-DSP's (same interface).
#pragma once
#include <cmath>
#include <cstdint>
#include "dsp/analysis/fft.h"
#include "dsp/util/fastmath.h"

namespace pollen::dsp
{
namespace spectrum
{
    constexpr int    kColumns = 128;
    constexpr int    kN       = 1024; // FFT length, both bands
    constexpr int    kDecim   = 8;
    constexpr int    kFrame   = 2048; // samples a frame (one low-band hop of 256)
    constexpr int    kFirTaps = 64;
    constexpr int    kMaxW    = 2048; // interpolation weights, all columns
    constexpr double kLoHz = 20.0, kSplitTopHz = 1200.0;
    constexpr float  kFloorDb = -120.0f;
    constexpr float  kPink    = 3.0103f; // 10 log10(2): pink noise's dB per octave

    inline double ColumnHz(int c) { return kLoHz * std::pow(1000.0, c / 127.0); }
    // The column a frequency is nearest, unclamped.
    inline int HzColumn(double hz) { return static_cast<int>(std::lround(127.0 * std::log(hz / kLoHz) / std::log(1000.0))); }
} // namespace spectrum

template <class Fft = RealFft<spectrum::kN>>
class Spectrum
{
  public:
    Spectrum() {}

    void Init(float sample_rate = 48000.0f)
    {
        using namespace spectrum;
        fft_.Init();
        fs_ = sample_rate;
        constexpr double kTwoPi = 6.283185307179586476925;
        for(int n = 0; n < kN; ++n) // periodic Hann
            win_[n] = static_cast<float>(0.5 - 0.5 * std::cos(kTwoPi * n / kN));
        // decimator: Kaiser-windowed sinc, cutoff 3 kHz, beta 7, unity at DC
        double h[kFirTaps], sum = 0.0;
        const double fs = static_cast<double>(sample_rate);
        const double fc = 3000.0 / fs, mid = (kFirTaps - 1) / 2.0;
        for(int n = 0; n < kFirTaps; ++n)
        {
            const double t = n - mid, x = 2.0 * t / (kFirTaps - 1);
            const double s = t == 0.0 ? 2.0 * fc : std::sin(kTwoPi * fc * t) / (3.14159265358979323846 * t);
            h[n]           = s * Bessel0(7.0 * std::sqrt(1.0 - x * x)) / Bessel0(7.0);
            sum += h[n];
        }
        for(int n = 0; n < kFirTaps; ++n)
            fir_[n] = static_cast<float>(h[n] / sum);
        // power density scale per bin: one-sided, Hann (sum w^2 = 3N/8), times the pink
        // normalisation 1000 Hz x ln(1000)
        const double sw2 = 3.0 * kN / 8.0, pink = 1000.0 * std::log(1000.0);
        scale_hi_ = static_cast<float>(2.0 / (fs * sw2) * pink);
        scale_lo_ = static_cast<float>(2.0 / (fs / kDecim * sw2) * pink);
        // columns
        int nw = 0;
        split_ = 0;
        for(int c = 0; c < kColumns; ++c)
        {
            const double f = ColumnHz(c), a = f * std::pow(2.0, -1.0 / 12.0), b = f * std::pow(2.0, 1.0 / 12.0);
            const bool   lo   = b < kSplitTopHz;
            split_            = lo ? c + 1 : split_;
            const double bin  = (lo ? fs / kDecim : fs) / kN;
            col_[c].low       = lo;
            col_[c].first     = static_cast<int16_t>(std::floor(a / bin));
            int       last    = static_cast<int>(std::ceil(b / bin));
            if(nw + last - col_[c].first + 1 > kMaxW) // never with these tables (a test checks)
                last = col_[c].first + kMaxW - nw - 1;
            col_[c].count     = static_cast<int16_t>(last - col_[c].first + 1);
            col_[c].w         = static_cast<int16_t>(nw);
            for(int k = col_[c].first; k <= last; ++k)
                w_[nw++] = static_cast<float>(Weight(k, a / bin, b / bin));
        }
        Reset();
    }

    void Reset()
    {
        for(float& v : hi_ring_)
            v = 0.0f;
        for(float& v : lo_ring_)
            v = 0.0f;
        for(float& v : acc_)
            v = 0.0f;
        for(int c = 0; c < spectrum::kColumns; ++c)
        {
            raw_[c] = live_[c] = spectrum::kFloorDb;
            avg_p_[c]          = 0.0f;
        }
        hi_pos_ = lo_pos_ = 0;
        since_frame_ = decim_phase_ = 0;
        frames_    = 0;
    }

    void SetFall(float db_per_s) { fall_ = db_per_s; }
    void SetAverage(float seconds) { avg_s_ = seconds; }

    // Main loop: any number of samples. Returns true if a frame finished in them.
    bool Push(const float* x, int n)
    {
        using namespace spectrum;
        bool frame = false;
        while(n > 0)
        {
            const int m = n < kFrame - since_frame_ ? n : kFrame - since_frame_;
            Write(x, m);
            since_frame_ += m;
            x += m;
            n -= m;
            if(since_frame_ == kFrame)
            {
                since_frame_ = 0;
                Frame();
                frame = true;
            }
        }
        return frame;
    }

    // Per column, in dB: the last frame (Raw), with ballistics (Live), the long-term
    // average (Average). Untilted: Read() adds a tilt.
    const float* Raw() const { return raw_; }
    const float* Live() const { return live_; }
    float        Average(int c) const { return 10.0f * std::log10(avg_p_[c] + 1e-12f); }
    static float Read(float db, int c, float tilt)
    {
        return db + tilt * static_cast<float>(std::log2(spectrum::ColumnHz(c) / 1000.0));
    }
    int      Split() const { return split_; } // the first full-band column
    int      Weights() const { return col_[spectrum::kColumns - 1].w + col_[spectrum::kColumns - 1].count; }
    uint32_t Frames() const { return frames_; }
    float    FrameSeconds() const { return spectrum::kFrame / fs_; }

  private:
    struct Column
    {
        bool    low   = false;
        int16_t first = 0, count = 0, w = 0;
    };

    // Into the ring (twice, so the newest kN always lie contiguous), then the decimator:
    // an output for each 8th sample, from the ring, the symmetric taps folded.
    void Write(const float* x, int m)
    {
        using namespace spectrum;
        int pos = hi_pos_;
        for(int done = 0; done < m;)
        {
            const int run = m - done < kN - pos ? m - done : kN - pos;
            float*    a   = &hi_ring_[pos];
            float*    b   = &hi_ring_[pos + kN];
            for(int i = 0; i < run; ++i)
                a[i] = b[i] = x[done + i];
            done += run;
            pos = (pos + run) & (kN - 1);
        }
        hi_pos_ = pos;
        int ph  = decim_phase_ + m;
        int lp  = lo_pos_;
        while(ph >= kDecim)
        {
            ph -= kDecim;
            const float* h = &hi_ring_[(pos - ph - kFirTaps) & (kN - 1)];
            const float* t = &h[kFirTaps - 1];
            float        a0 = 0.0f, a1 = 0.0f;
#pragma GCC unroll 16
            for(int k = 0; k < kFirTaps / 2; k += 2)
            {
                a0 += fir_[k] * (h[k] + t[-k]);
                a1 += fir_[k + 1] * (h[k + 1] + t[-k - 1]);
            }
            lo_ring_[lp] = lo_ring_[lp + kN] = a0 + a1;
            lp                               = (lp + 1) & (kN - 1);
        }
        decim_phase_ = ph;
        lo_pos_      = lp;
    }

    // Window the kN samples at x (oldest first), FFT, add |X|^2 per bin into acc.
    void Accumulate(const float* x, float* acc)
    {
        using namespace spectrum;
        for(int k = 0; k < kN; ++k)
            buf_[k] = x[k] * win_[k];
        fft_.Forward(buf_, spec_);
        acc[0] += spec_[0] * spec_[0];
        acc[kN / 2] += spec_[1] * spec_[1];
        for(int k = 1; k < kN / 2; ++k)
            acc[k] += spec_[2 * k] * spec_[2 * k] + spec_[2 * k + 1] * spec_[2 * k + 1];
    }

    void Frame()
    {
        using namespace spectrum;
        float lo[kN / 2 + 1];
        for(float& v : lo)
            v = 0.0f;
        Accumulate(&hi_ring_[hi_pos_], acc_);
        Accumulate(&lo_ring_[lo_pos_], lo);
        const float dt    = kFrame / fs_;
        const float fall  = fall_ * dt;
        const float alpha = avg_s_ > 0.0f ? 1.0f - std::exp(-dt / avg_s_) : 1.0f;
        for(int c = 0; c < kColumns; ++c)
        {
            const Column& col = col_[c];
            const float*  p   = col.low ? lo : acc_;
            const float   s   = col.low ? scale_lo_ : scale_hi_;
            float         sum = 0.0f;
            const float*  w   = &w_[col.w];
            const float*  b   = &p[col.first];
            for(int i = 0; i < col.count; ++i)
                sum += w[i] * b[i];
            const float pw = sum * s;
            const float db = pw > 1e-12f ? 0.5f * FastLinToDb(pw) : kFloorDb; // 10 log10
            raw_[c]        = db < kFloorDb ? kFloorDb : db;
            live_[c]       = raw_[c] > live_[c] - fall ? raw_[c] : live_[c] - fall;
            avg_p_[c] += (pw - avg_p_[c]) * alpha;
        }
        for(float& v : acc_)
            v = 0.0f;
        ++frames_;
    }

    // The weight of bin k in the mean of the linearly interpolated bins over [a, b]
    // (in bins): the integral of its hat function over [a, b], over (b - a).
    static double Weight(int k, double a, double b)
    {
        auto integral = [k](double x) { // of the hat at k from -inf to x
            const double t = x - k;
            if(t <= -1.0)
                return 0.0;
            if(t <= 0.0)
                return 0.5 * (t + 1.0) * (t + 1.0);
            if(t <= 1.0)
                return 1.0 - 0.5 * (1.0 - t) * (1.0 - t);
            return 1.0;
        };
        return (integral(b) - integral(a)) / (b - a);
    }

    static double Bessel0(double x)
    {
        double s = 1.0, t = 1.0;
        for(int k = 1; k < 30; ++k)
        {
            t *= (x / (2.0 * k)) * (x / (2.0 * k));
            s += t;
        }
        return s;
    }

    Fft      fft_;
    float    fs_ = 0.0f, fall_ = 20.0f, avg_s_ = 5.0f, scale_hi_ = 0.0f, scale_lo_ = 0.0f;
    float    win_[spectrum::kN]                    = {};
    float    fir_[spectrum::kFirTaps]              = {};
    float    hi_ring_[2 * spectrum::kN]            = {};
    float    lo_ring_[2 * spectrum::kN]            = {};
    float    buf_[spectrum::kN]                    = {};
    float    spec_[spectrum::kN]                   = {};
    float    acc_[spectrum::kN / 2 + 1]            = {};
    float    w_[spectrum::kMaxW]                   = {};
    Column   col_[spectrum::kColumns];
    float    raw_[spectrum::kColumns]              = {};
    float    live_[spectrum::kColumns]             = {};
    float    avg_p_[spectrum::kColumns]            = {};
    int      split_ = 0, hi_pos_ = 0, lo_pos_ = 0;
    int      since_frame_ = 0, decim_phase_ = 0;
    uint32_t frames_ = 0;
};

} // namespace pollen::dsp
