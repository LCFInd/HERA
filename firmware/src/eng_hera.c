/* SPDX-License-Identifier: GPL-3.0-only
 * HERA: a six-voice polysynth in the style of the Roland Juno-106 (its panel and its voice circuit). Built on the patch
 * hand-off, the factory slots and the app DUO made for the Pro-One (eng_duo.c, kept in DUO's repository): the names the
 * rest of the firmware calls (duo_cur, duo_set_patch, DP_SIZE, DUO_FACTORY ...) are this file's too, so the app, the
 * storage, the projects and the sequencer work on HERA's patch unchanged. It builds and runs on the host
 * (tests/hera_test.c); not yet heard on an FM-1.
 *
 * Signal path:
 *   per voice   DCO (SAW and / or PULSE, each through its shelf (a corner following the note: the measured DCO), the
 *               pulse's width by PWM: MANUAL or LFO; SUB an octave down; NOISE) -> mixer
 *               -> VCF (the 80017A's IR3109: four one-pole sections, resonance fed back from the fourth, a tanh at the
 *               input) -> VCA (the envelope, or GATE) -> out
 *   per track   (fx.c mix_part, hera_post) HPF (0 bass boost, 1 flat, 2, 3 high pass) -> CHORUS (OFF, I, II: a BBD line,
 *               the two sides on opposite phases of a triangle) -> the track's stereo
 *   one ENV (ADSR) drives the VCF (ENV, its polarity +/-) and the VCA (ENV mode); one LFO (the track's, triangle, RATE =
 *   the track's LFO RATE, so CLOCK LFO still clocks the sequencer) with the 106's DELAY fade, to the DCO's pitch (DCO LFO),
 *   the pulse width (PWM in LFO mode) and the VCF (VCF LFO).
 *
 * The numbers: tools/hera_model.py -> eng_hera_tables.h (Roland's published ranges; every other number an estimate to
 * measure on a real Juno-106).
 *
 * Still to do: measure a Juno-106 and correct the model; a test on the FM-1 (its CPU at six voices: fx.c ENG_VCOST); the
 * SysEx patch import (the 106's 18 bytes: hera_from_106 is here, nothing calls it yet); the USB editor's page. */
#define ENGI_HERA (13u + FELUCCA_SLICE)  /* engines.c ENGINES[]: HERA's place (DUO's in DUO's firmware) */
#define ENGI_DUO ENGI_HERA               /* (the app's name for its engine, from DUO) */
#ifndef HERA_SPREAD
#define HERA_SPREAD 1                    /* each voice's fixed detune (0: none, for the measurements of tests/hera_test.c) */
#endif
#define HERA_POLY 6                      /* POLY plays six voices, as the 106 */
#define DUO_POLY HERA_POLY
#include "eng_hera_tables.h"             /* tools/hera_model.py */
#define DP_SIZE 32u
#define DUO_NFACTORY 12u                /* the factory sounds H1..H12 */
#define DUO_OWN 10u                     /* SLOT 10: the track's own patch (as DUO's: SLOT 0..9, 11, 12 the factory sounds) */
#define DUO_SLOTS 13u
static uint32_t duo_slot_of(uint32_t n) { return n < 10u ? n : n + 1u; }
static int32_t duo_fac(int32_t s) { return s >= 0 && s < 10 ? s : s > (int32_t)DUO_OWN && s < (int32_t)DUO_SLOTS ? s - 1 : -1; }

enum {                                  /* the patch's bytes: the 106's sliders (0..127) in its SysEx order, then its switches */
    HR_LFOD,                            /* LFO DELAY */
    HR_DLFO,                            /* DCO LFO: the vibrato's depth */
    HR_PWM,                             /* PWM: the width (MANUAL) or the LFO's depth on it (LFO) */
    HR_NOISE,                           /* NOISE level */
    HR_FREQ,                            /* VCF FREQ */
    HR_RES,                             /* VCF RES */
    HR_ENV,                             /* VCF ENV: the envelope's depth (its polarity: HR_ENVP) */
    HR_FLFO,                            /* VCF LFO */
    HR_KYBD,                            /* VCF KYBD: 127 = the keys 1:1 */
    HR_VCA,                             /* VCA LEVEL */
    HR_A, HR_D, HR_S, HR_R,             /* ENV */
    HR_SUB,                             /* SUB level */
    HR_RANGE,                           /* 0 16', 1 8', 2 4' */
    HR_PULSE, HR_SAW,                   /* 0 / 1 */
    HR_CHO,                             /* CHORUS: 0 OFF, 1 I, 2 II */
    HR_PWMM,                            /* PWM mode: 0 LFO, 1 MANUAL */
    HR_VCAM,                            /* VCA mode: 0 ENV, 1 GATE */
    HR_ENVP,                            /* VCF ENV polarity: 0 +, 1 - */
    HR_HPF,                             /* HPF 0..3 */
    HR_TUNE,                            /* 64 = A 440, +-100 cents */
    HR_FBEND,                           /* the bender's depth into the VCF (the 106's BEND SENS VCF) */
    DP_DTYPE, DP_DTONE, DP_DOUT,        /* the DRIVE's TYPE (0 SOFT, 1 TUBE, 2 DIST), TONE, OUTPUT (64 = x1): fx.c track_dist, as DUO's */
    HR_FMT,                             /* the patch's format: 4 (1: v0.1.0, v0.2.0; 2: v0.3.0; 3: v0.4.0: duo_sanitize) */
    DP_NUM
};
#define HERA_FMT 4u

