// Pollen DSP: mastering EQ. Platform-free, header-only.
//
//   HPF        Butterworth 12 or 24 dB/oct, 20-150 Hz
//   LOW SHELF  first order, 30-300 Hz, +-12 dB      (broad, Baxandall-like)
//   BELL       second order, 100 Hz-8 kHz, +-12 dB, Q 0.3-4
//   HIGH SHELF first order, 2-16 kHz, +-12 dB
//   TILT       first order, +-12 dB around 800 Hz (low end -T/2, high end +T/2)
//
// Analog shape up to 20 kHz. The analog targets in eq::analog are the
// specification; the tests hold every design to within 0.5 dB of them, 20 Hz-20 kHz.
//
//   BELL: after Vicanek, "Matched Second Order Digital Filters" (2016): poles by
//   impulse invariance, numerator from |H|^2 matched at DC, at the centre and at
//   18 kHz (instead of the paper's centre-slope condition, which leaves 1.3 dB of
//   error near 20 kHz for broad bells). A cut is the exact inverse of the matching
//   boost, as in the analog prototype, which halves the error of designing it directly.
//
//   SHELVES and TILT: first-order, |H| matched at DC, at the corner and at 18 kHz,
//   pole included (after Vicanek, "Matched One-Pole Digital Shelving Filters").
//   Plain bilinear shelves would be squeezed towards 24 kHz instead.
//
//   HPF: bilinear Butterworth (warping is negligible at 20-150 Hz).
//
// Every section runs as a trapezoidal SVF (dsp/util/svf.h): accurate at low corners
// in float, and smooth when coefficients move.
//
// Moving parameters: each is smoothed once per block by two cascaded one-poles of
// 15 ms (about 50 ms from 10% to 90%; frequencies and Q in octaves, gains in dB),
// so a move starts from rest instead of with a corner. Sections whose parameters moved are redesigned at the end of the
// block and their coefficients ramped across it. The HPF never switches sections in
// or out: OFF moves its corner down to 3 Hz, and 12 <-> 24 dB morphs the section Qs
// and the second section's corner, so every change is a smooth move.
#pragma once
#include <complex>
#include "dsp/util/biquad.h"
#include "dsp/util/math.h"
#include "dsp/util/smooth.h"
#include "dsp/util/svf.h"

namespace pollen::dsp
{
namespace eq
{
    constexpr float  kHpfOffHz    = 3.0f;
    constexpr float  kTiltPivotHz = 800.0f;
    constexpr float  kMatchHz     = 18000.0f; // upper matching frequency
    constexpr double kButterQ     = 0.70710678118654752;
    constexpr double kButter4Q1   = 0.54119610014619698; // 4th-order Butterworth section Qs
    constexpr double kButter4Q2   = 1.30656296487637652;
    constexpr double kFlatDb      = 1e-3; // below this a shelf or bell is designed as flat

    // ---- Analog targets. Only the ratio f/f0 matters, so w's work as well as Hz. ----
    namespace analog
    {
        using C = std::complex<double>;
        // Peaking: (s^2 + s A/Q + 1) / (s^2 + s/(A Q) + 1), A = 10^(dB/40). Peak gain A^2.
        inline C Peak(double f, double f0, double gain_db, double q)
        {
            const double A = std::pow(10.0, gain_db / 40.0);
            const C      s(0.0, f / f0);
            return (s * s + s * (A / q) + 1.0) / (s * s + s / (A * q) + 1.0);
        }
        // First-order shelves, G = 10^(dB/20); fc is the geometric centre of the slope.
        inline C LowShelf(double f, double fc, double gain_db)
        {
            const double g = std::sqrt(std::pow(10.0, gain_db / 20.0));
            const C      s(0.0, f / fc);
            return (s + g) / (s + 1.0 / g);
        }
        inline C HighShelf(double f, double fc, double gain_db)
        {
            const double G = std::pow(10.0, gain_db / 20.0), g = std::sqrt(G);
            const C      s(0.0, f / fc);
            return G * (s + 1.0 / g) / (s + g);
        }
        inline C Tilt(double f, double fc, double tilt_db)
        {
            return HighShelf(f, fc, tilt_db) / std::pow(10.0, tilt_db / 40.0);
        }
        inline C Highpass2(double f, double fc, double q)
        {
            const C s(0.0, f / fc);
            return s * s / (s * s + s / q + 1.0);
        }
        inline C Hpf(double f, double fc, bool slope24)
        {
            return slope24 ? Highpass2(f, fc, kButter4Q1) * Highpass2(f, fc, kButter4Q2)
                           : Highpass2(f, fc, kButterQ);
        }
    } // namespace analog

