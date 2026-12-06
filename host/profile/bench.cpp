// Pollen: the per-stage CPU workload built for the Cortex-M7 (arm-none-eabi-g++, the
// firmware's flags), with no startup code: host/profile/cpu_emu.py loads it into Unicorn
// and calls these functions directly, counting instructions per call.
#include <new>
#include "host/presets.h"
#include "host/profile/stages.h"

namespace
{
alignas(profile::Workload) unsigned char storage[sizeof(profile::Workload)];
profile::Workload* w = nullptr;
} // namespace

extern "C"
{
    // Turns the FPU on (CPACR CP10/CP11 full access), as the firmware's startup does.
    void bench_fpu_on()
    {
        volatile unsigned* cpacr = reinterpret_cast<volatile unsigned*>(0xE000ED88u);
        *cpacr |= 0xFu << 20;
        __asm__ volatile("dsb\n isb" ::: "memory");
    }

    int bench_num_presets()
    {
        int n;
        host::Presets(&n);
        return n;
    }

    const char* bench_preset_name(int i)
    {
        int n;
        return host::Presets(&n)[i].name;
    }

    void bench_init(int preset, int moving)
    {
        int n;
        const host::Preset* p = host::Presets(&n);
        w                     = new(storage) profile::Workload;
        w->Init(p[preset].make());
        w->moving = moving != 0;
    }

    void bench_run(int stage) { w->Run(stage); }

    int bench_engine_latency() { return w->engine.Latency(); }

    // A float sample of the engine's output, to check the emulated maths is sane.
    float bench_out(int i) { return w->ol[i]; }

    // Double-precision sanity check (the designs run in double on the FPv5-D16).
    double bench_double_check(double x) { return x * 1.5 + 0.25; }
}