static uint8_t duo_patch[NTRK][DP_SIZE];          /* the tracks' own patches (main loop writes, then duo_pgen) */
static volatile uint8_t duo_pgen[NTRK];
static struct {                                   /* the patch as the audio ISR plays it (taken at a block's start) */
    uint8_t p[DP_SIZE];
    uint8_t gen, ok;
    int16_t slot;
} duo_eff[NTRK];
static uint8_t duo_own_ok;                        /* bit tr: duo_patch[tr] was set (else OWN plays factory patch 0) */
static int32_t hera_nst[NTRK] = {0x1B2C3D5, 0x2C3D4E7, 0x3D4E5F9, 0x0E1F2A3};
static int32_t hera_nbuf[NTRK][CTL];               /* the track's noise this block (the 106 has one noise source) */
static int32_t hera_sm[NTRK][2];                   /* the smoothed FREQ and RES (Q16) */
static uint8_t hera_sm_ok;
static int32_t hera_lfo[NTRK];                     /* the LFO this block, the DELAY's fade in it (Q15) */
static int32_t hera_fade[NTRK];                    /* the DELAY's fade (Q15) */
static int32_t midi_bend_q8[NTRK];                /* (voice.c's: the bender, Q8 semitones) */

static uint32_t duo_max(uint32_t i)
{
    static const uint8_t MAXV[DP_NUM] = {127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127,
                                         2, 1, 1, 2, 1, 1, 1, 3, 127, 127, 2, 127, 127, HERA_FMT};
    return i < DP_NUM ? MAXV[i] : 0u;
}

/* a patch of format 1 (v0.1.0, v0.2.0: FREQ and RESONANCE on the old laws) or 2 (v0.3.0: RESONANCE's) -> format 3: RESONANCE
 * to the same feedback, FREQ to put the cutoff, lifted by that resonance (the measured law), where it was */
static void hera_migrate(uint8_t *v)
{
    uint32_t f, best = 0, r2 = HERA_RES_V2[v[HR_RES] & 127u];
    int32_t want = v[HR_FMT] == 1u ? HERA_CUT_V1[v[HR_FREQ] & 127u] : HERA_CUT[v[HR_FREQ] & 127u], bd = 0x7FFFFFFF;
    for (f = 0; f < 128u; f++) {
        int32_t d = HERA_CUT[f] + HERA_RSH[r2] - want;
        d = d < 0 ? -d : d;
        if (d < bd) {
            bd = d;
            best = f;
        }
    }
    v[HR_FREQ] = (uint8_t)best;
    v[HR_RES] = (uint8_t)r2;
}

static void duo_sanitize(uint8_t *v)
{
    uint32_t i;
    if (v[HR_FMT] == 1u || v[HR_FMT] == 2u)
        hera_migrate(v);
    if (v[HR_FMT] >= 1u && v[HR_FMT] <= 3u) {             /* (up to v0.4.0: the envelope's old laws) the same times */
        v[HR_A] = HERA_A_V3[v[HR_A] & 127u];
        v[HR_D] = HERA_D_V3[v[HR_D] & 127u];
        v[HR_R] = HERA_R_V3[v[HR_R] & 127u];
    }
    v[HR_FMT] = HERA_FMT;
    for (i = 0; i < DP_SIZE; i++)
        v[i] = i < DP_NUM ? (uint8_t)(v[i] > duo_max(i) ? duo_max(i) : v[i]) : 0;
}

/* the Juno-106's patch (its SysEx 0x30 message's 18 bytes: the 16 sliders, then SW1 and SW2) -> HERA's; *lfo_rate the LFO
 * RATE slider (the track's RATE: the caller's). SW1: bits 0..2 16' 8' 4', 3 PULSE, 4 SAW, 5 chorus OFF, 6 chorus I (else
 * II); SW2: 0 PWM MANUAL, 1 VCA GATE, 2 ENV -, 3..4 HPF 3 - n */
static __attribute__((unused)) void hera_from_106(const uint8_t *j, uint8_t *v, uint8_t *lfo_rate)
{
    static const uint8_t SL[15] = {HR_LFOD, HR_DLFO, HR_PWM, HR_NOISE, HR_FREQ, HR_RES, HR_ENV, HR_FLFO, HR_KYBD, HR_VCA,
                                   HR_A, HR_D, HR_S, HR_R, HR_SUB};
    uint32_t i, s1 = j[16], s2 = j[17];
    memset(v, 0, DP_SIZE);
    *lfo_rate = (uint8_t)(j[0] & 127u);
    for (i = 0; i < 15u; i++)
        v[SL[i]] = (uint8_t)(j[i + 1] & 127u);
    v[HR_RANGE] = s1 & 4u ? 2 : s1 & 2u ? 1 : 0;
    v[HR_PULSE] = (s1 >> 3) & 1u;
    v[HR_SAW] = (s1 >> 4) & 1u;
    v[HR_CHO] = s1 & 32u ? 0 : s1 & 64u ? 1 : 2;
    v[HR_PWMM] = s2 & 1u;
    v[HR_VCAM] = (s2 >> 1) & 1u;
    v[HR_ENVP] = (s2 >> 2) & 1u;
    v[HR_HPF] = (uint8_t)(3u - ((s2 >> 3) & 3u));
    v[HR_TUNE] = 64;
    v[DP_DTONE] = v[DP_DOUT] = 64;
    duo_sanitize(v);
}

