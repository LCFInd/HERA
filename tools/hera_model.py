#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""HERA's voice circuit, after the Roland Juno-106 (6 voices: one DCO, the 80017A / IR3109 four-pole low pass, one envelope,
the VCA, a global high pass and the MN3009 BBD chorus), as tables:
   python3 tools/hera_model.py [OUT]   ->  firmware/src/eng_hera_tables.h

Where each number comes from. Roland's published specifications (support.roland.com, "JUNO-106 Technical Specifications")
give the ranges of the panel: ENV ATTACK 1.5 ms .. 3 s, DECAY and RELEASE 1.5 ms .. 12 s, SUSTAIN 0 .. 100 %, LFO RATE
0.1 .. 30 Hz, LFO DELAY 0 .. 3 s, VCF KEY FOLLOW 0 .. 100 %, RESONANCE 0 .. self-oscillation, the HPF a four-position
switch (0 1 2 3) and the chorus OFF / I / II. Everything else here is an ESTIMATE, to be measured on a real Juno-106 and
corrected (as DUO's chip models are, tools/duo_filter.py):

  * the sliders' laws: the times exponential in the slider (1.5 ms at 0, the spec's top at 127); a decay / release time
    is the fall to -60 dB (time constant t / ln 1000), the attack a straight line to the peak (the 106's envelope is made
    by its CPU: linear attack, exponential decay and release);
  * the VCF: KYBD at 127 tracks the keys 1:1 from middle C;
    ENV at 127 sweeps +8 octaves, LFO at 127 +-3 octaves; RESONANCE: the feedback k of a four-pole ladder (k = 4 sings),
    linear in the slider up to 4.7 at 127 (it sings from about 85 % of the travel), the passband's fall with k made up by
    half (input gain 1 + k / 2: the 106's bass thins with resonance, but not by the ideal ladder's 1 / (1 + k));
  * the HPF (the KR-106 model's figures, kayrock.org): 0 a low shelf +10 dB below 150 Hz, 1 flat, 2 a one-pole high pass
    at 240 Hz, 3 at 720 Hz;
  * the chorus (the KR-106 model's figures): a BBD line centred on 3.5 ms, a triangle LFO, I 0.513 Hz +-0.5 ms, II
    0.863 Hz +-1.1 ms, the right channel's LFO inverted (180 degrees), the wet path through a 15 kHz low pass, each side
    1.2 x (0.4 dry + 0.6 wet);
  * the VCA LEVEL: -20 dB at 0, 0 dB at 106, +4 dB at 127;
  * the LFO DELAY: after a key is struck with none held, the LFO fades in on a straight line over 3 s x (slider / 127)^2;
  * the DCO: the pulse is the saw against a threshold (50 % at PWM 0, 2 % at 127: the KR-106 model's 0.52 .. 0.98), the
    sub a square an octave down, flipped at the saw's reset (in phase with it, as the 106's); DCO LFO at 127 a vibrato of
    +-1 octave, on a squared law; each of the six voices a fixed few cents off (+-3 cents, the KR-106 model's spread).

The DCO's shape and levels are MEASURED, from the owner's recordings of Cherry Audio's DCO-106 (a software Juno-106 the owner
compared with real ones by ear; tools/hera_dco_fit.py measures them, C1 .. C5 with the VCF open), until a real 106 is
measured:
  * the SAW and the PULSE each through a shelf whose corner follows the note, H(n) = a + (1 - a) / (1 + j n / r) at
    harmonic n: the saw's highs at a 0.468 (-6.6 dB) above r 2.14 x the note, the pulse's at 0.364 (-8.8 dB) above
    3.07 x the note (the same share of the cycle at every note: the residual 31 .. 36 dB under the waves);
  * the levels: SAW alone 0.799 and PULSE alone 0.639 (the peaks of the ideal waves they are made of), both on 0.515 and
    0.326 (the mix is linear, the saw 4 dB over the pulse); HERA's are these scaled so that SAW alone is as loud as
    before (its RMS: the presets keep their balance); the sub and the noise are not measured and keep their levels;
  * the DCO 0.94 dB quieter an octave up (0 dB at middle C; measured C1 .. C5, held past C1 and an octave past C5);
  * PWM 0: the pulse high 50.84 % of the cycle (not 50: even harmonics 31 dB down), 2.84 % at 127 (the same 0.48 span).
The VCF's FREQ law is MEASURED the same way (tools/hera_vcf_fit.py: noise through it at RES 0, FREQ 0 25 50 75 100 %, each
a four-pole low pass, 0.7 .. 1.1 dB of residual; at 0 and 25 % the slope fits 4.03 poles): 25.7 Hz, 50.5 Hz, 775 Hz,
5.29 kHz, 21.8 kHz, an S (one octave over the first quarter, then fast), joined by a monotone cubic on the octaves
(PCHIP); between the five points the law is that curve's guess. The plugin's own top end (about 6 poles at 16 kHz, the same
at every setting) is left out. The factory sounds' FREQ moved to keep their cutoffs (freq_for_old: within half a semitone).
"""
import math, pathlib, sys

HERE = pathlib.Path(__file__).resolve().parent
FS = 44100.0
CTL = 32                                   # samples a control block (the envelope runs once a block)

T_MIN = 0.0015                             # every envelope segment at 0
T_ATT_MAX, T_DR_MAX = 3.0, 12.0            # the spec's tops: ATTACK, DECAY / RELEASE
DB_FALL = 60.0                             # a decay / release time: the fall to -60 dB
VCF_FREQ_HZ = ((0.00, 25.7), (0.25, 50.5), (0.50, 774.9), (0.75, 5285.9), (1.00, 21814.6))   # tools/hera_vcf_fit.py
CUT_OLD_LO_HZ, CUT_OLD_OCT = 20.0, 10.0    # v0.1 .. v0.2's law (20 Hz x 2^(10 v / 127)): the factory sounds' FREQ were set on it
KBD_NOTE0 = 60                             # KYBD's reference: middle C
ENV_OCT, LFO_OCT = 8.0, 3.0                # ENV and LFO at 127
K_MAX = 4.7                                # RESONANCE at 127
FC_MAX = FS * 0.45                         # the stages' tan() ceiling
HPF_SHELF_HZ, HPF_SHELF_DB = 150.0, 10.0   # HPF 0
HPF_HZ = (240.0, 720.0)                    # HPF 2, 3
CHO_C_MS = 3.5                             # the chorus's centre delay
CHO_I = (0.513, 0.5)                       # I: LFO Hz, depth +-ms
CHO_II = (0.863, 1.1)                      # II
CHO_LP_HZ = 15000.0
VCA_DB0, VCA_DB1 = -20.0, 4.0              # VCA LEVEL 0 and 127
LFOD_MAX = 3.0                             # LFO DELAY at 127 (the spec's top), on a squared law
DCO_SAW_SHELF = (0.468, 2.14)              # (highs, corner x the note): tools/hera_dco_fit.py
DCO_PULSE_SHELF = (0.364, 3.07)
DCO_SOLO = (0.799, 0.639)                  # SAW alone, PULSE alone: the ideal waves' peaks
DCO_MIX = (0.515, 0.326)                   # both on
DCO_DB_OCT = -0.94                         # the DCO's level an octave up (0 dB at middle C)
DCO_LVL_NOTES = (24, 84)                   # .. measured C1 .. C5, held outside this
DCO_PW0, DCO_PW_SPAN = 0.5084, 0.48        # PWM 0: the pulse's high share; PWM 127: that less the span
HERA_SAW_PEAK = 0.5                        # HERA's saw before the measured DCO (its RMS is kept)
ENV_W0, ENV_W1 = 6, 56                     # the CONTOUR graph: a segment's width at T_MIN and at T_DR_MAX (pixels, log time)


def t_att(v):
    return T_MIN * (T_ATT_MAX / T_MIN) ** (v / 127.0)


def t_dr(v):
    return T_MIN * (T_DR_MAX / T_MIN) ** (v / 127.0)


def pchip(xs, ys, x):                      # a monotone cubic through (xs, ys) (Fritsch-Carlson)
    n = len(xs)
    h = [xs[i + 1] - xs[i] for i in range(n - 1)]
    d = [(ys[i + 1] - ys[i]) / h[i] for i in range(n - 1)]
    m = [0.0] * n
    m[0], m[-1] = d[0], d[-1]
    for i in range(1, n - 1):
        if d[i - 1] * d[i] > 0:
            w1, w2 = 2 * h[i] + h[i - 1], h[i] + 2 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])
    i = min(max(0, sum(1 for xv in xs[1:-1] if x >= xv)), n - 2)
    t = (x - xs[i]) / h[i]
    return (ys[i] * (2 * t ** 3 - 3 * t ** 2 + 1) + h[i] * m[i] * (t ** 3 - 2 * t ** 2 + t) +
            ys[i + 1] * (-2 * t ** 3 + 3 * t ** 2) + h[i] * m[i + 1] * (t ** 3 - t ** 2))


def cut_hz(v):                             # FREQ 0..127 -> the cutoff, Hz (the measured law)
    return 2.0 ** pchip([p[0] for p in VCF_FREQ_HZ], [math.log2(p[1]) for p in VCF_FREQ_HZ], v / 127.0)


def cut_old_hz(v):
    return CUT_OLD_LO_HZ * 2.0 ** (CUT_OLD_OCT * v / 127.0)


def freq_for_old(v_old):                   # the FREQ that gives the old law's cutoff at v_old
    want = math.log2(cut_old_hz(v_old))
    return min(range(128), key=lambda v: abs(math.log2(cut_hz(v)) - want))


def midi16(f):
    return 16.0 * (69.0 + 12.0 * math.log2(f / 440.0))


def zdf_G(f):                              # a TPT one-pole's G = g / (1 + g), g = tan(pi f / FS)
    g = math.tan(math.pi * min(f, FC_MAX) / FS)
    return g / (1.0 + g)


def res_k(v):
    return K_MAX * v / 127.0


def response_db(w, k):                     # the analog prototype 1 / ((1 + s)^4 + k), w re the cutoff, with the input gain
    s = complex(0.0, w)
    h = (1.0 + 0.5 * k) / ((1.0 + s) ** 4 + k)
    return 20.0 * math.log10(max(abs(h), 1e-9))


def onepole_q16(f):
    return int(round(65536.0 * (1.0 - math.exp(-2.0 * math.pi * f / FS))))


def shelf_rms(a, r, odd):                  # an ideal wave's RMS through the shelf, re its own (harmonics to 20 kHz at C4)
    num = den = 0.0
    for n in range(1, 80):
        if odd and n % 2 == 0:
            continue
        h = abs(a + (1 - a) / complex(1.0, n / r))
        num += (h / n) ** 2
        den += (1.0 / n) ** 2
    return math.sqrt(num / den)


def dco_gains():                           # Q15: SAW alone, PULSE alone, both on (saw, pulse); HERA's waves are +-1
    k = HERA_SAW_PEAK / (DCO_SOLO[0] * shelf_rms(*DCO_SAW_SHELF, False))
    return [round(32768 * k * v) for v in (DCO_SOLO[0], DCO_SOLO[1], DCO_MIX[0], DCO_MIX[1])]


def emit(path):
    L = ["/* SPDX-License-Identifier: GPL-3.0-only */",
         "/* generated by tools/hera_model.py: do not edit (its header says where every number comes from) */",
         "#pragma once", "#include <stdint.h>",
         "#define HERA_KBD_NOTE0 %d" % KBD_NOTE0,
         "#define HERA_ENV_P16 %d              /* ENV at 127: cutoff in MIDI x 16 (%.1f octaves) */" % (round(ENV_OCT * 192), ENV_OCT),
         "#define HERA_LFO_P16 %d              /* VCF LFO at 127: +- MIDI x 16 (%.1f octaves) */" % (round(LFO_OCT * 192), LFO_OCT),
         "#define HERA_FC_MAX16 %d             /* the highest cutoff the stages take (MIDI x 16, %.0f Hz) */" % (int(midi16(FC_MAX)), FC_MAX),
         "#define HERA_G_N0 0                  /* HERA_G[0]: MIDI 0 */",
         "#define HERA_HPF_SH_A %d          /* HPF 0: its low pass (%.0f Hz), Q16 a sample */" % (onepole_q16(HPF_SHELF_HZ), HPF_SHELF_HZ),
         "#define HERA_HPF_SH_G %d          /* .. and its boost, Q12 (+%.0f dB below it) */" % (round(4096 * (10 ** (HPF_SHELF_DB / 20) - 1)), HPF_SHELF_DB),
         "#define HERA_HPF2_A %d            /* HPF 2: %.0f Hz, Q16 */" % (onepole_q16(HPF_HZ[0]), HPF_HZ[0]),
         "#define HERA_HPF3_A %d            /* HPF 3: %.0f Hz, Q16 */" % (onepole_q16(HPF_HZ[1]), HPF_HZ[1]),
         "#define HERA_CHO_C8 %d            /* the chorus's centre delay, samples x 256 (%.1f ms) */" % (round(CHO_C_MS * FS / 1000 * 256), CHO_C_MS),
         "#define HERA_CHO_D1_8 %d           /* I: its swing, samples x 256 (+-%.1f ms) */" % (round(CHO_I[1] * FS / 1000 * 256), CHO_I[1]),
         "#define HERA_CHO_D2_8 %d          /* II */" % round(CHO_II[1] * FS / 1000 * 256),
         "#define HERA_CHO_INC1 %du        /* I: the LFO's phase step a sample (%.3f Hz) */" % (round(CHO_I[0] / FS * 2 ** 32), CHO_I[0]),
         "#define HERA_CHO_INC2 %du        /* II (%.3f Hz) */" % (round(CHO_II[0] / FS * 2 ** 32), CHO_II[0]),
         "#define HERA_CHO_LP %d            /* the wet path's low pass (%.0f Hz), Q16 */" % (onepole_q16(CHO_LP_HZ), CHO_LP_HZ),
         "#define HERA_SH_SAW_A %d          /* the saw's shelf: its highs, Q13 (%.3f) */" % (round(8192 * DCO_SAW_SHELF[0]), DCO_SAW_SHELF[0]),
         "#define HERA_SH_PUL_A %d          /* the pulse's, Q13 (%.3f) */" % (round(8192 * DCO_PULSE_SHELF[0]), DCO_PULSE_SHELF[0]),
         "#define HERA_GS_SOLO %d           /* SAW alone, Q15 (HERA's waves are +-1) */" % dco_gains()[0],
         "#define HERA_GP_SOLO %d           /* PULSE alone */" % dco_gains()[1],
         "#define HERA_GS_MIX %d            /* both on: the saw */" % dco_gains()[2],
         "#define HERA_GP_MIX %d            /* .. the pulse */" % dco_gains()[3],
         "#define HERA_PW0 %du      /* PWM 0: the pulse's high share, a phase (%.2f %%) */" % (round(DCO_PW0 * 2 ** 32), DCO_PW0 * 100),
         "#define HERA_PW_SPAN %du  /* .. less this at 127 (%.0f %% of the cycle) */" % (round(DCO_PW_SPAN * 2 ** 32), DCO_PW_SPAN * 100),
         ""]

    def arr(name, typ, vals, per=12, comment=""):
        if comment:
            L.append(comment)
        L.append("static const %s %s[%d] = {" % (typ, name, len(vals)))
        for i in range(0, len(vals), per):
            L.append("    " + ", ".join(str(int(v)) for v in vals[i:i + per]) + ",")
        L.append("};")

    def arr2(name, typ, rows, per, comment):
        L.append(comment)
        L.append("static const %s %s[%d][%d] = {" % (typ, name, len(rows), len(rows[0])))
        for r in rows:
            L.append("    {")
            for i in range(0, len(r), per):
                L.append("        " + ", ".join(str(int(v)) for v in r[i:i + per]) + ",")
            L.append("    },")
        L.append("};")

    arr("HERA_CUT", "int16_t", [round(midi16(cut_hz(v))) for v in range(128)], 12,
        "/* CUTOFF 0..127 -> the cutoff, MIDI x 16 (%.0f Hz .. %.0f Hz) */" % (cut_hz(0), cut_hz(127)))
    top = int(midi16(FC_MAX) / 16) + 2
    arr("HERA_G", "uint16_t", [min(65535, round(65536 * zdf_G(440.0 * 2 ** ((n - 69) / 12.0)))) for n in range(top)], 12,
        "/* MIDI note n -> a stage's G = g / (1 + g), Q16 (TPT one-pole; between notes: linear by sixteenths) */")
    for nm, (a, r) in (("HERA_SHG_SAW", DCO_SAW_SHELF), ("HERA_SHG_PUL", DCO_PULSE_SHELF)):
        arr(nm, "uint16_t", [min(65535, round(65536 * zdf_G(r * 440.0 * 2 ** ((n - 69) / 12.0)))) for n in range(128)], 12,
            "/* the DCO at MIDI note n -> its shelf's corner (%.2f x the note) as a TPT one-pole's G, Q16 */" % r)
    arr("HERA_DCO_LVL", "uint16_t", [round(16384 * 10 ** (DCO_DB_OCT * (min(max(n, DCO_LVL_NOTES[0]), DCO_LVL_NOTES[1]) - 60) / 12 / 20))
                                     for n in range(128)], 12,
        "/* the DCO at MIDI note n -> its level, Q14 (%.2f dB an octave, 0 dB at middle C) */" % DCO_DB_OCT)
    arr("HERA_FREQ_V1", "uint8_t", [freq_for_old(v) for v in range(128)], 16,
        "/* a patch of format 1 (v0.1.0, v0.2.0: FREQ on 20 Hz x 2^(10 v / 127)) -> the FREQ with the same cutoff on the measured law */")
    arr("HERA_K", "uint16_t", [round(4096 * res_k(v)) for v in range(128)], 12,
        "/* RESONANCE 0..127 -> the ladder's feedback k, Q12 (sings at 4) */")
    arr("HERA_KIN", "uint16_t", [round(4096 * (1 + 0.5 * res_k(v))) for v in range(128)], 12,
        "/* .. and the input gain that makes up half the passband's fall, Q12 */")
    arr("HERA_ENVA", "uint32_t", [max(1, round((1 << 24) * CTL / (t_att(v) * FS))) for v in range(128)], 8,
        "/* ATTACK 0..127 -> the rise a block, Q24 of the peak (a straight line: %.1f ms .. %.1f s) */" % (t_att(0) * 1000, t_att(127)))
    arr("HERA_ENVD", "uint32_t", [max(1, round((1 << 24) * (1 - math.exp(-CTL * math.log(10 ** (DB_FALL / 20)) / (t_dr(v) * FS)))))
                                 for v in range(128)], 8,
        "/* DECAY / RELEASE 0..127 -> the share of the way a block, Q24 (-%.0f dB in %.1f ms .. %.1f s) */" % (DB_FALL, t_dr(0) * 1000, t_dr(127)))
    arr("HERA_LFOD", "uint16_t", [32767 if v == 0 else max(1, round(32767 * CTL / (LFOD_MAX * (v / 127.0) ** 2 * FS)))
                                 for v in range(128)], 12,
        "/* LFO DELAY 0..127 -> the fade-in's rise a block, Q15 (0 .. %.0f s) */" % LFOD_MAX)
    arr("HERA_VCA", "uint16_t", [round(4096 * 10 ** ((VCA_DB0 + (VCA_DB1 - VCA_DB0) * v / 127) / 20)) for v in range(128)], 12,
        "/* VCA LEVEL 0..127 -> gain, Q12 (%.0f dB .. +%.0f dB) */" % (VCA_DB0, VCA_DB1))

    # the CONTOUR graph (duo_app.c da_contour): times, widths on a log scale, the shapes
    ms4 = [[round(t_att(v) * 4000) for v in range(128)], [round(t_dr(v) * 4000) for v in range(128)]]
    lw = lambda t: ENV_W0 + (ENV_W1 - ENV_W0) * math.log(t / T_MIN) / math.log(T_DR_MAX / T_MIN)
    w = [[round(lw(t_att(v))) for v in range(128)], [round(lw(t_dr(v))) for v in range(128)]]
    arr2("HERA_ENVMS4", "__attribute__((unused)) uint32_t", ms4, 8, "/* the CONTOUR: [ATTACK, DECAY / RELEASE][0..127] -> its time, ms x 4 */")
    arr2("HERA_ENVW", "__attribute__((unused)) uint8_t", w, 16, "/* .. its width, pixels, on a log time scale */")
    arr("HERA_ENVSA", "__attribute__((unused)) int16_t", [round(4096 * i / 16) for i in range(17)], 17,
        "/* .. the attack's shape: 17 points, Q12 of the peak (a straight line) */")
    arr("HERA_ENVSD", "__attribute__((unused)) int16_t", [round(4096 * 10 ** (-DB_FALL / 20 * i / 16)) for i in range(17)], 17,
        "/* .. the decay's / release's: 17 points, Q12 of the way left (-%.0f dB at its end) */" % DB_FALL)

    rows = []
    for rv in list(range(0, 121, 8)) + [127]:
        k = res_k(rv)
        rows.append([round(8 * max(-80.0, response_db(2 ** ((c - 48) * 1.5 / 12.0), k))) for c in range(73)])
    arr2("HERA_GRAPH", "__attribute__((unused)) int16_t", rows, 19,
         "/* the VCF page's response: RESONANCE 0, 8 .. 120, 127 x the frequency re the cutoff (-6 .. +3 octaves, 1.5 semitones a column), dB x 8 */")
    pathlib.Path(path).write_text("\n".join(L) + "\n")
    print("wrote", path, " cutoff 0 / 64 / 127: %.0f / %.0f / %.0f Hz; k sings from RESONANCE %d" %
          (cut_hz(0), cut_hz(64), cut_hz(127), math.ceil(4.0 / K_MAX * 127)))


if __name__ == "__main__":
    emit(sys.argv[1] if len(sys.argv) > 1 else HERE.parent / "firmware" / "src" / "eng_hera_tables.h")
