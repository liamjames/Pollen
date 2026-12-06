// SVF realisation: exact against the design, accurate at low corners where direct
// form fails in float, and stable through any ramp.
#include <random>
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen::dsp;
using measure::Db;

namespace
{
double W(double hz) { return 2 * kPiD * hz / 48000; }
}

TEST(svf_impulse_matches_design)
{
    const BiquadDesign designs[] = {rbj::Lowpass(W(1000), 0.7071), rbj::Highpass(W(50), 1.3), rbj::Allpass(W(3000), 0.7071),
                                    eq::MatchedPeak(W(2000), 9.0, 2.0, W(18000)), eq::MatchedPeak(W(150), -12.0, 4.0, W(18000))};
    double worst = 0;
    for(const BiquadDesign& d : designs)
    {
        std::vector<float> h = run::Impulse(1 << 15);
        Svf2State          s;
        ProcessBlock(ToSvf2(d), s, h.data(), int(h.size()));
        for(double f : measure::LogFreqs(20, 20000, 80))
        {
            const double ref = Db(d.Response(W(f)));
            if(ref > -60)
                worst = std::fmax(worst, std::fabs(Db(measure::DftAt(h, f)) - ref));
        }
    }
    const BiquadDesign shelves[] = {eq::LowShelf(W(40), 9.0, W(18000)), eq::HighShelf(W(12000), -7.0, W(18000))};
    for(const BiquadDesign& d : shelves)
    {
        std::vector<float> h = run::Impulse(1 << 15);
        Svf1State          s;
        ProcessBlock(ToSvf1(d), s, h.data(), int(h.size()));
        for(double f : measure::LogFreqs(20, 20000, 80))
            worst = std::fmax(worst, std::fabs(Db(measure::DftAt(h, f)) - Db(d.Response(W(f)))));
    }
    METRIC("worst |float SVF impulse - double design| = %.5f dB", worst);
    CHECK(worst < 0.005);
}

TEST(svf_holds_low_corners_that_direct_form_loses)
{
    // A 5 Hz Butterworth high-pass: float direct form vs float SVF, against the design.
    const BiquadDesign d = rbj::Highpass(W(5), eq::kButterQ);
    double             err_df = 0, err_svf = 0;
    for(double f : {5.0, 10.0, 20.0, 40.0})
    {
        const double ref = Db(d.Response(W(f)));
        err_df           = std::fmax(err_df, std::fabs(Db(Response(d.ToFloat(), W(f))) - ref));
        err_svf          = std::fmax(err_svf, std::fabs(Db(Response(ToSvf2(d), W(f))) - ref));
    }
    METRIC("5 Hz HPF, float coefficients: direct form off by %.3f dB, SVF by %.6f dB", err_df, err_svf);
    CHECK(err_svf < 0.001);
    CHECK(err_df > 10 * err_svf);
}

TEST(svf_ramps_between_random_designs_stay_bounded)
{
    std::mt19937                           rng(2);
    std::uniform_real_distribution<double> uf(std::log(3.0), std::log(20000.0)), uq(-1.5, 2.0), ug(-12, 12);
    std::normal_distribution<float>        noise(0.0f, 0.3f);
    Svf2State                              s;
    Svf2Coefs                              prev;
    std::vector<float>                     buf(48);
    double                                 peak = 0;
    for(int block = 0; block < 6000; ++block)
    {
        const double w = W(std::exp(uf(rng))), q = std::exp(uq(rng));
        Svf2Coefs    next;
        switch(block % 4)
        {
            case 0: next = ToSvf2(rbj::Lowpass(w, q)); break;
            case 1: next = ToSvf2(rbj::Highpass(w, q)); break;
            case 2: next = ToSvf2(rbj::Allpass(w, q)); break;
            default: next = ToSvf2(eq::MatchedPeak(std::fmin(w, W(8000)), ug(rng), std::fmin(q, 4.0), W(18000))); break;
        }
        for(float& v : buf)
            v = noise(rng);
        ProcessRamp(prev, next, s, buf.data(), int(buf.size()));
        prev = next;
        for(float v : buf)
            peak = std::fmax(peak, std::fabs(double(v)));
    }
    METRIC("peak output over 6000 random ramps = %.1f (input rms 0.3)", peak);
    CHECK(std::isfinite(peak) && peak < 100.0);
}