/* --------------------------------------------------------- factory patches --- */
/* (original sounds in the 106's manner, not Roland's factory patches) */
#define SIXP(dly, dlfo, pwm, noi, frq, res, env, flfo, kyb, vca, a, d, s, r, sub, rng, pls, saw, cho, pwmm, vcam, envp, hpf) \
    {dly, dlfo, pwm, noi, frq, res, env, flfo, kyb, vca, a, d, s, r, sub, rng, pls, saw, cho, pwmm, vcam, envp, hpf, 64, 0, \
     0, 64, 64, HERA_FMT}
static const uint8_t DUO_FACTORY[DUO_NFACTORY][DP_SIZE] = {
    /*   dly dlfo pwm noi frq res env flfo kyb vca  A   D   S   R  sub rng pls saw cho pwmm vcam envp hpf */
    SIXP(0,  0,  0,  0, 127,  0,  0, 0,   0, 106, 0,  0, 127, 0, 0,  1,  0,  1,  0,  0,  0,  0,  1),    /* 0 INIT: SAW 8', open, S only */
    SIXP(70, 12, 60, 0, 66, 7, 0, 0, 60, 106, 46, 33, 110, 28, 0, 1, 1, 1, 2, 0, 0, 0, 2),    /* 1 STRINGS */
    SIXP(0, 0, 40, 0, 40, 37, 52, 0, 40, 122, 0, 15, 30, 0, 110, 0, 1, 0, 0, 1, 0, 0, 1),   /* 2 SUB BASS */
    SIXP(40, 0, 80, 0, 61, 10, 10, 0, 60, 88, 30, 33, 110, 17, 30, 1, 1, 0, 1, 0, 0, 0, 1),   /* 3 PWM PAD */
    SIXP(0, 0, 60, 0, 72, 0, 0, 0, 80, 80, 0, 0, 127, 0, 90, 1, 1, 0, 1, 1, 1, 0, 0),   /* 4 ORGAN */
    SIXP(0, 0, 0, 0, 45, 72, 66, 0, 90, 118, 0, 13, 0, 0, 0, 1, 0, 1, 2, 0, 0, 0, 1),   /* 5 PLUCK */
    SIXP(60, 18, 0, 0, 56, 127, 0, 0, 127, 127, 24, 20, 110, 0, 0, 1, 0, 0, 1, 0, 0, 0, 2),    /* 6 WHISTLE */
    SIXP(0,  0,  0,  127, 33, 100, 90, 30, 0, 100, 62, 60, 60, 52, 0, 1, 0,  0,  2,  0,  0,  0,  3),    /* 7 WIND */
    SIXP(0, 0, 0, 0, 48, 46, 70, 0, 70, 112, 0, 10, 20, 0, 64, 1, 0, 1, 1, 0, 0, 0, 1),   /* 8 POLY ARP */
    SIXP(0, 0, 0, 0, 42, 25, 76, 0, 50, 122, 0, 18, 30, 0, 100, 0, 0, 1, 0, 0, 0, 0, 1),   /* 9 BASS */
    SIXP(0,  0,  50, 0,  46, 35, 70, 0,  70, 120, 0,  20, 50, 0, 80, 0,  1,  1,  0,  1,  0,  0,  1),   /* 10 SEQ BASS (SLOT 11) */
    SIXP(30, 20, 40, 0,  59, 25, 30, 0,  80, 120, 2,  26, 90, 0, 60, 1,  1,  1,  1,  0,  0,  0,  1),   /* 11 UNISON LEAD (SLOT 12) */
};
/* the arpeggiator a factory sound sets (duo_app.c da_factory_extras): MODE RATE OCT GATE, and the LFO RATE */
static const uint8_t DUO_ARPX[DUO_NFACTORY][5] = {
    {0, 2, 1, 64, 50}, {0, 2, 1, 64, 52}, {0, 2, 1, 64, 50}, {0, 2, 1, 64, 40}, {0, 2, 1, 64, 50}, {0, 2, 1, 64, 50},
    {0, 2, 1, 64, 66}, {0, 2, 1, 64, 30}, {1, 2, 2, 60, 96}, {0, 2, 1, 64, 50}, {0, 2, 1, 64, 96}, {0, 2, 1, 64, 62},
};
/* the PRESETS browser's names; E7 = SLOT; the loudness and the filter are the patch's (the envelope, the VCF) */
static const preset_t DUO_PRESETS[DUO_NFACTORY] = {
    {"INIT", {0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 127, 0}, 0, 1, FX(0, 0, 0, 0), PAT(0)},   /* (a blank start: MONO, no FX) */
    {"STRINGS", {0, 0, 0, 0, 0, 0, 0, 1}, {0, 0, 127, 0}, 0, 0, FX(0, 0, 0, 45), PAT(0)},
    {"SUB BASS", {0, 0, 0, 0, 0, 0, 0, 2}, {0, 0, 127, 0}, 0, 1, FX(0, 0, 0, 5), PAT(2)},
    {"PWM PAD", {0, 0, 0, 0, 0, 0, 0, 3}, {0, 0, 127, 0}, 0, 0, FX(0, 0, 20, 50), PAT(0)},
    {"ORGAN", {0, 0, 0, 0, 0, 0, 0, 4}, {0, 0, 127, 0}, 0, 0, FX(0, 0, 0, 30), PAT(0)},
    {"PLUCK", {0, 0, 0, 0, 0, 0, 0, 5}, {0, 0, 127, 0}, 0, 0, FX(0, 0, 35, 30), PAT(0)},
    {"WHISTLE", {0, 0, 0, 0, 0, 0, 0, 6}, {0, 0, 127, 0}, 0, 1, FX(0, 0, 25, 40), PAT(0)},
    {"WIND", {0, 0, 0, 0, 0, 0, 0, 7}, {0, 0, 127, 0}, 0, 0, FX(0, 0, 0, 60), PAT(0)},
    {"POLY ARP", {0, 0, 0, 0, 0, 0, 0, 8}, {0, 0, 127, 0}, 0, 0, FX(0, 0, 45, 30), PAT(0)},
    {"BASS", {0, 0, 0, 0, 0, 0, 0, 9}, {0, 0, 127, 0}, 0, 1, FX(10, 0, 0, 5), PAT(0)},
    {"SEQ BASS", {0, 0, 0, 0, 0, 0, 0, 11}, {0, 0, 127, 0}, 0, 1, FX(15, 0, 10, 10), PAT(0)},
    {"UNISON LEAD", {0, 0, 0, 0, 0, 0, 0, 12}, {0, 0, 127, 0}, 0, 1, FX(0, 0, 30, 30), PAT(0)},
};

