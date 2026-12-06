// Biquad primitives: TDF-II against its own design, ramps, RBJ against analog.
#include <random>
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen::dsp;
using measure::Db;

TEST(biquad_impulse_matches_design)
{
    // The float TDF-II impulse response, transformed, against the double design.
    const BiquadDesign designs[] = {rbj::Lowpass(2 * kPiD * 1000 / 48000, 0.7071),
                                    rbj::Highpass(2 * kPiD * 50 / 48000, 1.3),
                                    rbj::Allpass(2 * kPiD * 3000 / 48000, 0.7071),
                                    eq::MatchedPeak(2 * kPiD * 2000 / 48000, 9.0, 2.0, 2 * kPiD * 18000 / 48000)};
    double worst = 0;
    for(const BiquadDesign& d : designs)
    {
        std::vector<float> h = run::Impulse(1 << 15);
        BiquadState        s;
        ProcessBlock(d.ToFloat(), s, h.data(), int(h.size()));
        for(double f : measure::LogFreqs(20, 20000, 60))
        {
            const double ref = Db(d.Response(2 * kPiD * f / 48000));
            if(ref > -60)
                worst = std::fmax(worst, std::fabs(Db(measure::DftAt(h, f)) - ref));
        }
    }
    METRIC("worst |float impulse - double design| = %.5f dB (above -60 dB)", worst);
    CHECK(worst < 0.01);
}

TEST(biquad_ramp_between_stable_designs_stays_bounded)
{
    // Ramps between random stable designs on noise: output stays bounded.
    std::mt19937                           rng(1);
    std::uniform_real_distribution<double> uf(std::log(20.0), std::log(20000.0)), uq(-1.5, 2.0), ug(-12, 12);
    BiquadState                            s;
    BiquadCoefs                            prev = BiquadCoefs{};
    std::vector<float>                     buf(48);
    std::normal_distribution<float>        noise(0.0f, 0.3f);
    double                                 peak = 0;
    for(int block = 0; block < 4000; ++block)
    {
        const double w = 2 * kPiD * std::exp(uf(rng)) / 48000, q = std::exp(uq(rng));
        BiquadCoefs  next;
        switch(block % 3)
        {
            case 0: next = rbj::Lowpass(w, q).ToFloat(); break;
            case 1: next = rbj::Highpass(w, q).ToFloat(); break;
            default: next = eq::MatchedPeak(std::fmin(w, 1.5), ug(rng), q, 2.36).ToFloat(); break;
        }
        for(float& v : buf)
            v = noise(rng);
        ProcessRamp(prev, next, s, buf.data(), int(buf.size()));
        prev = next;
        for(float v : buf)
            peak = std::fmax(peak, std::fabs(double(v)));
    }
    METRIC("peak output over 4000 random ramps = %.1f (input rms 0.3)", peak);
    CHECK(std::isfinite(peak) && peak < 100.0);
}

TEST(biquad_rbj_butterworth_matches_analog_low_frequencies)
{
    // Bilinear warping is negligible at low corners, which is where Pollen uses
    // bilinear designs as targets (HPF 20-150 Hz).
    double worst = 0;
    for(double fc : {20.0, 60.0, 150.0})
        for(double f : measure::LogFreqs(20, 20000, 100))
        {
            const BiquadDesign d   = rbj::Highpass(2 * kPiD * fc / 48000, eq::kButterQ);
            const double       ref = Db(eq::analog::Highpass2(f, fc, eq::kButterQ));
            if(ref > -40)
                worst = std::fmax(worst, std::fabs(Db(d.Response(2 * kPiD * f / 48000)) - ref));
        }
    METRIC("worst HPF bilinear vs analog (20-150 Hz corners) = %.4f dB", worst);
    CHECK(worst < 0.05);
}
