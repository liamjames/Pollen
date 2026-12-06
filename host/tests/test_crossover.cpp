// Crossover: the three bands sum flat, LR4 band shapes, click-free corner moves.
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen::dsp;
using measure::Db;

TEST(crossover_bands_sum_flat)
{
    const std::vector<double> freqs = measure::LogFreqs(20, 20000, 240);
    double                    worst = 0, wl = 0, wh = 0;
    for(float lo : {60.0f, 120.0f, 250.0f, 500.0f})
        for(float hi : {1000.0f, 2500.0f, 5000.0f, 10000.0f})
        {
            Crossover xo;
            xo.Init();
            xo.SetTarget(lo, hi);
            xo.Snap();
            const std::vector<float> sum = run::Crossover(xo, run::Impulse(1 << 15)).Sum();
            for(double f : freqs)
            {
                const double e = std::fabs(Db(measure::DftAt(sum, f)));
                if(e > worst)
                    worst = e, wl = lo, wh = hi;
            }
        }
    METRIC("worst |sum| deviation, 20 Hz-20 kHz, 16 settings = %.5f dB (at %g / %g Hz)", worst, wl, wh);
    CHECK(worst < 0.1);
}

TEST(crossover_sum_is_the_two_allpasses)
{
    // Phase as well as magnitude: the sum equals AP(f_lo) . AP(f_hi).
    Crossover xo;
    xo.Init();
    xo.SetTarget(150, 3000);
    xo.Snap();
    const std::vector<float> sum = run::Crossover(xo, run::Impulse(1 << 15)).Sum();
    const BiquadDesign       ap_lo = rbj::Allpass(2 * kPiD * 150 / 48000, crossover::kQ);
    const BiquadDesign       ap_hi = rbj::Allpass(2 * kPiD * 3000 / 48000, crossover::kQ);
    double                   worst = 0;
    for(double f : measure::LogFreqs(20, 20000, 120))
    {
        const auto w = 2 * kPiD * f / 48000;
        worst        = std::fmax(worst, std::abs(measure::DftAt(sum, f) - ap_lo.Response(w) * ap_hi.Response(w)));
    }
    METRIC("worst |sum - AP_lo.AP_hi| = %.2e (linear)", worst);
    CHECK(worst < 1e-3);
}

TEST(crossover_bands_are_lr4)
{
    Crossover xo;
    xo.Init();
    xo.SetTarget(200, 4000);
    xo.Snap();
    const run::Bands b = run::Crossover(xo, run::Impulse(1 << 15));
    const double     low_at_lo = Db(measure::DftAt(b.low, 200)), mid_at_lo = Db(measure::DftAt(b.mid, 200));
    const double     mid_at_hi = Db(measure::DftAt(b.mid, 4000)), high_at_hi = Db(measure::DftAt(b.high, 4000));
    const double     low_2oct = Db(measure::DftAt(b.low, 800)), high_2oct = Db(measure::DftAt(b.high, 1000));
    const double     mid_pass = Db(measure::DftAt(b.mid, 900));
    METRIC("at 200 Hz: low %.2f, mid %.2f dB; at 4 kHz: mid %.2f, high %.2f dB", low_at_lo, mid_at_lo, mid_at_hi, high_at_hi);
    METRIC("two octaves out: low at 800 Hz %.1f dB, high at 1 kHz %.1f dB; mid at 900 Hz %.2f dB", low_2oct, high_2oct, mid_pass);
    CHECK(std::fabs(low_at_lo + 6.02) < 0.1);
    CHECK(std::fabs(high_at_hi + 6.02) < 0.1);
    CHECK(std::fabs(mid_at_lo + 6.02) < 0.2); // the mid band also carries LP(f_hi), slightly
    CHECK(std::fabs(mid_at_hi + 6.02) < 0.2);
    CHECK(low_2oct < -40 && high_2oct < -40);
    CHECK(std::fabs(mid_pass) < 0.1);
}

TEST(crossover_corner_moves_are_click_free)
{
    struct Move
    {
        const char* name;
        double      tone;
        float       lo0, hi0, lo1, hi1;
    };
    const Move moves[] = {{"low split 60 -> 500 Hz across a 150 Hz tone", 150, 60, 2500, 500, 2500},
                          {"high split 10 kHz -> 1 kHz, 300 Hz tone", 300, 120, 10000, 120, 1000},
                          {"both splits at once", 200, 500, 1000, 60, 10000}};
    for(const Move& m : moves)
    {
        double residual[3];
        for(int band = 0; band < 3; ++band)
        {
            Crossover xo;
            xo.Init();
            xo.SetTarget(m.lo0, m.hi0);
            xo.Snap();
            const run::Bands b = run::Crossover(xo, run::SoftTone(m.tone, 0.5, 48000), [&](int block) {
                if(block == 200)
                    xo.SetTarget(m.lo1, m.hi1);
            });
            const std::vector<float>& y = band == 0 ? b.low : band == 1 ? b.mid : b.high;
            residual[band]              = Db(measure::Peak(run::ClickResidual(y), 2400) / 0.5);
        }
        METRIC("%-46s residual low %6.1f, mid %6.1f, high %6.1f dB", m.name, residual[0], residual[1], residual[2]);
        for(double r : residual)
            CHECK_MSG(r < -80.0, "%s: %.1f dB", m.name, r);
    }
}