/* track tr's own patch = v (sanitized; main loop). The ISR takes it at its next block */
static void duo_set_patch(uint32_t tr, const uint8_t *v)
{
    uint8_t s[DP_SIZE];
    tr %= NTRK;
    memcpy(s, v, DP_SIZE);
    duo_sanitize(s);
    memcpy(duo_patch[tr], s, DP_SIZE);
    duo_own_ok |= (uint8_t)(1u << tr);
    RING_PUBLISH();
    duo_pgen[tr]++;
}

/* the patch that track tr plays with SLOT s: the factory one it names, else the track's own (never set: factory 0) */
static const uint8_t *duo_cur(uint32_t tr, int32_t s)
{
    tr %= NTRK;
    if (duo_fac(s) >= 0)
        return DUO_FACTORY[duo_fac(s)];
    return (duo_own_ok & (1u << tr)) ? duo_patch[tr] : DUO_FACTORY[0];
}

/* ----------------------------------------------------------------- block --- */
/* once a block and part: the patch the ISR plays, the knobs' glide, the LFO and its DELAY's fade, the noise */
static void hera_block(track_t *t)
{
    uint32_t tr = (uint32_t)(t - trk), i;
    int16_t s;
    const uint8_t *g;
    if (tr >= NTRK)
        return;
    s = t->p[P_E7];
    if (!duo_eff[tr].ok || duo_eff[tr].slot != s || (duo_fac(s) < 0 && duo_eff[tr].gen != duo_pgen[tr])) {
        duo_eff[tr].gen = duo_pgen[tr];
        memcpy(duo_eff[tr].p, duo_cur(tr, s), DP_SIZE);
        duo_eff[tr].slot = s;
        duo_eff[tr].ok = 1;
    }
    g = duo_eff[tr].p;
    for (i = 0; i < NVOICE && !t->v[i].active; i++)
        ;
    {   /* FREQ and RES: one encoder click glides over ~200 ms; silent = snap */
        static const uint8_t KN[2] = {HR_FREQ, HR_RES};
        uint32_t j;
        for (j = 0; j < 2u; j++) {
            int32_t want = (int32_t)g[KN[j]] << 16, d = want - hera_sm[tr][j], st;
            if (i == NVOICE || !(hera_sm_ok & (1u << tr))) {
                hera_sm[tr][j] = want;
                continue;
            }
            st = d >= 0 ? (int32_t)(((int64_t)d * 238) >> 16) : -(int32_t)(((int64_t)-d * 238) >> 16);
            if (!st)
                st = d > 0 ? 1 : d < 0 ? -1 : 0;
            hera_sm[tr][j] += st;
        }
        if (i == NVOICE)
            hera_sm_ok &= (uint8_t)~(1u << tr);
        else
            hera_sm_ok |= (uint8_t)(1u << tr);
    }
    hera_fade[tr] = hera_fade[tr] + (int32_t)HERA_LFOD[g[HR_LFOD] & 127u];
    if (hera_fade[tr] > 32767)
        hera_fade[tr] = 32767;
    hera_lfo[tr] = mulq15(osc_tri(t->lfo_ph), hera_fade[tr]);       /* the 106's LFO: a triangle */
    if (i == NVOICE)
        return;
    for (i = 0; i < CTL; i++)                           /* (also the circuit's own hiss, -78 dB into each VCF: hera_render) */
        hera_nbuf[tr][i] = (int32_t)(noise32(&hera_nst[tr]) >> 16) - 32768;
}

/* ----------------------------------------------------------------- voice --- */
/* Voice state: ph[0] the DCO's phase, ph[1] the sub's flip-flop (bit 0), ph[2] the envelope's place in its stage (the
 * attack's phase, Q24; the decay's or release's time on its curve, Q22 of its -20 dB time); s[0..3] the VCF's sections
 * (signal x 256), s[4] the envelope (stage << 24 | level Q23: 0 off, 1 attack, 2 decay / sustain, 3 release; in the
 * release the level it started from), s[5] the VCA's level at the
 * last block's end (Q15), s[6] and s[7] the saw's and the pulse's shelves (their low passes, signal). HERA owns its loudness (engine_t.ownenv): the voice ends when the VCA has closed. */
