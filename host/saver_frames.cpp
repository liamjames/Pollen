// Pollen host: the screen saver's frames (ui/saver.h), raw, for tools/saver_gif.py.
//
//   saver_frames START_MS LENGTH_MS STEP_MS > frames.raw
//
// One byte a pixel (0 or 1), 128 x 32 a frame, row by row.
#include <cstdio>
#include <cstdlib>
#include "ui/saver.h"

using namespace pollen::ui;

int main(int argc, char** argv)
{
    const uint32_t start = argc > 1 ? static_cast<uint32_t>(std::atol(argv[1])) : 0;
    const uint32_t len   = argc > 2 ? static_cast<uint32_t>(std::atol(argv[2])) : 30000;
    const uint32_t step  = argc > 3 ? static_cast<uint32_t>(std::atol(argv[3])) : saver::kFrameMs;
    for(uint32_t ms = start; ms < start + len; ms += step)
    {
        Canvas c;
        saver::Draw(c, ms);
        unsigned char row[kWidth];
        for(int y = 0; y < kHeight; ++y)
        {
            for(int x = 0; x < kWidth; ++x)
                row[x] = c.Get(x, y) ? 1 : 0;
            std::fwrite(row, 1, kWidth, stdout);
        }
    }
    return 0;
}
