// WIDTH (dsp/master/width.h, TARGETS.md K8): the side's gain, exact at its stops,
// untouched at 100%, and click-free when the knob jumps.
#include <cmath>
#include <vector>

#include "dsp/master/width.h"
#include "measure.h"
#include "run.h"
#include "test.h"

using namespace pollen::dsp;

namespace
{
// A stereo pair with a mid tone and a different side tone.
void Pair(std::vector<float>& l, std::vector<float>& r, int n)
{
    l.resize(size_t(n));
    r.resize(size_t(n));
    for(int i = 0; i < n; ++i)
    {
        const double t = i / 48000.0, m = 0.4 * std::sin(2 * kPiD * 220 * t), s = 0.2 * std::sin(2 * kPiD * 330 * t);
        l[size_t(i)]   = float(m + s);
        r[size_t(i)]   = float(m - s);
    }
}

void Run(Width& w, std::vector<float>& l, std::vector<float>& r, float set_at_half = -1.0f)
{
    for(size_t i = 0; i < l.size(); i += 48)
    {
        if(set_at_half >= 0.0f && i == l.size() / 2 / 48 * 48)
            w.Set(set_at_half);
        w.Process(&l[i], &r[i], int(std::min<size_t>(48, l.size() - i)));
    }
}
} // namespace

TEST(width_scales_the_side_only)
{
    std::vector<float> l0, r0;
    Pair(l0, r0, 4800);
    double worst = 0.0;
    for(float g : {0.0f, 0.5f, 1.0f, 2.0f})
    {
        Width w;
        w.Init();
        w.Set(g);
        w.Snap();
        std::vector<float> l = l0, r = r0;
        Run(w, l, r);
        for(size_t i = 0; i < l.size(); ++i)
        {
            const double m = 0.5 * (double(l0[i]) + r0[i]), s = 0.5 * (double(l0[i]) - r0[i]);
            worst          = std::fmax(worst, std::fabs(l[i] - (m + g * s)));
            worst          = std::fmax(worst, std::fabs(r[i] - (m - g * s)));
        }
        if(g == 1.0f)
            CHECK(l == l0 && r == r0); // 100%: bit for bit
    }
    METRIC("width: worst error against mid +- w side %.2e (0, 50, 100, 200%%)", worst);
    CHECK(worst < 1e-6);
}

TEST(width_moves_are_click_free)
{
    std::vector<float> l0, r0;
    Pair(l0, r0, 48000);
    double worst = 0.0;
    for(float to : {0.0f, 2.0f})
    {
        Width w;
        w.Init();
        w.Set(1.0f);
        w.Snap();
        std::vector<float> l = l0, r = r0;
        Run(w, l, r, to);
        worst = std::fmax(worst, measure::Peak(run::ClickResidual(l), 4800));
    }
    const double plain = measure::Peak(run::ClickResidual(l0), 4800);
    METRIC("width: jumps 100->0%% and 100->200%%: residual above 6 kHz %.1f dBFS (still: %.1f)", measure::Db(worst),
           measure::Db(plain));
    CHECK(measure::Db(worst) < -90.0);
}