#define DUO_LVL(sv) ((sv) & 0xFFFFFF)
#define DUO_STG(sv) ((uint32_t)(sv) >> 24)
#define HERA_PEAK (1 << 23)

/* the decay's / release's curve (measured: tools/hera_model.py) at u (Q22 of its -20 dB time): the way left, Q24 */
static uint32_t hera_g(uint32_t u)
{
    uint32_t i = u >> 15, f = u & 0x7FFFu;
    if (u >= HERA_ENVG_END)
        return 0;
    return HERA_ENVG[i] - (uint32_t)(((uint64_t)(HERA_ENVG[i] - HERA_ENVG[i + 1]) * f) >> 15);
}

/* the envelope's level now (Q23) from its state (s[4], ph[2]): in the release s[4] holds the level it started from */
static int32_t hera_env_now(int32_t sv, uint32_t ph2)
{
    int32_t e = DUO_LVL(sv);
    if (DUO_STG(sv) == 3u)
        e = (int32_t)(((uint64_t)(uint32_t)e * hera_g(ph2)) >> 24);
    return e;
}

static void hera_note_on(track_t *t, voice_t *v)
{
    uint32_t tr = (uint32_t)(t - trk) % NTRK, i;
    int any = 0;
    for (i = 0; i < NVOICE; i++)                       /* the DELAY starts again when a key is struck with none held */
        any |= t->v[i].gate && &t->v[i] != v;
    if (!any)
        hera_fade[tr] = 0;
    if (!DUO_STG(v->s[4]) && !DUO_LVL(v->s[4]) && !v->s[5]) {   /* from silence: the VCF from rest */
        v->s[0] = v->s[1] = v->s[2] = v->s[3] = v->s[6] = v->s[7] = 0;
        v->ph[1] = 0;
        if ((duo_eff[tr].ok ? duo_eff[tr].p : duo_cur(tr, t->p[P_E7]))[HR_RES] >= 100u)   /* it will sing: a nudge to start from */
            v->s[0] = (noise32(&hera_nst[tr]) & 0x80000000u) ? 200 * 256 : -200 * 256;
    }
    /* the envelope attacks from where it is (the 106's: a retrigger): stage 1 and the level, marked (0x80) for hera_env to
     * find the attack's phase there (ph[2]: the host puts it back after a retrigger's note_on) */
    v->s[4] = (int32_t)(0x81u << 24) | hera_env_now(v->s[4], v->ph[2]);
}

/* the envelope, once a block (measured: tools/hera_model.py, tools/hera_env_fit.py): the attack a phase that rises in a
 * straight line, its level that phase on a curve ((t / T)^1.49); the decay the measured curve over the way from the peak to
 * SUSTAIN, the release over the way from where it was let go to 0 (the same curve, its own times). Level Q23 */
static int32_t hera_env(int32_t *sv, uint32_t *ph2, uint32_t a, uint32_t d, uint32_t su, uint32_t r, int gate)
{
    uint32_t st = DUO_STG(*sv), p = *ph2;
    int32_t e = DUO_LVL(*sv), sus = (int32_t)((su & 127u) * HERA_SUSK), lv;
    if (st & 0x80u) {                                 /* a new attack from e: its phase where its curve has that level */
        uint32_t k = (uint32_t)e >> 15, f = (uint32_t)e & 0x7FFFu;
        p = k >= 256u ? 1u << 24 : ((uint32_t)HERA_ENVAI[k] << 9) + (uint32_t)(((((int32_t)HERA_ENVAI[k + 1] - (int32_t)HERA_ENVAI[k]) << 9) * (int32_t)f) >> 15);
        st = 1;
    }
    if (!gate && st && st != 3u) {
        st = 3;                                       /* the release: from here (kept in s[4]), its curve from its start */
        p = 0;
    }
    switch (st) {
    case 1:
        p += HERA_ENVA[a & 127u];
        if (p >= (1u << 24)) {
            e = HERA_PEAK;
            st = 2;
            p = 0;
        } else {
            uint32_t k = p >> 16, f = p & 0xFFFFu;
            e = (int32_t)((HERA_ENVAP[k] << 8) + ((((int32_t)HERA_ENVAP[k + 1] - (int32_t)HERA_ENVAP[k]) * (int32_t)f) >> 8));
        }
        lv = e;
        break;
    case 2:
        p = p >= HERA_ENVG_END ? HERA_ENVG_END : p + HERA_ENVDU[d & 127u];
        e = sus + (int32_t)(((int64_t)(HERA_PEAK - sus) * hera_g(p)) >> 24);
        lv = e;
        break;
    case 3:
        p += HERA_ENVRU[r & 127u];
        lv = (int32_t)(((uint64_t)(uint32_t)e * hera_g(p)) >> 24);
        if (p >= HERA_ENVG_END || !lv) {                  /* the curve's end (-72 dB): done */
            e = lv = 0;
            st = 0;
            p = 0;
        }
        break;
    default:
        lv = e = 0;
        break;
    }
    *sv = (int32_t)(st << 24) | (e & 0xFFFFFF);
    *ph2 = p;
    return lv;
}

/* the voice ends when its VCA has closed (engine_t.done) */
static int hera_done(track_t *t, voice_t *v)
{
    (void)t;
    return !v->s[5] && (!v->gate || !DUO_STG(v->s[4]));   /* (ENV: the envelope's end; GATE: the key let go) */
}

/* each voice a few cents off, fixed (the six DCOs' and VCFs' spread), cents */
static const int8_t HERA_DETUNE[NVOICE] = {0, 2, -2, 3, -1, 1, -3, 0};