    // ---- Digital designs. Frequencies in rad/sample. ----

    // |H|^2 of a biquad, in Vicanek's form: (B0 p0 + B1 p1 + B2 p2) / (A0 p0 + A1 p1 + A2 p2),
    // p1 = sin^2(w/2), p0 = 1 - p1, p2 = 4 p0 p1.
    struct Phi
    {
        double p0, p1, p2;
        explicit Phi(double w)
        {
            const double s = std::sin(w * 0.5);
            p1             = s * s;
            p0             = 1.0 - p1;
            p2             = 4.0 * p0 * p1;
        }
    };

    // Minimum-phase numerator with |N|^2 = B0 p0 + B1 p1 + B2 p2 (Vicanek, eq. 12).
    inline void NumeratorFromSquared(double B0, double B1, double B2, double* b)
    {
        if(B1 < 0.0)
            B1 = 0.0;
        const double W = 0.5 * (std::sqrt(B0) + std::sqrt(B1));
        const double r = W * W + B2;
        b[0]           = 0.5 * (W + std::sqrt(r > 0.0 ? r : 0.0));
        b[1]           = 0.5 * (std::sqrt(B0) - std::sqrt(B1));
        b[2]           = -B2 / (4.0 * b[0]);
    }

    // Matched boost (gain_db >= 0): poles by impulse invariance, |H| matched at DC,
    // at w0 and at wm.
    inline BiquadDesign MatchedBoost(double w0, double gain_db, double q, double wm)
    {
        const double A    = std::pow(10.0, gain_db / 40.0);
        const double zeta = 1.0 / (2.0 * A * q); // denominator Q is A*Q
        const double e    = std::exp(-zeta * w0);
        const double a1   = zeta <= 1.0 ? -2.0 * e * std::cos(std::sqrt(1.0 - zeta * zeta) * w0)
                                        : -2.0 * e * std::cosh(std::sqrt(zeta * zeta - 1.0) * w0);
        const double a2   = e * e;
        const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2), A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2),
                     A2 = -4.0 * a2;

