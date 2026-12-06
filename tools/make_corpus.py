"""Synthetic listening corpus for the M2 renders: drum loop, full mix, sparse synth, vocal.

    python3 tools/make_corpus.py OUT_DIR        (needs numpy and scipy)

Writes four 12 s, 48 kHz, 24-bit stereo WAVs, peaking at -3 dBFS like an unmastered mix.
Everything is synthesised from a fixed seed, so the files are the same on every machine
and nothing here carries anyone's rights. They are stand-ins: the vocal is a formant
synth, not a singer. For the sign-off, also render real material with build/host/render.
"""
import os
import sys
import wave

import numpy as np
from scipy import signal

FS = 48000
DUR = 12.0
N = int(FS * DUR)
rng = np.random.default_rng(2026)
t_all = np.arange(N) / FS


def pan(x, p):
    """Equal-power pan, p in -1..1."""
    a = (p + 1) * np.pi / 4
    return np.stack([x * np.cos(a), x * np.sin(a)])


def place(buf, x, at):
    """Add stereo x (2, n) into buf at sample `at`, clipped to the buffer."""
    n = min(x.shape[1], buf.shape[1] - at)
    if n > 0:
        buf[:, at:at + n] += x[:, :n]


def lp(x, hz, order=2):
    return signal.sosfilt(signal.butter(order, hz, 'low', fs=FS, output='sos'), x)


def hp(x, hz, order=2):
    return signal.sosfilt(signal.butter(order, hz, 'high', fs=FS, output='sos'), x)


def bp(x, lo, hi, order=2):
    return signal.sosfilt(signal.butter(order, [lo, hi], 'band', fs=FS, output='sos'), x)


def room(st, mix=0.12):
    """A small stereo room: a few decaying, filtered early reflections per side."""
    out = st.copy()
    for ch in range(2):
        for k, ms in enumerate([11.3, 17.9, 23.1, 31.7, 41.3, 53.9] if ch == 0 else [13.7, 19.1, 27.3, 35.9, 44.1, 59.3]):
            d = int(ms * FS / 1000)
            g = mix * 0.75 ** k
            out[ch, d:] += g * lp(st[1 - ch if k % 2 else ch, :-d], 6000, 1)
    return out


# ---------------------------------------------------------------- instruments

def kick(n=int(0.45 * FS)):
    t = np.arange(n) / FS
    f = 45 + 95 * np.exp(-t / 0.035)
    ph = 2 * np.pi * np.cumsum(f) / FS
    body = np.sin(ph) * np.exp(-t / 0.22)
    click = hp(rng.standard_normal(n), 2000) * np.exp(-t / 0.003) * 0.3
    return body + click


def snare(n=int(0.35 * FS)):
    t = np.arange(n) / FS
    tone = 0.5 * np.sin(2 * np.pi * 185 * t) * np.exp(-t / 0.05)
    noise = bp(rng.standard_normal(n), 1500, 9000) * np.exp(-t / 0.12)
    return tone + 0.9 * noise


def hat(open_=False):
    n = int((0.3 if open_ else 0.06) * FS)
    t = np.arange(n) / FS
    return hp(rng.standard_normal(n), 7000, 4) * np.exp(-t / (0.12 if open_ else 0.015)) * 0.35


def saw(f, n, detune=0.0):
    t = np.arange(n) / FS
    out = np.zeros(n)
    for d in ([-detune, 0, detune] if detune else [0]):
        ph = (f * (1 + d) * t + rng.random()) % 1.0
        out += 2 * ph - 1
    return out / (3 if detune else 1)


def adsr(n, a, d, s, r):
    a, d, r = int(a * FS), int(d * FS), int(r * FS)
    e = np.full(n, s)
    e[:a] = np.linspace(0, 1, a, endpoint=False)
    e[a:a + d] = np.linspace(1, s, len(e[a:a + d]), endpoint=False)
    if r:
        e[-r:] *= np.linspace(1, 0, r)
    return e


def note_hz(midi):
    return 440.0 * 2 ** ((midi - 69) / 12)


def pluck(f, n):
    """Karplus-Strong string."""
    period = int(round(FS / f))
    buf = rng.uniform(-1, 1, period)
    out = np.zeros(n)
    for i in range(n):
        j = i % period
        v = buf[j]
        out[i] = v
        buf[j] = 0.996 * 0.5 * (v + buf[(j + 1) % period])
    return out


# ---------------------------------------------------------------- tracks

BPM = 108
BEAT = 60 / BPM
STEP = BEAT / 4  # 16ths


