"""Count Cortex-M7 instructions per 48-sample block, per stage of the chain.

    python3 host/profile/cpu_emu.py build/arm/bench.elf      (make cpu-emu)

Needs `pip install unicorn pyelftools`. Loads the bench (host/profile/bench.cpp, built with
the firmware's compiler flags) into Unicorn as a Cortex-M7 and calls its stages, counting
the instructions each 48-sample block executes: KALI SMASH's tools/boot_emu.py approach.

Unicorn's M7 has single-precision floating point only, so the bench is built with
-mfpu=fpv5-sp-d16 and does double precision in software (libgcc's __aeabi_d* helpers).
Only the filter designs use double, and only while a parameter moves. The count
replaces each call to a helper with one instruction, as the module's FPv5-D16 does
these in hardware (a few cycles each; ddiv/dsqrt more). Both counts are printed where
they differ.

Instructions are not cycles. To turn them into a CPU estimate this uses KALI SMASH's one
hardware calibration point: 195k instructions per block in the emulator read 65% on the
module, about 1.6 cycles per instruction at 480 MHz. The real figures come from the DWT
cycle counter on the module (M3).
"""
import struct
import subprocess
import sys

from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_BLOCK, UcError
from unicorn.arm_const import (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_S0,
                               UC_ARM_REG_D0, UC_CPU_ARM_CORTEX_M7)

STAGES = ['EQ', '3-band comp', 'saturator (4x)', 'limiter', 'glitch (playing)', 'whole engine', 'engine + glitch']
ENGINE = STAGES.index('whole engine')
CPI = 1.6            # cycles per emulated instruction, from KALI SMASH on hardware
CYCLES = 480_000     # per 1 ms block at 480 MHz
WARMUP, MEASURE = 60, 60
STOP = 0x2407FF00    # return address: the emulation stops when it gets here


