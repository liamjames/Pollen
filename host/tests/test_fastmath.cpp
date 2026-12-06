// Fast log2 / exp2 against the library, over the range the gain computers use.
#include <cmath>
#include "dsp/util/fastmath.h"
#include "test.h"

using namespace pollen::dsp;

TEST(fastmath_db_conversions_are_accurate)
{
    double worst_db = 0, worst_lin = 0;
    for(int i = 0; i <= 200000; ++i)
    {
        const double db = -180.0 + 210.0 * i / 200000.0; // -180..+30 dB
        const float  x  = float(std::pow(10.0, db / 20.0));
        worst_db        = std::fmax(worst_db, std::fabs(double(FastLinToDb(x)) - 20.0 * std::log10(double(x))));
        const double g  = double(FastDbToLin(float(db)));
        worst_lin       = std::fmax(worst_lin, std::fabs(20.0 * std::log10(g) - db));
    }
    METRIC("FastLinToDb worst error %.2e dB, FastDbToLin worst error %.2e dB (-180..+30 dB)", worst_db, worst_lin);
    CHECK(worst_db < 2e-4);
    CHECK(worst_lin < 1e-4);
    CHECK(FastLinToDb(0.0f) < -179.0f);
    CHECK(FastDbToLin(-1000.0f) >= 0.0f && FastDbToLin(-1000.0f) < 1e-30f);
}
