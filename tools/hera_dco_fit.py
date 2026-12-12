#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Measures a Juno-106-style DCO from recordings, for tools/hera_model.py's DCO constants:
   python3 tools/hera_dco_fit.py SAW.wav PULSE.wav MIX.wav

The recordings (the owner's, of Cherry Audio's DCO-106, December 2026): 10 s, 48 kHz, five notes C1 C2 C3 C4 C5 of 2 s each,
the VCF fully open (FREQ at the top, RES 0), chorus off; SAW alone, PULSE alone (PWM 0), and SAW + PULSE. Each note's
harmonics (its middle second) are fitted to the ideal wave (a saw's 1/n, a square's odd 1/n) through a shelf whose corner
follows the note:  H(n) = a + (1 - a) / (1 + j n / r)  (n the harmonic; highs at a, the corner at r x the note), a gain and
a time shift. The mix is fitted as w_saw x SAW + w_pulse x PULSE (aligned). Prints the numbers hera_model.py takes.
Needs numpy and scipy; floating point lives in tools/, as everywhere here.
"""
import sys, wave
import numpy as np
from scipy.optimize import least_squares

NOTES = [24, 36, 48, 60, 72]                        # C1 .. C5 (MIDI)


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


def seg(x, sr, i):
    return x[i * 2 * sr + sr // 2: i * 2 * sr + sr // 2 + sr]


def harmonics(x, sr, f0, nh):
    per = sr / f0
    m = int(int(len(x) // per) * per)
    t = np.arange(m) / sr
    return np.array([2 * np.mean(x[:m] * np.exp(-2j * np.pi * k * f0 * t)) for k in range(1, nh + 1)])


def fit_shelf(x, sr, f0, odd):
    nh = min(60, int(16000 / f0))
    n = np.arange(1, nh + 1)
    c = harmonics(x, sr, f0, nh)
    ideal = np.where(n % 2 == 1, 1.0 / n, 0.0) if odd else 1.0 / n
    use = ideal > 0

    def res(q):
        g, ph, sh, a, r = q
        d = g * np.exp(1j * ph) * ideal * (a + (1 - a) / (1 + 1j * n / r)) - c * np.exp(1j * n * sh)
        return np.concatenate([d.real[use], d.imag[use]])
    best = None
    for sh in np.linspace(0, 2 * np.pi, 72, endpoint=False):
        r = least_squares(res, [abs(c[0]), 0.0, sh, 0.5, 2.0], bounds=([-5, -7, -7, 0, 0.2], [5, 7, 14, 1, 50]))
        if best is None or r.cost < best.cost:
            best = r
    g, _, _, a, r = best.x
    err = 20 * np.log10(np.sqrt(np.mean(best.fun ** 2)) / np.sqrt(np.mean(np.abs(c[use]) ** 2)))
    return abs(g), a, r, err


def main(saw_p, pulse_p, mix_p):
    saw, sr = load(saw_p)
    pul, _ = load(pulse_p)
    mix, _ = load(mix_p)
    out = {}
    for name, x, odd in (("SAW", saw, False), ("PULSE", pul, True)):
        rows = [fit_shelf(seg(x, sr, i), sr, 440.0 * 2 ** ((m - 69) / 12.0), odd) for i, m in enumerate(NOTES)]
        for m, (g, a, r, e) in zip(NOTES, rows):
            print("%-5s MIDI %d: gain %.3f  highs %.3f (%.1f dB)  corner %.2f x the note  residual %.1f dB" %
                  (name, m, g, a, 20 * np.log10(a), r, e))
        gs = np.array([row[0] for row in rows])
        slope = np.polyfit(np.array(NOTES) / 12.0, 20 * np.log10(gs), 1)[0]
        out[name] = (float(np.mean([row[1] for row in rows])), float(np.mean([row[2] for row in rows])),
                     float(gs[NOTES.index(60)]), slope)
        print("%-5s mean: highs %.3f, corner %.2f; level %.2f dB an octave" % (name, out[name][0], out[name][1], slope))
    w = []
    for i, m in enumerate(NOTES):
        p = int(round(sr / (440.0 * 2 ** ((m - 69) / 12.0))))
        mm = seg(mix, sr, i)
        best = []
        for x in (saw, pul):
            s0 = i * 2 * sr + sr // 2
            lag = max(range(p + 1), key=lambda l: float(np.dot(mm, x[s0 + l: s0 + l + len(mm)])))
            best.append(x[s0 + lag: s0 + lag + len(mm)])
        c = np.linalg.lstsq(np.stack(best, 1), mm, rcond=None)[0]
        w.append(c)
        print("MIX   MIDI %d: %.3f x SAW + %.3f x PULSE" % (m, c[0], c[1]))
    w = np.mean(np.array(w), 0)
    duty = np.mean([(seg(pul, sr, i) > 0).mean() for i in range(len(NOTES))])
    # the waves' sizes as an ideal saw (+-1: harmonics 2 / (pi n)) and an ideal square (+-1: 4 / (pi n)) would have them
    s_amp, p_amp = out["SAW"][2] * np.pi / 2, out["PULSE"][2] * np.pi / 4
    print("\nfor tools/hera_model.py (middle C):")
    print("DCO_SAW_SHELF = (%.3f, %.2f)" % out["SAW"][:2])
    print("DCO_PULSE_SHELF = (%.3f, %.2f)" % out["PULSE"][:2])
    print("DCO_SOLO = (%.3f, %.3f)          # SAW alone, PULSE alone: the ideal waves' peaks" % (s_amp, p_amp))
    print("DCO_MIX = (%.3f, %.3f)           # both on: each one's peak" % (w[0] * s_amp, w[1] * p_amp))
    print("DCO_DB_OCT = %.2f" % np.mean([out["SAW"][3], out["PULSE"][3]]))
    print("DCO_PW0 = %.4f                  # the pulse's high share at PWM 0" % duty)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