/* the sequencer's ACCENT (velocity 120 and up), as DUO's: a deeper sweep, +2.5 dB. Below it velocity does nothing, as on
 * the 106 */
#define DUO_ACC_VEL 120u
#define HERA_ACC_ENV 32
#define HERA_ACC_AMP 21845

/* a * k / 65536 rounded */
static inline int32_t hera_mulr(int32_t a, uint32_t k)
{
    return (int32_t)(((a >> 16) * (int32_t)k) + (int32_t)(((uint32_t)(a & 0xFFFF) * k + 32768u) >> 16));
}

static void hera_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    uint32_t tr = (uint32_t)(t - trk) % NTRK, i, vi = (uint32_t)(v - t->v) % NVOICE;
    const uint8_t *g = duo_eff[tr].p;
    int32_t mix[CTL], yb[CTL];
    int32_t env, lfo = hera_lfo[tr], amp0 = v->s[5], amp1, lc, gs, gp, gsub, gn, dp, lv, ss = v->s[6], sp = v->s[7];
    uint32_t inc, pw, ph = v->ph[0], sub = v->ph[1] & 1u, gss, gsp;
    int32_t s0 = v->s[0], s1 = v->s[1], s2 = v->s[2], s3 = v->s[3];
    int acc = v->vel >= DUO_ACC_VEL;
    if (n > CTL)
        n = CTL;
    env = hera_env(&v->s[4], &v->ph[2], g[HR_A], g[HR_D], g[HR_S], g[HR_R], v->gate);   /* Q23 */

    /* the DCO's pitch: RANGE, the LFO's vibrato (squared: +-1 octave at 127), TUNE, the voice's own few cents */
    {
        int32_t dl = (int32_t)g[HR_DLFO] * g[HR_DLFO], vib = (int32_t)(((int64_t)lfo * dl) >> 15) * 192 / 16129;
        int32_t ct = ((int32_t)g[HR_TUNE] - 64) * 100 / 64 + (HERA_SPREAD ? HERA_DETUNE[vi] : 0);
        dp = clamp(m->pitch16 + ((int32_t)g[HR_RANGE] - 1) * 192 + vib, 0, 2047);
        inc = cents_inc(dp, ct, m->fine);
    }
    /* the pulse's width: 50 % at 0, 2 % at 127 (a phase: the share of the cycle it is high); LFO mode: PWM the LFO's depth */
    {
        int32_t x = (int32_t)g[HR_PWM] * 258;                     /* Q15 */
        if (!g[HR_PWMM])
            x = mulq15(x, (lfo + 32768) >> 1);
        pw = HERA_PW0 - (uint32_t)(((int64_t)x * HERA_PW_SPAN) >> 15);
    }
    /* the levels (measured: tools/hera_model.py), the DCO's fall up the keyboard on them; each wave's shelf, its corner
     * following the note (its G: once a block) */
    lv = HERA_DCO_LVL[dp >> 4];
    gs = g[HR_SAW] ? (g[HR_PULSE] ? HERA_GS_MIX : HERA_GS_SOLO) : 0;
    gp = g[HR_PULSE] ? (g[HR_SAW] ? HERA_GP_MIX : HERA_GP_SOLO) : 0;
    gs = (gs * lv) >> 14;
    gp = (gp * lv) >> 14;
    gss = HERA_SHG_SAW[dp >> 4];
    gsp = HERA_SHG_PUL[dp >> 4];
    gsub = (int32_t)g[HR_SUB] * 129;                              /* (0.5 at 127) */
    gn = (int32_t)g[HR_NOISE] * 103;                              /* (0.4 at 127) */

    for (i = 0; i < n; i++) {
        int32_t x = 0, sw;
        uint32_t p0 = ph;
        ph += inc;
        if (ph < p0)
            sub ^= 1u;                                            /* the sub flips at the saw's reset */
        sw = osc_saw(ph, inc);
        if (gs) {
            /* the shelf: a + (1 - a) x a one-pole low pass (TPT) */
            int32_t vv = hera_mulr(sw - ss, gss), lp = vv + ss;
            ss = lp + vv;
            x += ((lp + (((sw - lp) * HERA_SH_SAW_A) >> 13)) * gs) >> 15;
        }
        if (gp) {
            int32_t pu = sw - osc_saw(ph + pw, inc);             /* the saw against a threshold: a pulse, no DC */
            int32_t vv = hera_mulr(pu - sp, gsp), lp = vv + sp;
            sp = lp + vv;
            x += ((lp + (((pu - lp) * HERA_SH_PUL_A) >> 13)) * gp) >> 15;
        }
        if (gsub) {
            uint32_t sp = (sub << 31) | (ph >> 1), si = inc >> 1;
            x += ((osc_saw(sp, si) - osc_saw(sp + 0x80000000u, si)) * gsub) >> 15;
        }
        x += gn ? (hera_nbuf[tr][i] * gn) >> 15 : hera_nbuf[tr][i] >> 13;   /* (no NOISE: the hiss, +-4, lets RES sing) */
        mix[i] = x;
    }
#ifdef HERA_DCO_TAP
    HERA_DCO_TAP(mix, n);                                         /* (tests/hera_test.c: the DCO before the VCF) */
