// Pollen host: time each block of the chain on this computer. A sanity check of the
// relative costs, not a measure of the module (see cpu_emu.py for the Cortex-M7 count).
//
//   build/host/cpu_host        (make cpu-host)
#include <algorithm>
#include <chrono>
#include <cstdio>
#include "host/presets.h"
#include "host/profile/stages.h"

int main()
{
    using clock = std::chrono::steady_clock;
    const char* presets[] = {"vca", "fet", "opto", "worst"};
    std::printf("Time per 48-sample block (1 ms of audio) on this computer, best of 5 runs of 4000 blocks.\n");
    std::printf("%-8s %-7s", "preset", "params");
    for(int s = 0; s < profile::kNumStages; ++s)
        std::printf(" %15s", profile::StageName(s));
    std::printf("\n");
    for(const char* name : presets)
        for(int moving = 0; moving < 2; ++moving)
        {
            std::printf("%-8s %-7s", name, moving ? "moving" : "still");
            for(int s = 0; s < profile::kNumStages; ++s)
            {
                static profile::Workload w; // large: keep it off the stack
                w.Init(host::FindPreset(name)->make());
                w.moving = moving != 0;
                for(int i = 0; i < 1000; ++i)
                    w.Run(s);
                double best = 1e30;
                for(int rep = 0; rep < 5; ++rep)
                {
                    const auto t0 = clock::now();
                    for(int i = 0; i < 4000; ++i)
                        w.Run(s);
                    const double us = std::chrono::duration<double, std::micro>(clock::now() - t0).count() / 4000.0;
                    best            = std::min(best, us);
                }
                std::printf(" %8.2f us %4.1f%%", best, best / 10.0);
            }
            std::printf("\n");
        }
    std::printf("(%% = share of the 1 ms a block lasts, on one core of this computer.)\n");
    return 0;
}