        // B0 = A0 (unity at DC); B1, B2 from the two other points.
        const Phi    c(w0), m(wm);
        const double hc2 = std::pow(A, 4.0); // |H(w0)|^2 = G^2
        const double hm2 = std::norm(analog::Peak(wm, w0, gain_db, q));
        const double rc  = hc2 * (A0 * c.p0 + A1 * c.p1 + A2 * c.p2) - A0 * c.p0;
        const double rm  = hm2 * (A0 * m.p0 + A1 * m.p1 + A2 * m.p2) - A0 * m.p0;
        const double det = c.p1 * m.p2 - c.p2 * m.p1;
        const double B1  = (rc * m.p2 - rm * c.p2) / det;
        const double B2  = (c.p1 * rm - m.p1 * rc) / det;
        double       b[3];
        NumeratorFromSquared(A0, B1, B2, b);
        return {b[0], b[1], b[2], a1, a2};
    }

    // Bell, +-dB. A cut is the inverse of the boost, as in the analog prototype.
    inline BiquadDesign MatchedPeak(double w0, double gain_db, double q, double wm)
    {
        const BiquadDesign d = MatchedBoost(w0, std::fabs(gain_db), q, wm);
        if(gain_db >= 0.0)
            return d;
        return {1.0 / d.b0, d.a1 / d.b0, d.a2 / d.b0, d.b1 / d.b0, d.b2 / d.b0};
    }

    // First order with |H| = h0 at DC, hc at wc and hm at wm (h monotonic, hc between
    // the others). Solves for the pole as well as the zero.
    inline BiquadDesign MatchedFirstOrder(double h0, double wc, double hc, double wm, double hm)
    {
        // |H|^2 = (B0 (1 - p) + B1 p) / ((1 + a1)^2 (1 - p) + (1 - a1)^2 p), p = sin^2(w/2).
        // With (1 + a1)^2 scaled to 1 and beta = ((1 - a1)/(1 + a1))^2, B0 = h0^2 and
        //   B1 p - h^2 beta p = -(1 - p)(h0^2 - h^2)   at wc and at wm.
        const double pc = Phi(wc).p1, pm = Phi(wm).p1;
        const double r_c = -(1.0 - pc) * (h0 * h0 - hc * hc), r_m = -(1.0 - pm) * (h0 * h0 - hm * hm);
        const double m11 = pc, m12 = -pc * hc * hc, m21 = pm, m22 = -pm * hm * hm;
        const double det  = m11 * m22 - m12 * m21;
        const double B1   = (r_c * m22 - m12 * r_m) / det;
        const double beta = (m11 * r_m - r_c * m21) / det;
        const double r    = std::sqrt(beta);
        const double a1   = (1.0 - r) / (1.0 + r);
        const double sum  = h0 * (1.0 + a1);             // b0 + b1
        const double diff = std::sqrt(B1) * (1.0 + a1);  // b0 - b1
        return {0.5 * (sum + diff), 0.5 * (sum - diff), 0.0, a1, 0.0};
    }

    // Flat first-order section with its pole at w (keeps the SVF corner sensible
    // when a shelf ramps in from 0 dB).
    inline BiquadDesign FlatFirstOrder(double w)
    {
        const double a1 = -std::exp(-w);
        return {1.0, a1, 0.0, a1, 0.0};
    }

    template <typename Analog>
    inline BiquadDesign MatchShelf(Analog an, double wc, double gain_db, double wm)
    {
        if(std::fabs(gain_db) < kFlatDb)
            return FlatFirstOrder(wc);
        return MatchedFirstOrder(std::abs(an(0.0)), wc, std::abs(an(wc)), wm, std::abs(an(wm)));
    }
    inline BiquadDesign LowShelf(double wc, double gain_db, double wm)
    {
        return MatchShelf([&](double w) { return analog::LowShelf(w, wc, gain_db); }, wc, gain_db, wm);
    }
    inline BiquadDesign HighShelf(double wc, double gain_db, double wm)
    {
        return MatchShelf([&](double w) { return analog::HighShelf(w, wc, gain_db); }, wc, gain_db, wm);
    }
    inline BiquadDesign Tilt(double w_pivot, double tilt_db, double wm)
    {
        return MatchShelf([&](double w) { return analog::Tilt(w, w_pivot, tilt_db); }, w_pivot, tilt_db, wm);
    }
} // namespace eq

struct EqSettings
{
    bool  hpf_on   = false;
    float hpf_hz   = 30.0f; // 20-150
    bool  hpf_24db = false;
    float low_db   = 0.0f;    // +-12
    float low_hz   = 100.0f;  // 30-300
    float bell_db  = 0.0f;    // +-12
    float bell_hz  = 1000.0f; // 100-8000
    float bell_q   = 0.7f;    // 0.3-4
    float high_db  = 0.0f;    // +-12
    float high_hz  = 8000.0f; // 2000-16000
    float tilt_db  = 0.0f;    // +-12 (the TILT mini knob)
};

