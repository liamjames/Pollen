# Design the saturator's droop correction (dsp/master/saturator.h, sat::kComp).
# The curve runs at 4x with first-order ADAA plus one more 2-sample average, so small
# signals see cos^2(pi f / (4 fs)). This fits a zero-phase 7-tap FIR at fs to the inverse
# (least squares, 0-20.5 kHz at 48 kHz) and prints the taps and the residual to 20 kHz.
import numpy as np
w = np.linspace(0, 2 * np.pi * 20500 / 48000, 800)
A = np.column_stack([np.ones_like(w)] + [2 * np.cos(k * w) for k in (1, 2, 3)])
c = np.linalg.lstsq(A, 1 / np.cos(w / 8) ** 2, rcond=None)[0]
wf = np.linspace(0, 2 * np.pi * 20000 / 48000, 2000)
Af = np.column_stack([np.ones_like(wf)] + [2 * np.cos(k * wf) for k in (1, 2, 3)])
print("max error to 20 kHz: %.4f dB" % np.max(np.abs(20 * np.log10((Af @ c) * np.cos(wf / 8) ** 2))))
print(", ".join("%.9gf" % t for t in list(c[:0:-1]) + [c[0]] + list(c[1:])))
