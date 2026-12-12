#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Measures a Juno-106-style VCF's RESONANCE from a recording of noise through it, for tools/hera_model.py's RES_* points:
   python3 tools/hera_res_fit.py NOISE_RES.wav

The recording (the owner's, of Cherry Audio's DCO-106, December 2026): 20 s, 48 kHz, NOISE alone, FREQ about 50 %, five
settings of 4 s each, RES 100 % 75 % 50 % 25 % 0 % (the first one sings). Each setting's spectrum (Welch, its middle):
  * RES 0 fitted to a four-pole low pass (|H| = 1 / |(1 + j f / fc)^4|): the cutoff and the noise's level;
  * RES 25, 50, 75 % to the four-pole ladder with feedback k, |H| = g / |(1 + j f / fc)^4 + k|: k, and fc (the ladder
    sings at fc: here fc rises with k, the shift re RES 0's cutoff in cents);
  * the bass, the spectrum's mean over 20 .. 150 Hz, re RES 0's (the passband the resonance takes);
  * RES 100 %: the tone it sings, its frequency (the shift re RES 0's cutoff) and its 2nd and 3rd harmonics.
Needs numpy and scipy (tools/ only).
"""
import sys, wave
import numpy as np
from scipy.optimize import least_squares
from scipy.signal import welch

SETTINGS = [1.0, 0.75, 0.5, 0.25, 0.0]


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
    seg = [x[i * 4 * sr + sr // 2:(i + 1) * 4 * sr - sr // 4] for i in range(len(SETTINGS))]
    psd = []
    for s in seg:
        f, p = welch(s, sr, nperseg=4096)
        psd.append(10 * np.log10(p + 1e-30))
    m = (f > 20) & (f < 6000)
    lo = (f > 20) & (f < 150)

    def model(q, k):
        return q[0] - 20 * np.log10(np.abs((1 + 1j * f[m] / 10 ** q[1]) ** 4 + k))
    i0 = SETTINGS.index(0.0)
    r0 = least_squares(lambda q: model(q, 0.0) - psd[i0][m], [-50, np.log10(700)])
    fc0, bass0 = 10 ** r0.x[1], np.mean(psd[i0][lo])
    print("RES   0 %%: cutoff %.0f Hz (residual %.2f dB)" % (fc0, np.sqrt(np.mean(r0.fun ** 2))))
    pts_k, pts_sh, pts_b = [(0.0, 0.0)], [(0.0, 0.0)], [(0.0, 0.0)]
    for i, s in enumerate(SETTINGS):
        if s in (0.0, 1.0):
            continue
        best = None
        for k0 in (0.5, 1.5, 2.5, 3.5):
            r = least_squares(lambda q: model(q, q[2]) - psd[i][m], [-50, np.log10(fc0), k0], bounds=([-90, 2, 0], [-20, 4, 4.5]))
            if best is None or r.cost < best.cost:
                best = r
        k, fc = best.x[2], 10 ** best.x[1]
        sh, bass = 1200 * np.log2(fc / fc0), np.mean(psd[i][lo]) - bass0
        pts_k.append((s, k))
        pts_sh.append((s, sh))
        pts_b.append((s, bass))
        print("RES %3.0f %%: k %.2f, fc %.0f Hz (%+.0f cents), the bass %+.1f dB (residual %.2f dB)" %
              (s * 100, k, fc, sh, bass, np.sqrt(np.mean(best.fun ** 2))))
    i1 = SETTINGS.index(1.0)
    s1 = seg[i1]
    n = len(s1)
    X = np.abs(np.fft.rfft(s1 * np.hanning(n)))
    j = int(np.argmax(X[100:]) + 100)
    a, b, c = X[j - 1], X[j], X[j + 1]
    ft = (j + 0.5 * (a - c) / (a - 2 * b + c)) * sr / n
    h = [20 * np.log10(X[k * j - 3:k * j + 4].max() / b) for k in (2, 3)]
    sh1, bass1 = 1200 * np.log2(ft / fc0), np.mean(psd[i1][lo]) - bass0
    pts_sh.append((1.0, sh1))
    pts_b.append((1.0, bass1))
    print("RES 100 %%: sings at %.1f Hz (%+.0f cents), 2nd %.0f dB, 3rd %.0f dB, the bass %+.1f dB" % (ft, sh1, h[0], h[1], bass1))
    f3 = lambda pts: "(" + ", ".join("(%.2f, %.2f)" % p for p in sorted(pts)) + ")"
    print("\nfor tools/hera_model.py (k at 100 %: it sings, so 4 or more, not measured):")
    print("RES_K = " + f3(pts_k))
    print("RES_SHIFT_CENTS = " + f3(pts_sh))
    print("RES_BASS_DB = " + f3(pts_b))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