def drums():
    st = np.zeros((2, N))
    k, s = kick(), snare()
    for bar in range(int(DUR / (4 * BEAT)) + 1):
        b0 = bar * 4 * BEAT
        for step in range(16):
            at = int((b0 + step * STEP) * FS)
            if at >= N:
                break
            vel = 0.85 + 0.15 * rng.random()
            if step in (0, 6, 10) or (bar % 2 and step == 14):
                place(st, pan(k * vel, 0), at)
            if step in (4, 12):
                place(st, pan(s * vel * 0.8, 0.05), at)
            if step % 2 == 0:
                place(st, pan(hat(step == 14) * vel, 0.35), at)
            elif rng.random() < 0.4:
                place(st, pan(hat() * 0.5 * vel, 0.35), at)
    return room(st)


def bassline():
    st = np.zeros(N)
    roots = [33, 33, 36, 31]  # A1 A1 C2 G1
    for bar in range(int(DUR / (4 * BEAT)) + 1):
        r = roots[bar % 4]
        for step, length in [(0, 3), (3, 3), (6, 2), (8, 4), (12, 2), (14, 2)]:
            at = int((bar * 4 * BEAT + step * STEP) * FS)
            n = int(length * STEP * FS)
            if at >= N:
                break
            x = saw(note_hz(r + (12 if step == 14 else 0)), n)
            x = lp(x, 400 + 900 * np.exp(-np.arange(n) / FS / 0.08).mean(), 2)
            x *= adsr(n, 0.004, 0.1, 0.7, 0.03)
            m = min(n, N - at)
            st[at:at + m] += 0.5 * x[:m]
    return pan(st, 0)


def chords():
    st = np.zeros((2, N))
    prog = [[57, 60, 64], [57, 60, 64], [60, 64, 67], [55, 59, 62]]
    bar_n = int(4 * BEAT * FS)
    for bar in range(int(DUR / (4 * BEAT)) + 1):
        at = bar * bar_n
        if at >= N:
            break
        for i, nt in enumerate(prog[bar % 4]):
            x = lp(saw(note_hz(nt), bar_n, detune=0.004), 2200, 2) * adsr(bar_n, 0.08, 0.3, 0.8, 0.15) * 0.13
            place(st, pan(x, -0.6 + 0.6 * i), at)
    return room(st, 0.2)


def lead():
    st = np.zeros(N)
    mel = [(0, 69, 2), (2, 72, 2), (4, 76, 4), (8, 74, 2), (10, 72, 2), (12, 71, 4)]
    for bar in range(1, int(DUR / (4 * BEAT)) + 1, 2):
        for beat, nt, length in mel:
            at = int((bar * 4 * BEAT + beat * BEAT / 2) * FS)
            n = int(length * BEAT / 2 * FS)
            if at >= N:
                break
            t = np.arange(n) / FS
            f = note_hz(nt) * (1 + 0.004 * np.sin(2 * np.pi * 5.5 * t) * np.minimum(t / 0.3, 1))
            ph = 2 * np.pi * np.cumsum(f) / FS
            x = np.tanh(2.5 * np.sin(ph)) * adsr(n, 0.01, 0.1, 0.6, 0.05) * 0.12
            m = min(n, N - at)
            st[at:at + m] += x[:m]
    return room(pan(lp(st, 5000), 0.2), 0.25)


def full_mix():
    return drums() * 0.8 + bassline() + chords() + lead()


def sparse_synth():
    """Plucks with long gaps and a ping-pong echo: wide dynamic range, lots of decay."""
    st = np.zeros((2, N))
    notes = [64, 67, 71, 74, 76, 79, 71, 69]
    at_s = 0.3
    i = 0
    while at_s < DUR - 0.5:
        f = note_hz(notes[i % len(notes)])
        n = int(2.0 * FS)
        x = lp(pluck(f, n), 3500, 1) * (0.6 + 0.4 * rng.random())
        place(st, pan(x, -0.4 + 0.8 * rng.random()), int(at_s * FS))
        at_s += [0.6, 1.4, 0.3, 2.1][i % 4]
        i += 1
    d = int(0.375 * FS)
    out = st.copy()
    echo = np.zeros((2, N))
    echo[0, d:] = st[1, :-d] * 0.45
    echo[1, 2 * d:] = st[0, :-2 * d] * 0.3
    out += lp(echo, 2500, 1)
    pad = lp(saw(note_hz(40), N, detune=0.003), 300, 2) * 0.05 * (0.5 + 0.5 * np.sin(2 * np.pi * t_all / 6))
    return room(out + pan(pad, 0), 0.25)


# Formant centres and bandwidths (Hz) for a few vowels (adult male, after Peterson & Barney).
VOWELS = {
    'a': [(730, 90), (1090, 110), (2440, 170)],
    'e': [(530, 60), (1840, 100), (2480, 150)],
    'i': [(270, 60), (2290, 100), (3010, 150)],
    'o': [(570, 70), (840, 80), (2410, 160)],
    'u': [(300, 60), (870, 80), (2240, 140)],
}


