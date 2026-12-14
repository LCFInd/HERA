#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Measures a Juno-106-style envelope from recordings, for tools/hera_model.py's ENV_* constants:
   python3 tools/hera_env_fit.py ATTACK.wav DECAY.wav RELEASE.wav SUSTAIN.wav

The recordings (the owner's, of Cherry Audio's DCO-106, December 2026): 48 kHz, a C6 saw (the VCF open, RES 0, chorus off,
VCA ENV at a fixed LEVEL), five notes each, the slider at 0 25 50 75 100 %, each note alone with silence after it:
  ATTACK   D 0, S 100 %, R 0: held 4 s, notes 5 s apart;
  DECAY    A 0, S 0, R 0: held, notes 17.5 s apart (the last one 30 s);
  RELEASE  A 0, D 0, S 100 %: held 1 s, notes 15 s apart (the last one 32 s);
  SUSTAIN  A 0, D 25 %, R 0: held 2 s, notes 3 s apart.
The envelope is the RMS over two cycles of C6. It prints:
  * the attack: its whole time (from its 90 % point: the curve below) and its curve, amplitude = (t / T)^p, p from the
    10 / 50 / 90 % points;
  * the decay's and the release's time to -20 dB, and their shared curve: the time (re that) to each level 0 .. -72 dB, the
    median of the eight curves at 25 .. 100 %;
  * the sustain's level re the peak.
Needs numpy (tools/ only).
"""
import sys, wave
import numpy as np

SR = 48000
K = 92                                       # two periods of C6 at 48 kHz


def load(path):
    w = wave.open(path)
    n, ch, sw = w.getnframes(), w.getnchannels(), w.getsampwidth()
    raw = w.readframes(n)
    if sw == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3).astype(np.int32)
        x = ((b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)) << 8 >> 8) / 8388608.0
    elif sw == 2:
        x = np.frombuffer(raw, "<i2") / 32768.0
    else:
        x = np.frombuffer(raw, "<i4") / 2147483648.0
    return x.reshape(-1, ch)[:, 0]


def envl(x):                                 # dB; e[i] covers x[i : i + K]
    c = np.cumsum(np.concatenate([[0.0], x * x]))
    return 20 * np.log10(np.sqrt(np.maximum((c[K:] - c[:-K]) / K, 1e-24)))


def onset(x, t0, thr=-70):
    a = int(max(0.0, t0) * SR)
    return a + int(np.argmax(envl(x[a:a + SR // 2]) > thr))


def fall(x, start, dur, ref):                # (time / its -20 dB time, dB re ref), the -20 dB time
    e = envl(x[start:start + int(dur * SR)])
    t = (np.arange(len(e)) + K / 2) / SR
    rel = e - ref
    t20 = t[np.argmax(rel <= -20)]
    return t / t20, rel, t20


def main(att_p, dec_p, rel_p, sus_p):
    pct = [0, 25, 50, 75, 100]
    x = load(att_p)
    att, pows = [], []
    for i, t in enumerate([0, 5, 10, 15, 20]):
        a = onset(x, t - 0.01)
        amp = 10 ** (envl(x[a:a + 4 * SR]) / 20)
        r = amp / np.median(amp[int(3.6 * SR):int(3.9 * SR)])
        tc = lambda v: (np.argmax(r >= v) + K / 2) / SR
        t10, t50, t90 = tc(0.1), tc(0.5), tc(0.9)
        p = np.log(0.5 / 0.9) / np.log(t50 / t90)
        pows.append(p)
        att.append(t90 / 0.9 ** (1 / p) if i else t90 / 0.9 ** (1 / 1.48))
        print("ATTACK  %3d %%: whole %.4f s  (10 / 50 / 90 %% at %.1f / %.1f / %.1f ms, power %.2f)" % (pct[i], att[-1], t10 * 1e3, t50 * 1e3, t90 * 1e3, p))
    curves, dec, rel = [], [], []
    x = load(dec_p)
    for i, t in enumerate([0, 17.5, 35, 52.5, 70]):
        a = onset(x, t - 0.01) + int(0.002 * SR)
        u, d, t20 = fall(x, a, min(17.4, (len(x) - a) / SR - 0.01), np.median(envl(x[a:a + int(0.003 * SR)])))
        dec.append(t20)
        if i:
            curves.append((u, d))
        print("DECAY   %3d %%: to -20 dB %.4f s" % (pct[i], t20))
    x = load(rel_p)
    for i, t in enumerate([0, 15, 30, 45, 60]):
        a = onset(x, t - 0.01)
        e = envl(x[a:a + int(1.5 * SR)])
        held = np.median(e[int(0.5 * SR):int(0.9 * SR)])
        j = int(0.9 * SR) + int(np.argmax(e[int(0.9 * SR):] < held - 0.05))
        u, d, t20 = fall(x, a + j, (len(x) - a - j) / SR - 0.01 if i == 4 else 14.9, held)
        rel.append(t20)
        if i:
            curves.append((u, d))
        print("RELEASE %3d %%: to -20 dB %.4f s" % (pct[i], t20))
    levels = np.arange(0, -73, -4.0)
    rows = []
    for u, d in curves:
        rows.append([u[np.nonzero(d <= L)[0][0]] if (d <= L).any() else np.nan for L in levels])
    med = np.nanmedian(np.array(rows), 0)
    x = load(sus_p)
    sus = []
    for i, t in enumerate([0, 3, 6, 9, 12]):
        a = int(t * SR)
        e = envl(x[a:a + int(2.1 * SR)])
        sus.append(10 ** ((np.median(e[int(1.4 * SR):int(1.9 * SR)]) - e[:int(0.3 * SR)].max()) / 20))
        print("SUSTAIN %3d %%: %.4f of the peak" % (pct[i], sus[-1]))
    f2 = lambda xs: "(" + ", ".join("(%.2f, %.1f)" % (p / 100, v * 1000) for p, v in zip(pct, xs)) + ")"
    print("\nfor tools/hera_model.py:")
    print("ENV_ATT_MS = " + f2(att))
    print("ENV_ATT_POW = %.2f" % np.median(pows[1:]))
    print("ENV_DEC20_MS = " + f2(dec))
    print("ENV_REL20_MS = " + f2(rel))
    print("ENV_CURVE = (" + ", ".join("(%.0f, %.3f)" % (L, m) for L, m in zip(levels, med)) + ")   # (dB, time / the -20 dB time)")
    print("ENV_SUS_TOP = %.3f   # (linear: %s)" % (np.median([s / (p / 100) for s, p in zip(sus[1:], pct[1:])]), ", ".join("%.3f" % s for s in sus)))


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    main(*sys.argv[1:])
