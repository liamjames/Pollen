#!/usr/bin/env python3
"""Feasibility probe for docs/plans/MATCH.md: can a reference predict the LIMIT and COMP knobs?

Renders the corpus's mix through GLUE and LOUD at a range of LIMIT drives (and the limiter's input, with it
bypassed), then compares the rendered peak-to-loudness ratio (PLR) with a cheap model of the limiter run on
its input: 5 ms windows of peak and power, gain reduction where the peak passes the ceiling, smoothed by the
release. The model is anchored at the drive "now" and asked for the drives up to 8 dB either side. Also
prints how COMP's drive moves a fast (50 ms in 1 s) level spread, which turns out not to be monotonic.

    make render && python3 tools/make_corpus.py build/corpus && python3 tools/match_probe.py [work_dir]

Needs numpy and scipy.
"""
import os
import subprocess
import sys

import numpy as np
from scipy.io import wavfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RENDER = os.path.join(ROOT, "build", "host", "render")
CORPUS = os.path.join(ROOT, "build", "corpus")
DRIVES = (0, 4, 8, 12, 16, 20, 24, 30)
CEILING = {"glue": -1.0, "loud": -0.5}  # core/presets.h
RELEASE_MS = 76.0  # LIMIT RELEASE's default


def render(src, dst, preset, *kv):
    if not os.path.exists(dst):
        subprocess.run([RENDER, src, dst, "--preset", preset, *kv], check=True, stdout=subprocess.DEVNULL)


def load(p):
    _, x = wavfile.read(p)
    x = x.astype(np.float64)
    peak = np.abs(x).max()
    if peak > 2:
        x /= 32768.0 if peak < 40000 else 2.0 ** 31
    return x


def plr(x):
    loud = 10 * np.log10(np.mean(x ** 2) + 1e-12)
    return 20 * np.log10(np.abs(x).max()) - loud


def model_plr(x, sr, d, ceil_db):
    w = int(0.005 * sr)
    k = len(x) // w
    blk = x[: k * w].reshape(k, w, 2)
    p = 20 * np.log10(np.max(np.abs(blk), axis=(1, 2)) + 1e-12)
    pw = np.mean(blk ** 2, axis=(1, 2))
    gr = np.maximum(0, p + d - ceil_db)
    a = np.exp(-w / sr / (RELEASE_MS / 1000.0))
    env, e = np.zeros_like(gr), 0.0
    for i, g in enumerate(gr):
        e = max(g, e * a)
        env[i] = e
    loud = 10 * np.log10(np.mean(pw * 10 ** ((d - env) / 10)) + 1e-12)
    top = min(20 * np.log10(np.abs(x).max()) + d, ceil_db)  # peaks under the ceiling stay where they are
    return top - loud


def fast_spread(x, sr):
    pw = np.mean(x ** 2, axis=1)
    n = int(0.05 * sr)
    k = len(pw) // n
    s = 10 * np.log10(np.mean(pw[: k * n].reshape(k, n), axis=1) + 1e-12)
    kk = len(s) // 20
    s = s[: kk * 20].reshape(kk, 20)
    dev = s - 10 * np.log10(np.mean(10 ** (s / 10), axis=1, keepdims=True))
    return np.percentile(dev, 95) - np.percentile(dev, 10)


def main():
    work = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "match_probe")
    os.makedirs(work, exist_ok=True)
    mix = os.path.join(CORPUS, "mix.wav")
    sr = wavfile.read(mix)[0]
    for preset, ceil_db in CEILING.items():
        src = os.path.join(work, f"in_{preset}.wav")
        render(mix, src, preset, "limit.bypass=on")
        xi = load(src)
        meas, pred = {}, {}
        for d in DRIVES:
            out = os.path.join(work, f"out_{preset}_{d}.wav")
            render(mix, out, preset, f"limit.drive={d}")
            meas[d], pred[d] = plr(load(out)), model_plr(xi, sr, d, ceil_db)
        print(preset.upper(), "rendered PLR:", " ".join("%d:%.1f" % (d, meas[d]) for d in DRIVES))
        for now in (4, 8, 16):
            err = max(abs(pred[d] + meas[now] - pred[now] - meas[d]) for d in DRIVES if abs(d - now) <= 8)
            print("METRIC match_limit_plr_err_%s_at_%d %.2f dB (anchored, +-8 dB of drive)" % (preset, now, err))
    for name in ("mix", "drums"):
        row = []
        for d in (0, 6, 12, 18, 24, 36):
            out = os.path.join(work, f"comp_{name}_{d}.wav")
            render(os.path.join(CORPUS, name + ".wav"), out, "glue", f"comp.drive={d}", "limit.bypass=on")
            row.append("%d:%.1f" % (d, fast_spread(load(out), sr)))
        print("GLUE", name, "50 ms spread (dB) by COMP drive:", " ".join(row))


if __name__ == "__main__":
    main()