class Eq
{
  public:
    static constexpr int kMaxChannels = 2;

    void Init(float sample_rate = kSampleRate, float smoothing_ms = 15.0f)
    {
        sample_rate_  = sample_rate;
        smoothing_ms_ = smoothing_ms;
        wm_           = HzToW(eq::kMatchHz, sample_rate);
        SetTarget(EqSettings{});
        Snap();
        ResetState();
    }

    // Clamps to the documented ranges. Takes effect smoothly from the next block.
    void SetTarget(const EqSettings& s)
    {
        hpf_oct_.target   = std::log2(s.hpf_on ? Clamp(s.hpf_hz, 20.0f, 150.0f) : eq::kHpfOffHz);
        hpf_slope_.target = s.hpf_24db ? 1.0f : 0.0f;
        low_db_.target    = Clamp(s.low_db, -12.0f, 12.0f);
        low_oct_.target   = std::log2(Clamp(s.low_hz, 30.0f, 300.0f));
        bell_db_.target   = Clamp(s.bell_db, -12.0f, 12.0f);
        bell_oct_.target  = std::log2(Clamp(s.bell_hz, 100.0f, 8000.0f));
        bell_qoct_.target = std::log2(Clamp(s.bell_q, 0.3f, 4.0f));
        high_db_.target   = Clamp(s.high_db, -12.0f, 12.0f);
        high_oct_.target  = std::log2(Clamp(s.high_hz, 2000.0f, 16000.0f));
        tilt_db_.target   = Clamp(s.tilt_db, -12.0f, 12.0f);
    }

    // Jump straight to the target (preset load while muted, tests).
    void Snap()
    {
        for(BlockSmoother* p : {&hpf_oct_, &hpf_slope_, &low_db_, &low_oct_, &bell_db_, &bell_oct_, &bell_qoct_,
                                &high_db_, &high_oct_, &tilt_db_})
            p->Snap();
        DesignHpf(hpf1_, hpf2_);
        bell_ = DesignBell();
        low_  = DesignLow();
        high_ = DesignHigh();
        tilt_ = DesignTilt();
    }

    void ResetState()
    {
        for(int c = 0; c < kMaxChannels; ++c)
        {
            for(Svf2State& s : s2_[c])
                s.Reset();
            for(Svf1State& s : s1_[c])
                s.Reset();
        }
    }

    // In place, on num_ch channel buffers of n samples. Call once per block.
    void Process(float* const* ch, int num_ch, int n)
    {
        const float k = BlockSmoothingCoef(smoothing_ms_, sample_rate_, n);
        // Every smoother steps every block (no short-circuit).
        const bool hpf  = Any(hpf_oct_.Step(k, kEpsOct), hpf_slope_.Step(k, kEpsLin));
        const bool bell = Any(bell_db_.Step(k, kEpsLin), bell_oct_.Step(k, kEpsOct), bell_qoct_.Step(k, kEpsOct));
        const bool low  = Any(low_db_.Step(k, kEpsLin), low_oct_.Step(k, kEpsOct));
        const bool high = Any(high_db_.Step(k, kEpsLin), high_oct_.Step(k, kEpsOct));
        const bool tilt = tilt_db_.Step(k, kEpsLin);

        Svf2Coefs hpf1 = hpf1_, hpf2 = hpf2_, bell_c = bell_;
        Svf1Coefs low_c = low_, high_c = high_, tilt_c = tilt_;
        if(hpf)
            DesignHpf(hpf1, hpf2);
        if(bell)
            bell_c = DesignBell();
        if(low)
            low_c = DesignLow();
        if(high)
            high_c = DesignHigh();
        if(tilt)
            tilt_c = DesignTilt();

        for(int c = 0; c < num_ch && c < kMaxChannels; ++c)
        {
            float* buf = ch[c];
            Run(hpf1_, hpf1, hpf, s2_[c][0], buf, n);
            Run(hpf2_, hpf2, hpf, s2_[c][1], buf, n);
            Run(low_, low_c, low, s1_[c][0], buf, n);
            Run(bell_, bell_c, bell, s2_[c][2], buf, n);
            Run(high_, high_c, high, s1_[c][1], buf, n);
            Run(tilt_, tilt_c, tilt, s1_[c][2], buf, n);
        }
        hpf1_ = hpf1;
        hpf2_ = hpf2;
        bell_ = bell_c;
        low_  = low_c;
        high_ = high_c;
        tilt_ = tilt_c;
    }