#endif

    /* the VCF's cutoff (MIDI x 16): FREQ, ENV (+/-), KYBD (1:1 at 127, from middle C), VCF LFO, the bender, the host's routings */
    {
        int32_t kn = hera_sm[tr][0], i0 = kn >> 16, fr = (kn >> 8) & 255, e15 = env >> 8, ed;
        lc = HERA_CUT[i0];
        if (i0 < 127)
            lc += ((HERA_CUT[i0 + 1] - lc) * fr) >> 8;
        ed = ((e15 * (int32_t)g[HR_ENV]) / 127 * HERA_ENV_P16) >> 15;
        if (acc)
            ed += ((e15 * HERA_ACC_ENV / 127) * HERA_ENV_P16) >> 15;
        lc += g[HR_ENVP] ? -ed : ed;
        lc += (v->pitch_cur - HERA_KBD_NOTE0 * 16) * (int32_t)g[HR_KYBD] / 127;
        lc += ((lfo * (int32_t)g[HR_FLFO]) / 127 * HERA_LFO_P16) >> 15;
        lc += midi_bend_q8[tr] * (int32_t)g[HR_FBEND] / 254 * 16 / 256 * 4;   /* (the cutoff twice the bend at 127) */
        lc += (m->cutoff * 55) >> 10;
        {   /* the resonance lifts the cutoff (measured: its peak rises with it) */
            int32_t kq = hera_sm[tr][1], ri = kq >> 16, rf = (kq >> 8) & 255;
            lc += HERA_RSH[ri] + (ri < 127 ? ((HERA_RSH[ri + 1] - HERA_RSH[ri]) * rf) >> 8 : 0);
        }
        lc = clamp(lc, 0, HERA_FC_MAX16);
    }
    {
        /* the IR3109: four TPT one-pole sections (G = g / (1 + g)), the fourth's output fed back by k, solved without a
         * delay in the loop: y4 = G^4 u + G^3 (1 - G) s0 + G^2 (1 - G) s1 + G (1 - G) s2 + (1 - G) s3; u = (x - k S) /
         * (1 + k G^4), then a tanh at the input (the OTAs' limit: it holds the self-oscillation). States are signal x 256. */
        uint32_t ix = (uint32_t)lc >> 4, fr = (uint32_t)lc & 15u, G16, om;
        int32_t c0, c1, c2, c3, k12, kin, inv14, g2, g3, g4;
        int32_t kq = hera_sm[tr][1], ki = kq >> 16, kf = (kq >> 8) & 255;
        G16 = HERA_G[ix] + (uint32_t)(((int32_t)(HERA_G[ix + 1] - HERA_G[ix]) * (int32_t)fr) >> 4);
        om = 65536u - G16;
        g2 = (int32_t)(((uint32_t)G16 * G16) >> 16);
        g3 = (int32_t)(((uint32_t)g2 * G16) >> 16);
        g4 = (int32_t)(((uint32_t)g3 * G16) >> 16);
        c0 = (int32_t)(((uint32_t)g3 * om) >> 18);                /* Q14 */
        c1 = (int32_t)(((uint32_t)g2 * om) >> 18);
        c2 = (int32_t)(((uint32_t)G16 * (om >> 2)) >> 16);
        c3 = (int32_t)(om >> 2);
        k12 = HERA_K[ki] + (ki < 127 ? (((int32_t)HERA_K[ki + 1] - (int32_t)HERA_K[ki]) * kf) >> 8 : 0);
        kin = HERA_KIN[ki] + (ki < 127 ? (((int32_t)HERA_KIN[ki + 1] - (int32_t)HERA_KIN[ki]) * kf) >> 8 : 0);
        inv14 = (int32_t)((1u << 28) / (uint32_t)(16384 + ((k12 * (g4 >> 4)) >> 8)));   /* 1 / (1 + k G^4), Q14 */
        for (i = 0; i < n; i++) {
            int32_t S, u, vv, y;
            S = ((c0 * (s0 >> 8)) >> 14) + ((c1 * (s1 >> 8)) >> 14) + ((c2 * (s2 >> 8)) >> 14) + ((c3 * (s3 >> 8)) >> 14);
            u = ((mix[i] * kin) >> 12) - ((k12 * S) >> 12);
            u = ((u >> 2) * inv14) >> 12;
            u = softclip(u) * 256;
            vv = hera_mulr(u - s0, G16);
            y = vv + s0;
            s0 = y + vv;
            vv = hera_mulr(y - s1, G16);
            y = vv + s1;
            s1 = y + vv;
            vv = hera_mulr(y - s2, G16);
            y = vv + s2;
            s2 = y + vv;
            vv = hera_mulr(y - s3, G16);
            y = vv + s3;
            s3 = y + vv;
            yb[i] = y >> 8;
        }
    }
    /* the VCA: the envelope (ENV) or the key (GATE), by LEVEL; from the block's start to its end, a ramp (Q15) */
    {
        int32_t lvl = HERA_VCA[g[HR_VCA] & 127u];
        if (g[HR_VCAM])
            amp1 = v->gate ? 32767 : 0;
        else
            amp1 = env >> 8;
        amp1 = (amp1 * lvl) >> 12;
        if (acc)
            amp1 = (int32_t)(((int64_t)amp1 * HERA_ACC_AMP) >> 14);
        if (amp1 > 65535)
            amp1 = 65535;
    }
    for (i = 0; i < n; i++) {
        int32_t a = amp0 + (amp1 - amp0) * (int32_t)(i + 1) / (int32_t)n;
        out[i] += (voice_amp((yb[i] * a) >> 15, m, i) * 45) >> 5;   /* (a voice 3 dB under DUO's: six of them) */
    }
    v->s[5] = amp1;
    v->s[6] = ss;
    v->s[7] = sp;
    v->ph[0] = ph;
    v->ph[1] = sub;
    v->s[0] = s0;
    v->s[1] = s1;
    v->s[2] = s2;
    v->s[3] = s3;
}

