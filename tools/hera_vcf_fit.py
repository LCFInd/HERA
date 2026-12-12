#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Measures a Juno-106-style VCF's FREQ law from a recording of noise through it, for tools/hera_model.py's VCF_FREQ_HZ:
   python3 tools/hera_vcf_fit.py NOISE.wav

The recording (the owner's, of Cherry Audio's DCO-106, December 2026): 20 s, 48 kHz, NOISE alone, RES 0, five settings of
4 s each, FREQ 100 % 75 % 50 % 25 % 0 %. Each setting's spectrum (Welch, its middle) is fitted, all five at once, to one white
level x a four-pole low pass (four equal poles: |H|^2 = 1 / (1 + (f / fc)^2)^4, the IR3109 at RES 0) per setting x one
low pass shared by all five (the plugin's own top end: it is left out of HERA). Also fitted with the poles free, a setting at
a time, where the shared top end does not reach (FREQ 0 % and 25 %): the slope. Needs numpy and scipy (tools/ only).
"""
import sys, wave
import numpy as np
from scipy.optimize import least_squares
from scipy.signal import welch

SETTINGS = [1.0, 0.75, 0.5, 0.25, 0.0]               # FREQ, in the recording's order
SEG_S = 4


def load(path):
    w = wave.open(path)
    n, ch, sw, sr = w.getnframes(), w.getnchannels(), w.getsampwidth(), w.getframerate()
    raw = w.readframes(n)
    if sw == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3).astype(np.int32)
        x = ((b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)) << 8 >> 8) / 8388608.0
    elif sw == 2:
        x = np.frombuffer(raw, "<i2") / 32768.0
    else:
        x = np.frombuffer(raw, "<i4") / 2147483648.0
    return x.reshape(-1, ch)[:, 0], sr


def main(path):
    x, sr = load(path)
    psd = []
    for i in range(len(SETTINGS)):
        f, p = welch(x[i * SEG_S * sr + sr // 2:(i + 1) * SEG_S * sr - sr // 4], sr, nperseg=8192)
        psd.append(10 * np.log10(p + 1e-30))
    use = [(f > 20) & (f < 21500) & (p > -172) for p in psd]        # above the recording's floor

    def model(q, i, ff):                             # dB: the level, four poles at fc_i, the shared top end
        return q[0] - 40 * np.log10(1 + (ff / 10 ** q[1 + i]) ** 2) - 10 * q[7] * np.log10(1 + (ff / 10 ** q[6]) ** 2)

    def res(q):
        return np.concatenate([model(q, i, f[use[i]]) - psd[i][use[i]] for i in range(len(SETTINGS))])
    r = least_squares(res, [-47, 4, 3.5, 3, 1.7, 1.4, 4, 2],
                      bounds=([-60, 0.5, 0.5, 0.5, 0.5, 0.5, 3, 0], [-30, 5, 5, 5, 5, 5, 5, 12]))
    q = r.x
    print("white level %.1f dB; the shared top end: %.1f poles at %.0f Hz (left out of HERA)" % (q[0], q[7], 10 ** q[6]))
    pts = []
    for i, s in enumerate(SETTINGS):
        e = model(q, i, f[use[i]]) - psd[i][use[i]]
        fc = 10 ** q[1 + i]
        pts.append((s, fc))
        line = "FREQ %3.0f %%: cutoff %8.1f Hz  (residual %.2f dB)" % (s * 100, fc, np.sqrt(np.mean(e ** 2)))
        if s <= 0.25:
            def r1(p):
                return p[0] - 10 * p[2] * np.log10(1 + (f[use[i]] / 10 ** p[1]) ** 2) - psd[i][use[i]]
            p1 = least_squares(r1, [q[0], q[1 + i], 4]).x
            line += "; poles free: %.2f" % p1[2]
        print(line)
    print("\nfor tools/hera_model.py:")
    print("VCF_FREQ_HZ = (" + ", ".join("(%.2f, %.1f)" % p for p in sorted(pts)) + ")")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