def vocal():
    """A sung phrase: glottal pulses through vowel formants, with sibilants and breaths."""
    phrase = [  # (start s, dur s, midi, vowel, consonant before)
        (0.4, 0.5, 57, 'a', 's'), (0.95, 0.35, 59, 'e', ''), (1.35, 0.9, 60, 'o', 't'),
        (2.6, 0.4, 62, 'i', 's'), (3.05, 0.4, 60, 'e', ''), (3.5, 1.3, 57, 'a', 'h'),
        (5.4, 0.45, 64, 'o', 's'), (5.9, 0.45, 62, 'u', ''), (6.4, 0.6, 60, 'a', 't'),
        (7.1, 1.4, 59, 'e', ''), (9.0, 0.5, 57, 'i', 's'), (9.55, 0.4, 59, 'a', ''),
        (10.0, 1.6, 57, 'o', 'h'),
    ]
    out = np.zeros(N)
    for start, dur, midi, v, cons in phrase:
        at, n = int(start * FS), int(dur * FS)
        t = np.arange(n) / FS
        f0 = note_hz(midi) * (1 + 0.012 * np.sin(2 * np.pi * 5.2 * t) * np.clip((t - 0.15) / 0.2, 0, 1))
        f0 *= 1 + 0.02 * np.exp(-t / 0.05)  # scoop into the note
        ph = np.cumsum(f0) / FS
        frac = ph % 1.0
        # Rosenberg glottal pulse: opens over 40% of the period, closes over 16%, and the
        # closure's corner gives the voice its upper harmonics
        tp, tn = 0.4, 0.16
        pulse = np.where(frac < tp, 0.5 * (1 - np.cos(np.pi * frac / tp)),
                         np.where(frac < tp + tn, np.cos(np.pi * (frac - tp) / (2 * tn)), 0.0))
        src = np.diff(pulse, prepend=0.0) * 40 + 0.03 * rng.standard_normal(n)
        y = np.zeros(n)
        for fc, bw in VOWELS[v]:
            r = np.exp(-np.pi * bw / FS)
            w = 2 * np.pi * fc / FS
            y += signal.lfilter([1 - r], [1, -2 * r * np.cos(w), r * r], src) * (1.0 if fc < 1000 else 0.6)
        # a singer's presence formant
        r, w = np.exp(-np.pi * 250 / FS), 2 * np.pi * 3300 / FS
        y += signal.lfilter([1 - r], [1, -2 * r * np.cos(w), r * r], src) * 0.35
        dyn = 0.6 + 0.4 * np.sin(np.pi * np.clip(t / dur, 0, 1)) ** 0.5
        y *= adsr(n, 0.03, 0.05, 1.0, 0.08) * dyn
        out[at:at + n] += y[:max(0, min(n, N - at))]
        if cons:
            cn = int((0.11 if cons == 's' else 0.05 if cons == 't' else 0.15) * FS)
            ct = np.arange(cn) / FS
            if cons == 's':
                c = bp(rng.standard_normal(cn), 4500, 11000, 3) * np.sin(np.pi * ct / ct[-1]) * 0.25
            elif cons == 't':
                c = hp(rng.standard_normal(cn), 3000) * np.exp(-ct / 0.012) * 0.35
            else:
                c = bp(rng.standard_normal(cn), 500, 3000) * np.sin(np.pi * ct / ct[-1]) * 0.08
            s = max(0, at - cn)
            out[s:s + cn] += c[:len(out[s:s + cn])]
    out = hp(out, 80)
    return room(pan(out, 0), 0.18)


# ---------------------------------------------------------------- output

def write(path, st, peak_db=-3.0):
    st = st - st.mean(axis=1, keepdims=True)
    fade = int(0.02 * FS)
    st[:, :fade] *= np.linspace(0, 1, fade)
    st[:, -fade:] *= np.linspace(1, 0, fade)
    st *= 10 ** (peak_db / 20) / np.max(np.abs(st))
    q = np.ascontiguousarray(np.clip(np.round(st.T * 8388607), -8388608, 8388607).astype('<i4'))
    b = q.view(np.uint8).reshape(-1, 4)[:, :3].tobytes()
    with wave.open(path, 'wb') as w:
        w.setnchannels(2)
        w.setsampwidth(3)
        w.setframerate(FS)
        w.writeframes(b)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else 'build/corpus'
    os.makedirs(out, exist_ok=True)
    for name, make in [('drums', drums), ('mix', full_mix), ('synth', sparse_synth), ('vocal', vocal)]:
        path = os.path.join(out, name + '.wav')
        write(path, make())
        print('wrote', path)


if __name__ == '__main__':
    main()
