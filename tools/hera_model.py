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

  * the envelope is MEASURED (v0.5.0, tools/hera_env_fit.py: a C6 saw through DCO-106, each slider at 0 25 50 75 100 %):
    the attack's whole time 1.6 ms, 34 ms, 356 ms, 1.37 s, 3.46 s, its curve (t / T)^1.49 (the 10 / 50 / 90 % points at
    every setting); the decay's and the release's time to -20 dB (2.5 ms and 46 ms at 0, then the same for both: 0.15,
    1.67, 6.4, 16.3 s) and one curve for both at every setting, steeper as it falls (-6 / -20 / -40 / -60 dB at 0.343 /
    1 / 1.72 / 2.24 of that time; it ends at -72 dB), run over the way from the peak to SUSTAIN (the SUSTAIN recording:
    the whole curve over the gap, not part of it) and from the level let go to 0; SUSTAIN linear, 0.937 of the peak at
    127; each time law joined by a monotone cubic on a log scale. (v0.1 .. v0.4: exponential laws, 1.5 ms .. 3 s and
    .. 12 s to -60 dB, a straight attack: patch format 4's migration keeps an old sound's times, HERA_A_V3 ..);
  * the VCF: KYBD at 127 tracks the keys 1:1 from middle C;
    ENV at 127 sweeps +8 octaves, LFO at 127 +-3 octaves; RESONANCE at 100 %: k 4.25 (it sings there; where between 75
    and 100 % it starts is a guess: the curve below crosses 4 near 93 %);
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
at every setting) is left out. RESONANCE is MEASURED too (tools/hera_res_fit.py: noise at FREQ about 50 %, RES 100 75 50
25 0 %): the four-pole ladder's feedback k 1.38, 2.37, 3.20 at 25, 50, 75 % (1.4 .. 1.7 dB of residual), the cutoff rising
with it (+17, +56, +138 cents; at 100 % it sings 236 cents over RES 0's cutoff, a clean sine: 2nd harmonic -55 dB, 3rd
-73), the bass falling (-3.7, -5.7, -7.4, -7.9 dB at 25 .. 100 %: less than the ideal ladder's 1 / (1 + k), more than
HERA's old half make-up); each joined by a monotone cubic. The factory sounds' FREQ moved to keep their cutoffs (freq_for_old: within half a semitone).
"""
import math, pathlib, sys

HERE = pathlib.Path(__file__).resolve().parent
FS = 44100.0
CTL = 32                                   # samples a control block (the envelope runs once a block)

T_MIN_OLD, T_ATT_MAX_OLD, T_DR_MAX_OLD = 0.0015, 3.0, 12.0   # v0.1 .. v0.4's envelope (patch format 3): format 4's migration
DB_FALL = 60.0                             # a decay / release time, shown: its fall to -60 dB
# the envelope, MEASURED (tools/hera_env_fit.py): ATTACK's whole time and curve, DECAY's and RELEASE's time to -20 dB and
# their shared curve, SUSTAIN's top
ENV_ATT_MS = ((0.00, 1.6), (0.25, 33.8), (0.50, 355.7), (0.75, 1367.7), (1.00, 3460.7))
ENV_ATT_POW = 1.49
ENV_DEC20_MS = ((0.00, 2.5), (0.25, 155.6), (0.50, 1690.6), (0.75, 6469.7), (1.00, 16585.0))
ENV_REL20_MS = ((0.00, 46.0), (0.25, 152.7), (0.50, 1643.1), (0.75, 6339.4), (1.00, 16103.6))
ENV_CURVE = ((0, 0.000), (-4, 0.238), (-8, 0.446), (-12, 0.643), (-16, 0.827), (-20, 1.000), (-24, 1.163), (-28, 1.316),
             (-32, 1.460), (-36, 1.595), (-40, 1.720), (-44, 1.839), (-48, 1.949), (-52, 2.053), (-56, 2.149), (-60, 2.239),
             (-64, 2.324), (-68, 2.403), (-72, 2.478))   # (dB re the way, time / the -20 dB time)
ENV_SUS_TOP = 0.937                        # SUSTAIN at 127 re the peak (linear below)
ENV_U_STEP, ENV_G_N = 1 / 128.0, 320      # the curve's table: its time in 1/128 of its -20 dB time (to 2.5: it ends at -72 dB)
VCF_FREQ_HZ = ((0.00, 25.7), (0.25, 50.5), (0.50, 774.9), (0.75, 5285.9), (1.00, 21814.6))   # tools/hera_vcf_fit.py
CUT_OLD_LO_HZ, CUT_OLD_OCT = 20.0, 10.0    # v0.1 .. v0.2's law (20 Hz x 2^(10 v / 127)): the factory sounds' FREQ were set on it
KBD_NOTE0 = 60                             # KYBD's reference: middle C
ENV_OCT, LFO_OCT = 8.0, 3.0                # ENV and LFO at 127
RES_K = ((0.00, 0.00), (0.25, 1.38), (0.50, 2.37), (0.75, 3.20), (1.00, 4.25))   # tools/hera_res_fit.py; 100 %: a guess
RES_SHIFT_CENTS = ((0.00, 0.00), (0.25, 16.92), (0.50, 56.23), (0.75, 138.28), (1.00, 235.59))
RES_BASS_DB = ((0.00, 0.00), (0.25, -3.73), (0.50, -5.73), (0.75, -7.39), (1.00, -7.92))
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
ENV_W0, ENV_W1 = 6, 56                     # the CONTOUR graph: a segment's width at the shortest and the longest time (pixels, log time)


def t_att_old(v):
    return T_MIN_OLD * (T_ATT_MAX_OLD / T_MIN_OLD) ** (v / 127.0)


def t_dr_old(v):                           # (to -60 dB, an exponential)
    return T_MIN_OLD * (T_DR_MAX_OLD / T_MIN_OLD) ** (v / 127.0)


def log_pchip(pts, v):                     # a measured time law: the points joined on a log scale
    return 2.0 ** pchip([p[0] for p in pts], [math.log2(p[1] / 1000.0) for p in pts], v / 127.0)


def t_att(v):                              # ATTACK 0..127 -> its whole time, s
    return log_pchip(ENV_ATT_MS, v)


def t_dec20(v):                            # DECAY 0..127 -> its time to -20 dB, s
    return log_pchip(ENV_DEC20_MS, v)


def t_rel20(v):
    return log_pchip(ENV_REL20_MS, v)


def env_u(db):                             # the decay's / release's curve: its time at a level, re its -20 dB time
    return pchip([-p[0] for p in ENV_CURVE], [p[1] for p in ENV_CURVE], -db)


def env_db_at(u):                          # .. and back: its level at a time
    lo, hi = 0.0, 72.0
    for _ in range(50):
        mid = (lo + hi) / 2
        if env_u(-mid) < u:
            lo = mid
        else:
            hi = mid
    return -lo


def t_dr(v):                               # (shown) DECAY 0..127 -> its time to -60 dB
    return env_u(-60) * t_dec20(v)


def t_r60(v):
    return env_u(-60) * t_rel20(v)


def remap_env(old_t, new_t):               # format 3 -> 4: the slider with the nearest time (log)
    return [min(range(128), key=lambda v: abs(math.log(new_t(v) / old_t(vo)))) for vo in range(128)]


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


def res_old_k(v):                          # v0.1 .. v0.3.0's resonance: k = 4.7 v / 127
    return 4.7 * v / 127.0


def res_for_old(v_old):                    # the RESONANCE with the same k on the measured law
    return min(range(128), key=lambda v: abs(res_k(v) - res_old_k(v_old)))


def migrate(f, r, fmt):                    # a patch's (FREQ, RESONANCE) of format 1 or 2 -> format 3's (eng_hera.c hera_migrate)
    r2 = res_for_old(r)
    want = round(midi16(cut_old_hz(f))) if fmt == 1 else round(midi16(cut_hz(f)))
    f2 = min(range(128), key=lambda v: abs(round(midi16(cut_hz(v))) + round(res_shift(r2) * 16 / 100) - want))
    return f2, r2


def freq_for_old(v_old):                   # the FREQ that gives the old law's cutoff at v_old
    want = math.log2(cut_old_hz(v_old))
    return min(range(128), key=lambda v: abs(math.log2(cut_hz(v)) - want))


def midi16(f):
    return 16.0 * (69.0 + 12.0 * math.log2(f / 440.0))


def zdf_G(f):                              # a TPT one-pole's G = g / (1 + g), g = tan(pi f / FS)
    g = math.tan(math.pi * min(f, FC_MAX) / FS)
    return g / (1.0 + g)


def res_k(v):                              # RESONANCE 0..127 -> the ladder's feedback k (sings at 4)
    return pchip([p[0] for p in RES_K], [p[1] for p in RES_K], v / 127.0)


def res_shift(v):                          # .. -> the cutoff's rise, cents
    return pchip([p[0] for p in RES_SHIFT_CENTS], [p[1] for p in RES_SHIFT_CENTS], v / 127.0)


def res_gain(v):                           # .. -> the passband's gain (the bass the resonance takes)
    return 10 ** (pchip([p[0] for p in RES_BASS_DB], [p[1] for p in RES_BASS_DB], v / 127.0) / 20)


def res_sings():                           # the first RESONANCE that sings (k >= 4)
    return next(v for v in range(128) if res_k(v) >= 4.0)


def response_db(w, v):                     # the analog prototype at RESONANCE v: (1 + k) gain / ((1 + s)^4 + k), w re the cutoff
    k = res_k(v)
    s = complex(0.0, w)
    h = (1.0 + k) * res_gain(v) / ((1.0 + s) ** 4 + k)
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
    arr("HERA_CUT_V1", "int16_t", [round(midi16(cut_old_hz(v))) for v in range(128)], 12,
        "/* a patch of format 1 (v0.1.0, v0.2.0): FREQ's cutoff on its law (20 Hz x 2^(10 v / 127)), MIDI x 16 */")
    arr("HERA_RES_V2", "uint8_t", [res_for_old(v) for v in range(128)], 16,
        "/* a patch of format 1 or 2 (v0.1.0 .. v0.3.0: k = 4.7 x RESONANCE / 127) -> the RESONANCE with the same k */")
    arr("HERA_K", "uint16_t", [round(4096 * res_k(v)) for v in range(128)], 12,
        "/* RESONANCE 0..127 -> the ladder's feedback k, Q12 (sings at 4) */")
    arr("HERA_KIN", "uint16_t", [round(4096 * (1 + res_k(v)) * res_gain(v)) for v in range(128)], 12,
        "/* .. and the input gain: the passband (1 / (1 + k) on its own) at the measured loss of bass, Q12 */")
    arr("HERA_RSH", "int16_t", [round(res_shift(v) * 16 / 100) for v in range(128)], 12,
        "/* .. and the cutoff's rise with it, MIDI x 16 (measured: the peak moves up, %.0f cents at 127) */" % res_shift(127))
    arr("HERA_ENVA", "uint32_t", [max(1, round((1 << 24) * CTL / (t_att(v) * FS))) for v in range(128)], 8,
        "/* ATTACK 0..127 -> its phase's rise a block, Q24 (the whole attack: %.1f ms .. %.2f s) */" % (t_att(0) * 1000, t_att(127)))
    arr("HERA_ENVAP", "uint16_t", [round(32768 * (k / 256.0) ** ENV_ATT_POW) for k in range(257)], 16,
        "/* .. its curve: the phase (k / 256) -> the level, Q15 ((k / 256)^%.2f) */" % ENV_ATT_POW)
    arr("HERA_ENVAI", "uint16_t", [round(32768 * (k / 256.0) ** (1 / ENV_ATT_POW)) for k in range(257)], 16,
        "/* .. and back: a level (k / 256) -> its phase, Q15 (a retrigger's attack starts there) */")
    arr("HERA_ENVDU", "uint32_t", [round((1 << 22) * CTL / (t_dec20(v) * FS)) for v in range(128)], 8,
        "/* DECAY 0..127 -> the curve's time a block, Q22 of its -20 dB time (%.1f ms .. %.1f s to -20 dB) */" % (t_dec20(0) * 1000, t_dec20(127)))
    arr("HERA_ENVRU", "uint32_t", [round((1 << 22) * CTL / (t_rel20(v) * FS)) for v in range(128)], 8,
        "/* RELEASE 0..127 -> the same (%.1f ms .. %.1f s to -20 dB) */" % (t_rel20(0) * 1000, t_rel20(127)))
    u_end = env_u(-72)
    arr("HERA_ENVG", "uint32_t", [round((1 << 24) * 10 ** (env_db_at(i * ENV_U_STEP) / 20)) if i * ENV_U_STEP < u_end else 0
                                  for i in range(ENV_G_N + 1)], 8,
        "/* the decay's / release's curve (measured): at i / 128 of its -20 dB time, the way left, Q24 (0 from %.3f: -72 dB) */" % u_end)
    L.append("#define HERA_ENVG_END %du        /* .. where it ends (Q22 of its -20 dB time) */" % round(u_end * (1 << 22)))
    L.append("#define HERA_ENVU60 %du          /* .. where it is -%.0f dB (the CONTOUR graph's segment ends there) */" % (round(env_u(-DB_FALL) * (1 << 22)), DB_FALL))
    arr("HERA_A_V3", "uint8_t", remap_env(t_att_old, t_att), 16,
        "/* a patch of format 3 or older: ATTACK -> the one with its whole time */")
    arr("HERA_D_V3", "uint8_t", remap_env(lambda v: t_dr_old(v) * 40 / 60, lambda v: env_u(-40) * t_dec20(v)), 16,
        "/* .. DECAY -> the one with its time to -40 dB */")
    arr("HERA_R_V3", "uint8_t", remap_env(lambda v: t_dr_old(v) * 40 / 60, lambda v: env_u(-40) * t_rel20(v)), 16,
        "/* .. RELEASE -> the same */")
    arr("HERA_LFOD", "uint16_t", [32767 if v == 0 else max(1, round(32767 * CTL / (LFOD_MAX * (v / 127.0) ** 2 * FS)))
                                 for v in range(128)], 12,
        "/* LFO DELAY 0..127 -> the fade-in's rise a block, Q15 (0 .. %.0f s) */" % LFOD_MAX)
    arr("HERA_VCA", "uint16_t", [round(4096 * 10 ** ((VCA_DB0 + (VCA_DB1 - VCA_DB0) * v / 127) / 20)) for v in range(128)], 12,
        "/* VCA LEVEL 0..127 -> gain, Q12 (%.0f dB .. +%.0f dB) */" % (VCA_DB0, VCA_DB1))

    # the CONTOUR graph (duo_app.c da_contour): times, widths on a log scale, the shapes
    ms4 = [[round(t_att(v) * 4000) for v in range(128)], [round(t_dr(v) * 4000) for v in range(128)],
           [round(t_r60(v) * 4000) for v in range(128)]]
    t_lo, t_hi = min(t_att(0), t_dr(0), t_r60(0)), max(t_att(127), t_dr(127), t_r60(127))
    lw = lambda t: ENV_W0 + (ENV_W1 - ENV_W0) * math.log(t / t_lo) / math.log(t_hi / t_lo)
    w = [[round(lw(t_att(v))) for v in range(128)], [round(lw(t_dr(v))) for v in range(128)], [round(lw(t_r60(v))) for v in range(128)]]
    arr2("HERA_ENVMS4", "__attribute__((unused)) uint32_t", ms4, 8,
         "/* the CONTOUR: [ATTACK, DECAY, RELEASE][0..127] -> its time, ms x 4 (the attack whole, the others to -60 dB) */")
    arr2("HERA_ENVW", "__attribute__((unused)) uint8_t", w, 16, "/* .. its width, pixels, on a log time scale */")
    arr("HERA_ENVSA", "__attribute__((unused)) int16_t", [round(4096 * (i / 16) ** ENV_ATT_POW) for i in range(17)], 17,
        "/* .. the attack's shape: 17 points, Q12 of the peak ((t / T)^%.2f) */" % ENV_ATT_POW)
    arr("HERA_ENVSD", "__attribute__((unused)) int16_t", [round(4096 * 10 ** (env_db_at(env_u(-DB_FALL) * i / 16) / 20)) for i in range(17)], 17,
        "/* .. the decay's / release's: 17 points to -%.0f dB, Q12 of the way left (the measured curve) */" % DB_FALL)
    L.append("#define HERA_SUSK %d               /* SUSTAIN 0..127 -> its level, Q23, a step (%.3f of the peak at 127) */"
             % (round(ENV_SUS_TOP * (1 << 23) / 127), ENV_SUS_TOP))

    rows = []
    for rv in list(range(0, 121, 8)) + [127]:
        rows.append([round(8 * max(-80.0, response_db(2 ** ((c - 48) * 1.5 / 12.0) / 2 ** (res_shift(rv) / 1200), rv))) for c in range(73)])
    arr2("HERA_GRAPH", "__attribute__((unused)) int16_t", rows, 19,
         "/* the VCF page's response: RESONANCE 0, 8 .. 120, 127 x the frequency re the cutoff (-6 .. +3 octaves, 1.5 semitones a column), dB x 8 */")
    pathlib.Path(path).write_text("\n".join(L) + "\n")
    print("wrote", path, " cutoff 0 / 64 / 127: %.0f / %.0f / %.0f Hz; k sings from RESONANCE %d" %
          (cut_hz(0), cut_hz(64), cut_hz(127), res_sings()))


if __name__ == "__main__":
    emit(sys.argv[1] if len(sys.argv) > 1 else HERE.parent / "firmware" / "src" / "eng_hera_tables.h")