/* ------------------------------------------------------------ per track --- */
/* (fx.c mix_part) the 106's HPF and CHORUS on a track's sum b (mono in): b out the two sides' middle, side[] their half
 * difference (left = b + side, right = b - side). Returns 0 when the chorus is off (side[] untouched, the track mono). */
#define HERA_CHO_N 512u
static int16_t hera_cho_buf[NTRK][HERA_CHO_N];
static int32_t hera_side[NTRK][CTL];                 /* (fx.c: the side hera_post writes) */
static struct { uint32_t w, ph; int32_t lpl, lpr, hp, hpe; uint8_t was; } hera_cho[NTRK];

static int32_t hera_cho_tap(const int16_t *bf, uint32_t w, int32_t d8)
{
    uint32_t di = (uint32_t)d8 >> 8;
    int32_t f = d8 & 255, a = bf[(w - di) & (HERA_CHO_N - 1u)], c = bf[(w - di - 1u) & (HERA_CHO_N - 1u)];
    return a + (((c - a) * f) >> 8);
}

static int hera_post(track_t *t, int32_t *b, int32_t *side, uint32_t n)
{
    uint32_t tr = (uint32_t)(t - trk) % NTRK, i;
    const uint8_t *g = duo_eff[tr].ok ? duo_eff[tr].p : duo_cur(tr, t->p[P_E7]);
    uint32_t hpf = g[HR_HPF], cho = g[HR_CHO];
    int32_t hp = hera_cho[tr].hp;
    if (hpf != 1u) {                                      /* HPF: 0 a bass boost, 2 and 3 a one-pole high pass */
        int32_t a = hpf == 0u ? HERA_HPF_SH_A : hpf == 2u ? HERA_HPF2_A : HERA_HPF3_A;
        for (i = 0; i < n; i++) {
            hp += hera_mulr(b[i] * 16 - hp, (uint32_t)a);          /* (the low pass, x 16) */
            b[i] = hpf == 0u ? b[i] + (((hp >> 4) * HERA_HPF_SH_G) >> 12) : b[i] - (hp >> 4);
        }
    } else {
        hp = 0;
    }
    hera_cho[tr].hp = hp;
    if (!cho) {
        if (hera_cho[tr].was)
            memset(hera_cho_buf[tr], 0, sizeof hera_cho_buf[tr]);
        hera_cho[tr].was = 0;
        return 0;
    }
    hera_cho[tr].was = 1;
    {
        int16_t *bf = hera_cho_buf[tr];
        uint32_t w = hera_cho[tr].w, ph = hera_cho[tr].ph, inc = cho == 1u ? HERA_CHO_INC1 : HERA_CHO_INC2;
        int32_t dep = cho == 1u ? HERA_CHO_D1_8 : HERA_CHO_D2_8, lpl = hera_cho[tr].lpl, lpr = hera_cho[tr].lpr;
        for (i = 0; i < n; i++) {
            int32_t x = b[i], tri, l, r, dl, dr;
            bf[w & (HERA_CHO_N - 1u)] = (int16_t)clamp(x >> 2, -32768, 32767);   /* (the line at a quarter: headroom) */
            ph += inc;
            tri = osc_tri(ph);                                    /* -32768 .. 32767 */
            dl = HERA_CHO_C8 + ((tri * (dep >> 4)) >> 11);
            dr = HERA_CHO_C8 - ((tri * (dep >> 4)) >> 11);
            l = hera_cho_tap(bf, w, dl) * 4;
            r = hera_cho_tap(bf, w, dr) * 4;
            lpl += hera_mulr(l - lpl, HERA_CHO_LP);
            lpr += hera_mulr(r - lpr, HERA_CHO_LP);
            /* each side 1.2 x (0.4 dry + 0.6 wet): middle 0.48 dry + 0.36 (wet L + wet R), side 0.36 (wet L - wet R) */
            b[i] = ((x * 15729) >> 15) + (((lpl + lpr) * 11796) >> 15);
            side[i] = ((lpl - lpr) * 11796) >> 15;
            w++;
        }
        hera_cho[tr].w = w;
        hera_cho[tr].ph = ph;
        hera_cho[tr].lpl = lpl;
        hera_cho[tr].lpr = lpr;
    }
    return 1;
}

/* --------------------------------------------------------------- the engine --- */
static const engine_t ENG_HERA = {
    .name = "HERA",
    .page_title = {"VOICE", "PATCH"},
    .edit = {
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 127, 0, 0, 0},
        {"SLOT", F_INT, 0, DUO_SLOTS - 1u, 0, 0, 0},
    },
    .presets = DUO_PRESETS,
    .npresets = NELEM(DUO_PRESETS),
    .note_on = hera_note_on,
    .render = hera_render,
    .knob = {P_E0, P_E1, P_E2, P_E3},
    .poly = HERA_POLY,
    .keep = 0,                          /* (note_on changes only s[4], the envelope, on a retrigger: the VCF and the VCA go on) */
    .block = hera_block,
    .ownenv = 1,                        /* the loudness is HERA's own VCA */
    .done = hera_done,
};