    // Response of the current (smoothed) coefficients, for the UI curve and tests.
    std::complex<double> Response(float hz) const
    {
        const double w = HzToW(hz, sample_rate_);
        return dsp::Response(hpf1_, w) * dsp::Response(hpf2_, w) * dsp::Response(low_, w)
               * dsp::Response(bell_, w) * dsp::Response(high_, w) * dsp::Response(tilt_, w);
    }
    const Svf2Coefs& BellCoefs() const { return bell_; }

  private:
    static constexpr float kEpsOct = 1e-4f;
    static constexpr float kEpsLin = 1e-4f;

    static bool Any(bool a, bool b, bool c = false) { return a || b || c; }
    double      W(float oct) const { return HzToW(std::exp2(oct), sample_rate_); }

    template <typename C, typename S>
    static void Run(const C& from, const C& to, bool moved, S& st, float* buf, int n)
    {
        if(moved)
            ProcessRamp(from, to, st, buf, n);
        else
            ProcessBlock(from, st, buf, n);
    }

    void DesignHpf(Svf2Coefs& s1, Svf2Coefs& s2) const
    {
        const double m   = static_cast<double>(hpf_slope_.value); // 0 = 12 dB, 1 = 24 dB
        const float  off = std::log2(eq::kHpfOffHz);
        // 12 dB: the second section parks at the OFF corner, where it is inaudible.
        const float oct2 = off + (hpf_oct_.value - off) * hpf_slope_.value;
        s1 = ToSvf2(rbj::Highpass(W(hpf_oct_.value), eq::kButterQ + (eq::kButter4Q1 - eq::kButterQ) * m));
        s2 = ToSvf2(rbj::Highpass(W(oct2), eq::kButterQ + (eq::kButter4Q2 - eq::kButterQ) * m));
    }
    Svf2Coefs DesignBell() const
    {
        return ToSvf2(eq::MatchedPeak(W(bell_oct_.value), static_cast<double>(bell_db_.value),
                                      std::exp2(static_cast<double>(bell_qoct_.value)), wm_));
    }
    Svf1Coefs DesignLow() const
    {
        return ToSvf1(eq::LowShelf(W(low_oct_.value), static_cast<double>(low_db_.value), wm_));
    }
    Svf1Coefs DesignHigh() const
    {
        return ToSvf1(eq::HighShelf(W(high_oct_.value), static_cast<double>(high_db_.value), wm_));
    }
    Svf1Coefs DesignTilt() const
    {
        return ToSvf1(
            eq::Tilt(HzToW(eq::kTiltPivotHz, sample_rate_), static_cast<double>(tilt_db_.value), wm_));
    }

    float         sample_rate_  = kSampleRate;
    float         smoothing_ms_ = 20.0f;
    double        wm_           = 0.0;
    BlockSmoother hpf_oct_, hpf_slope_, low_db_, low_oct_, bell_db_, bell_oct_, bell_qoct_, high_db_,
        high_oct_, tilt_db_;
    Svf2Coefs hpf1_, hpf2_, bell_;
    Svf1Coefs low_, high_, tilt_;
    Svf2State s2_[kMaxChannels][3];
    Svf1State s1_[kMaxChannels][3];
};

} // namespace pollen::dsp
