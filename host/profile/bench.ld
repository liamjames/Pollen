/* Everything in AXI SRAM, as BOOT_SRAM will run it; the stack in DTCM. No startup code:
   cpu_emu.py loads the segments and calls functions directly. */
MEMORY
{
    SRAM (rwx) : ORIGIN = 0x24000000, LENGTH = 512K
    DTCM (rw)  : ORIGIN = 0x20000000, LENGTH = 128K
}
ENTRY(bench_init)
/* the entry points cpu_emu.py calls */
EXTERN(bench_fpu_on bench_num_presets bench_preset_name bench_run bench_engine_latency bench_out bench_double_check bench_spectrum_frame bench_spectrum_frame_cmsis)
SECTIONS
{
    .text : { *(.text*) *(.rodata*) KEEP(*(.init)) KEEP(*(.fini)) } > SRAM
    .ARM.exidx : { *(.ARM.exidx*) } > SRAM
    .data : { *(.data*) } > SRAM
    .bss (NOLOAD) : { __bss_start__ = .; *(.bss*) *(COMMON) __bss_end__ = .; } > SRAM
    end = .;
    _end = .;
    __end__ = .;
    __stack = ORIGIN(DTCM) + LENGTH(DTCM);
}