class Bench:
    def __init__(self, path):
        self.uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        try:
            self.uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
        except Exception:
            pass
        for base, size in [(0x24000000, 0x80000), (0x20000000, 0x20000), (0xE0000000, 0x100000)]:
            self.uc.mem_map(base, size)
        self.syms = {}
        self.funcs = []
        with open(path, 'rb') as f:
            elf = ELFFile(f)
            for seg in elf.iter_segments():
                if seg['p_type'] == 'PT_LOAD' and seg['p_filesz']:
                    self.uc.mem_write(seg['p_paddr'], seg.data())
            for s in elf.get_section_by_name('.symtab').iter_symbols():
                if s['st_info']['type'] == 'STT_FUNC' and s['st_size']:
                    self.syms[s.name] = s['st_value'] & ~1
                    self.funcs.append((s['st_value'] & ~1, s['st_size'], s.name))
        self.funcs.sort()
        self.count = 0
        self.divsqrt = 0
        self.soft = 0       # instructions inside the soft-double helpers
        self.soft_calls = 0
        self.soft_entry = {a for a, _, nm in self.funcs if self._is_soft(nm)}
        self.per_func = {}
        self.block_cache = {}
        self.uc.hook_add(UC_HOOK_BLOCK, self._on_block)

    # Helpers that are one FPv5-D16 instruction on the module. Not the 64-bit integer
    # conversions (__aeabi_l2d, __aeabi_d2lz, ...): those are software there too.
    SOFT = {'__aeabi_dadd', '__aeabi_dsub', '__aeabi_drsub', '__aeabi_dmul', '__aeabi_ddiv', '__aeabi_f2d',
            '__aeabi_d2f', '__aeabi_i2d', '__aeabi_ui2d', '__aeabi_d2iz', '__aeabi_d2uiz', '__aeabi_dcmpeq',
            '__aeabi_dcmplt', '__aeabi_dcmple', '__aeabi_dcmpgt', '__aeabi_dcmpge', '__aeabi_dcmpun',
            '__aeabi_cdcmple', '__aeabi_cdrcmple', '__aeabi_cdcmpeq', '__adddf3', '__subdf3', '__muldf3', '__divdf3',
            '__extendsfdf2', '__truncdfsf2', '__floatsidf', '__floatunsidf', '__fixdfsi', '__fixunsdfsi', '__eqdf2',
            '__nedf2', '__ltdf2', '__ledf2', '__gtdf2', '__gedf2', '__unorddf2', '__cmpdf2', '__ieee754_sqrt', 'sqrt',
            'fabs'}

    @classmethod
    def _is_soft(cls, name):
        return name in cls.SOFT

    def _decode(self, addr, size):
        """Instructions in a basic block, and how many are VDIV/VSQRT (14-cycle ops)."""
        code = bytes(self.uc.mem_read(addr, size))
        n = ds = i = 0
        while i + 1 < len(code):
            hw = struct.unpack_from('<H', code, i)[0]
            if (hw >> 11) in (0b11101, 0b11110, 0b11111) and i + 3 < len(code):
                hw2 = struct.unpack_from('<H', code, i + 2)[0]
                if (hw & 0xFFB0) == 0xEE80 and (hw2 & 0x0E50) == 0x0A00:      # VDIV
                    ds += 1
                elif (hw & 0xFFBF) == 0xEEB1 and (hw2 & 0x0ED0) == 0x0AC0:    # VSQRT
                    ds += 1
                i += 4
            else:
                i += 2
            n += 1
        return n, ds, self._func_at(addr)

    def _func_at(self, addr):
        lo, hi = 0, len(self.funcs)
        while lo < hi:
            mid = (lo + hi) // 2
            if self.funcs[mid][0] <= addr:
                lo = mid + 1
            else:
                hi = mid
        if lo and addr < self.funcs[lo - 1][0] + self.funcs[lo - 1][1]:
            return self.funcs[lo - 1][2]
        return '?'

    def _on_block(self, uc, addr, size, _):
        key = (addr, size)
        info = self.block_cache.get(key)
        if info is None:
            info = self.block_cache[key] = self._decode(addr, size)
        self.count += info[0]
        self.divsqrt += info[1]
        if self._is_soft(info[2]):
            self.soft += info[0]
            if addr in self.soft_entry:
                self.soft_calls += 1
        self.per_func[info[2]] = self.per_func.get(info[2], 0) + info[0]

    def call(self, name, *args, ret='int'):
        uc = self.uc
        for reg, v in zip([UC_ARM_REG_R0, UC_ARM_REG_R1], args):
            uc.reg_write(reg, v & 0xFFFFFFFF)
        uc.reg_write(UC_ARM_REG_SP, 0x20020000)
        uc.reg_write(UC_ARM_REG_LR, STOP | 1)
        self.count = self.divsqrt = self.soft = self.soft_calls = 0
        uc.emu_start(self.syms[name] | 1, STOP, count=50_000_000)
        if ret == 'float':
            return struct.unpack('<f', struct.pack('<I', uc.reg_read(UC_ARM_REG_S0) & 0xFFFFFFFF))[0]
        if ret == 'double':
            return struct.unpack('<d', struct.pack('<Q', uc.reg_read(UC_ARM_REG_D0)))[0]
        v = uc.reg_read(UC_ARM_REG_R0)
        return v - (1 << 32) if v >= 1 << 31 else v

    def string(self, addr):
        out = b''
        while True:
            c = bytes(self.uc.mem_read(addr + len(out), 1))
            if c == b'\0':
                return out.decode()
            out += c


