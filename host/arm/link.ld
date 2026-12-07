/* Pollen: host/arm/engine_check.cpp on QEMU's mps2-an500: everything in its 4 MB of RAM at 0. */
MEMORY { RAM (rwx) : ORIGIN = 0x0, LENGTH = 4M }
ENTRY(reset)
SECTIONS
{
    .text : {
        KEEP(*(.vectors))
        *(.text*) *(.rodata*)
        . = ALIGN(4);
        __preinit_array_start = .; KEEP(*(.preinit_array)) __preinit_array_end = .;
        __init_array_start = .;    KEEP(*(.init_array*))   __init_array_end = .;
        __fini_array_start = .;    KEEP(*(.fini_array*))   __fini_array_end = .;
    } > RAM
    .ARM.exidx : { *(.ARM.exidx*) } > RAM
    .data : { *(.data*) } > RAM
    .bss : { __bss_start__ = .; *(.bss*) *(COMMON) __bss_end__ = .; } > RAM
    end = .; _end = .; __end__ = .;   /* the heap starts here */
}
