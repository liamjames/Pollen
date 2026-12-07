@ Pollen: start-up for host/arm/engine_check.cpp on QEMU's mps2-an500 (Cortex-M7).
@ The firmware's FPU set-up (CP10/CP11 on, flush-to-zero in FPSCR and in FPDSCR for
@ interrupts, as app/audio.cpp does), then newlib's rdimon crt0 (_start), which sets up
@ the C library over semihosting and calls main().
.syntax unified
.thumb

.section .vectors,"a"
.word 0x00400000        @ initial stack: the top of the 4 MB RAM
.word reset + 1
.rept 14
.word hang + 1
.endr

.text
.global reset
.thumb_func
reset:
    ldr  r0, =0xE000ED88    @ CPACR: CP10 and CP11 full access
    ldr  r1, [r0]
    orr  r1, r1, #0xF00000
    str  r1, [r0]
    dsb
    isb
    ldr  r0, =0xE000EF3C    @ FPDSCR: FZ
    ldr  r1, [r0]
    orr  r1, r1, #0x01000000
    str  r1, [r0]
    vmrs r1, fpscr          @ FPSCR: FZ
    orr  r1, r1, #0x01000000
    vmsr fpscr, r1
    b    _start

.thumb_func
hang:
    b    hang

@ No crti/crtn with -nostartfiles: newlib's __libc_init_array calls these.
.global _init
.global _fini
.thumb_func
_init:
    bx   lr
.thumb_func
_fini:
    bx   lr
.ltorg