def main():
    b = Bench(sys.argv[1] if len(sys.argv) > 1 else 'build/arm/bench.elf')
    b.call('bench_fpu_on')
    b.uc.reg_write(UC_ARM_REG_D0, struct.unpack('<Q', struct.pack('<d', 2.0))[0])
    dcheck = b.call('bench_double_check', ret='double')
    if dcheck != 3.25:
        sys.exit('double-precision maths is wrong in the emulator (2 x 1.5 + 0.25 = %r)' % dcheck)
    presets = {b.string(b.call('bench_preset_name', i)): i for i in range(b.call('bench_num_presets'))}
    print('Cortex-M7 (Unicorn), instructions per 48-sample block: mean over %d blocks after %d to settle; '
          'max in brackets.' % (MEASURE, WARMUP))
    print('CPU estimate = instructions x %.1f cycles / %d cycles per block.\n' % (CPI, CYCLES))
    print('%-7s %-7s' % ('preset', 'params') + ''.join(' %22s' % s for s in STAGES))
    engine_funcs = {}
    soft_rows = []
    for name in ['vca', 'fet', 'opto', 'worst']:
        for moving in (0, 1):
            row = '%-7s %-7s' % (name, 'moving' if moving else 'still')
            for stage in range(len(STAGES)):
                b.call('bench_init', presets[name], moving)
                for _ in range(WARMUP):
                    b.call('bench_run', stage)
                counts, raw, ds = [], [], 0
                if name == 'worst' and stage == ENGINE:
                    b.per_func = {}
                for _ in range(MEASURE):
                    b.call('bench_run', stage)
                    counts.append(b.count - b.soft + b.soft_calls)
                    raw.append(b.count)
                    ds += b.divsqrt
                if name == 'worst' and stage == ENGINE:
                    engine_funcs[moving] = dict(b.per_func)
                mean = sum(counts) / len(counts)
                row += ' %6.1fk (%5.1fk) %4.0f%%' % (mean / 1000, max(counts) / 1000, 100 * mean * CPI / CYCLES)
                if sum(raw) != sum(counts):
                    soft_rows.append('%s %s %s: %.1fk raw (max %.1fk), %.1fk with hardware doubles' % (
                        name, 'moving' if moving else 'still', STAGES[stage], sum(raw) / len(raw) / 1000,
                        max(raw) / 1000, mean / 1000))
                if stage >= ENGINE:
                    out = [b.call('bench_out', i, ret='float') for i in range(0, 48, 12)]
                    bad = any(v != v or abs(v) > 4 for v in out)
                    if bad:
                        row += '  OUTPUT NOT SANE %s' % out
            print(row)
    if soft_rows:
        print('\nSoft-double helpers (counted as one instruction per call above):')
        for r in soft_rows:
            print('  ' + r)
    for moving in (0, 1):
        funcs = engine_funcs[moving]
        print('\nWhere the worst case (%s) spends its instructions, whole engine (raw count):'
              % ('moving' if moving else 'still'))
        total = sum(funcs.values())
        top = sorted(funcs.items(), key=lambda kv: -kv[1])[:12]
        try:
            names = subprocess.run(['c++filt'], input='\n'.join(fn for fn, _ in top), capture_output=True,
                                   text=True).stdout.splitlines()
        except OSError:
            names = [fn for fn, _ in top]
        for (fn, n), nm in zip(top, names):
            print('  %5.1f%%  %6.0f per sample  %s' % (100 * n / total, n / MEASURE / 48, nm[:100]))
    print('\nEngine latency: %d samples.' % b.call('bench_engine_latency'))
    for fn, what in (('bench_spectrum_frame', "Pollen's RealFft"), ('bench_spectrum_frame_cmsis', 'CMSIS-DSP')):
        b.call(fn, ret='float')  # Init
        frames = []
        for _ in range(8):
            v = b.call(fn, ret='float')
            frames.append(b.count - b.soft + b.soft_calls)
        per_s = 48000 / 2048
        mean = sum(frames) / len(frames)
        print('Spectrum scope (main loop), %s: %.1fk instructions a frame (max %.1fk), %.1f frames a second: '
              '%.2f%% of the CPU (column 40 reads %.1f dB).' % (what, mean / 1000, max(frames) / 1000, per_s,
                                                              100 * mean * CPI * per_s / (CYCLES * 1000), v))

if __name__ == '__main__':
    try:
        main()
    except UcError as e:
        sys.exit('emulation stopped: %s' % e)
