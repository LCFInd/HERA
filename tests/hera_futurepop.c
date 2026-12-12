/* SPDX-License-Identifier: GPL-3.0-only
 * A HERA demo in the futurepop manner (the melodic side of EBM: anthemic leads, chorused pads, sequenced arpeggios over
 * a four-on-the-floor beat), played by the firmware itself on the host (hostsim.c) through its own mixer and effects
 * (fx.c mix_block). Original music: no part of anyone's song.
 *   cc -O2 -Ibuild/gen -Ifirmware/src -Itests -o build/host/hera_futurepop tests/hera_futurepop.c -lm
 *   build/host/hera_futurepop OUT.wav            (SOLO=n: track n alone)
 *   T1  HERA bass: offbeat 16ths (the three after each kick), the octave on the last, saw + pulse at 8'
 *   T2  HERA arpeggio / lead: a 16th sequence over the chords (CHORUS II, the ping-pong delay); in the choruses the lead
 *       (saw + pulse, PORTA, the vibrato fading in by LFO DELAY)
 *   T3  HERA pad: the chords, slow, PWM by the LFO, CHORUS I, the big hall
 *   T4  DRUM (DEEP KIT): the kick on every beat, the clap on 2 and 4, open hats on the off-beats, 16th hats in the choruses
 * 132 BPM, A minor (Am F C G), 40 bars: intro (pad, arp), the beat, verse, chorus (the lead), break, last chorus, outro. */
#define FELUCCA_DUO_ONLY 1                                   /* (the firmware's own build: its mixer and effects) */
#define main hostsim_main
#include "hostsim.c"
#undef main
static void da_seq_note(track_t *t, uint32_t note) { (void)t; (void)note; }   /* (duo_app.c's: no SEQ pop-up here) */

#define BPM 132.0
#define BARS 40u
#define STEPS (BARS * 16u)

static uint8_t pb[DP_SIZE], pa[DP_SIZE], plead[DP_SIZE], pp[DP_SIZE];

static void hera_patch(uint8_t *p, uint8_t rng, uint8_t saw, uint8_t pulse, uint8_t pwm, uint8_t pwmm, uint8_t sub,
                       uint8_t frq, uint8_t res, uint8_t env, uint8_t kyb, uint8_t a, uint8_t d, uint8_t s, uint8_t r,
                       uint8_t cho, uint8_t hpf, uint8_t vca)
{
    memset(p, 0, DP_SIZE);
    p[HR_RANGE] = rng;
    p[HR_SAW] = saw;
    p[HR_PULSE] = pulse;
    p[HR_PWM] = pwm;
    p[HR_PWMM] = pwmm;
    p[HR_SUB] = sub;
    p[HR_FREQ] = frq;
    p[HR_RES] = res;
    p[HR_ENV] = env;
    p[HR_KYBD] = kyb;
    p[HR_A] = a;
    p[HR_D] = d;
    p[HR_S] = s;
    p[HR_R] = r;
    p[HR_CHO] = cho;
    p[HR_HPF] = hpf;
    p[HR_VCA] = vca;
    p[HR_TUNE] = 64;
    p[DP_DTONE] = p[DP_DOUT] = 64;
}

static void hera_track(uint32_t tr, const uint8_t *p, uint32_t mode, int level, int rev, int dly, int pan)
{
    track_t *t = &trk[tr];
    host_preset(t, ENGI_HERA, 0);
    t->p[P_E7] = DUO_OWN;
    t->p[P_VOICE] = (int16_t)mode;
    t->p[P_LEVEL] = (int16_t)level;
    t->p[P_REV] = (int16_t)rev;
    t->p[P_DLY] = (int16_t)dly;
    t->p[P_CHOR] = 0;
    t->p[P_DIST] = 0;
    t->p[P_PAN] = (int16_t)pan;
    t->p[P_LTRIG] = 1;
    duo_set_patch(tr, p);
}

static uint8_t held[NPART][4];
static uint32_t off_at[NPART];
static void release(uint32_t tr)
{
    uint32_t i;
    for (i = 0; i < 4u; i++)
        if (held[tr][i])
            trk_note_off(&trk[tr], held[tr][i]), held[tr][i] = 0;
    off_at[tr] = 0;
}
static void play(uint32_t tr, const uint8_t *n, uint32_t k, uint8_t vel, uint32_t now, uint32_t len)
{
    uint32_t i;
    release(tr);
    for (i = 0; i < k && i < 4u; i++) {
        trk_note_on(&trk[tr], n[i], vel);
        held[tr][i] = n[i];
    }
    off_at[tr] = now + len;
}
/* a mono line's legato: the new note on before the old one off (PORTA glides) */
static void play_legato(uint32_t tr, uint8_t n, uint8_t vel, uint32_t now, uint32_t len)
{
    uint8_t old = held[tr][0];
    trk_note_on(&trk[tr], n, vel);
    if (old && old != n)
        trk_note_off(&trk[tr], old);
    held[tr][0] = n;
    off_at[tr] = now + len;
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "hera_futurepop.wav";
    FILE *w = fopen(out, "wb");
    double step_len = 60.0 / BPM / 4.0 * FS, next = 0;
    uint32_t step = 0, samples = 0, total, clips = 0, i, li = 0;
    int32_t o[2 * CTL], peak = 0;
    /* A minor: Am F C G, a bar each; the bass's roots (8'), the pad's voicings, the arpeggio's four tones */
    static const uint8_t ROOT[4] = {45, 41, 36, 43};
    static const uint8_t PAD[4][3] = {{57, 60, 64}, {57, 60, 65}, {55, 60, 64}, {55, 59, 62}};
    static const uint8_t ARP[4][4] = {{69, 72, 76, 81}, {69, 72, 77, 81}, {67, 72, 76, 79}, {67, 71, 74, 79}};
    static const uint8_t AORD[16] = {0, 1, 2, 3, 2, 1, 0, 2, 1, 2, 3, 2, 3, 1, 2, 0};   /* the sequence's order of the tones */
    /* the lead over 8 bars (two rounds of the chords): {step from the phrase's start, note, length in steps} */
    static const uint8_t LEAD[][3] = {
        {0, 69, 6}, {6, 72, 2}, {8, 76, 8},                       /* Am */
        {16, 77, 6}, {22, 76, 2}, {24, 72, 8},                    /* F */
        {32, 79, 6}, {38, 76, 2}, {40, 72, 4}, {44, 74, 4},       /* C */
        {48, 71, 6}, {54, 74, 2}, {56, 74, 8},                    /* G */
        {64, 69, 4}, {68, 72, 4}, {72, 76, 4}, {76, 81, 4},       /* Am */
        {80, 79, 6}, {86, 77, 2}, {88, 76, 8},                    /* F */
        {96, 76, 4}, {100, 79, 4}, {104, 84, 8},                  /* C */
        {112, 83, 6}, {118, 81, 2}, {120, 79, 8},                 /* G */
    };
    if (!w)
        return 1;

    host_tracks_init();
    song.g[G_DTIME] = 3;                                    /* the delay: P-PONG */
    song.g[G_DRREV] = 62;                                   /* .. 341 ms, a dotted eighth at 132 */
    song.g[G_DFDBK] = 50;
    song.g[G_RSIZE] = 118;                                  /* the hall, long */
    /*           rng saw pls pwm pwmm sub frq res env kyb  A   D   S   R  cho hpf vca */
    hera_patch(pb, 1, 1, 1, 30, 1, 50, 34, 40, 62, 60, 0, 30, 30, 12, 0, 1, 122);  /* bass */
    hera_patch(pa, 1, 0, 1, 90, 1, 0, 40, 60, 64, 80, 0, 62, 0, 44, 2, 2, 120);   /* arpeggio: a narrow pulse, resonant */
    hera_patch(plead, 1, 1, 1, 60, 0, 0, 74, 22, 30, 70, 14, 70, 100, 50, 2, 2, 100); /* lead */
    plead[HR_DLFO] = 22;
    plead[HR_LFOD] = 70;                                       /* the vibrato fades in on a held note */
    hera_patch(pp, 1, 1, 1, 80, 0, 0, 62, 8, 18, 50, 92, 90, 118, 70, 1, 2, 112);  /* pad */
    hera_track(0, pb, V_MONO, 108, 0, 0, 0);
    hera_track(1, pa, V_MONO, 116, 30, 52, -12);
    hera_track(2, pp, V_POLY, 70, 70, 0, 12);
    trk[1].p[P_GLIDE] = 0;
    trk[1].p[P_LRATE] = 72;                                 /* (the lead's vibrato, ~5.5 Hz) */
    trk[2].p[P_LRATE] = 56;                                 /* (the pad's PWM, slow) */
    host_preset(&trk[3], ENGI_DRUM, 1);                      /* DEEP KIT */
    trk[3].p[P_LEVEL] = 92;
    trk[3].p[P_CHOR] = trk[3].p[P_DLY] = trk[3].p[P_DIST] = 0;
    trk[3].p[P_REV] = 14;
    if (getenv("SOLO")) {
        uint32_t so = (uint32_t)atoi(getenv("SOLO"));
        for (i = 0; i < NPART; i++)
            if (i != so)
                trk[i].p[P_LEVEL] = 0;
    }

    total = (uint32_t)((STEPS + 48u) * step_len);
    wav_hdr(w, total / CTL * CTL);
    while (samples + CTL <= total) {
        if (samples >= (uint32_t)next && step < STEPS + 1u) {
            uint32_t bar = step / 16u, s = step % 16u, c = bar % 4u;
            int intro = bar < 4u, beat = bar >= 4u, verse = bar >= 8u, chorus = (bar >= 16u && bar < 24u) || (bar >= 28u && bar < 36u);
            int brk = bar >= 24u && bar < 28u, outro = bar >= 36u;
            if (step == STEPS) {
                for (i = 0; i < NPART; i++)
                    release(i);
            } else {
                /* the arpeggio's filter: shut in the intro, opening through the verse; the lead's patch in the choruses */
                if (s == 0u) {
                    if (bar == 16u || bar == 28u) {                       /* T2 becomes the lead */
                        release(1);
                        duo_set_patch(1, plead);
                        trk[1].p[P_GLIDE] = 18;
                        trk[1].p[P_DLY] = 34;
                        trk[1].p[P_LEVEL] = trk[1].p[P_LEVEL] ? 98 : 0;   /* (the lead sits under the arpeggio's level) */
                        li = 0;
                    } else if (bar == 24u || bar == 36u) {                /* .. and the arpeggio again */
                        release(1);
                        duo_set_patch(1, pa);
                        trk[1].p[P_GLIDE] = 0;
                        trk[1].p[P_DLY] = 52;
                        trk[1].p[P_LEVEL] = trk[1].p[P_LEVEL] ? 116 : 0;
                    }
                    if (!chorus) {
                        uint8_t f = (uint8_t)(bar < 8u ? 54 + bar * 2u : bar < 16u ? 68 + (bar - 8u) * 2u : brk ? 74 + (bar - 24u) * 2u : 76 - (bar - 36u) * 4u);
                        if (pa[HR_FREQ] != f) {
                            pa[HR_FREQ] = f;
                            duo_set_patch(1, pa);
                        }
                    }
                }
                if (beat && !brk && !(outro && bar >= 38u) && (s % 4u) != 0u) {   /* the bass: the three 16ths after each kick */
                    uint8_t n = (uint8_t)(ROOT[c] + (s % 4u == 3u ? 12u : 0u));
                    play(0, &n, 1, s % 4u == 2u ? 116 : 96, samples, (uint32_t)(step_len * 0.7));
                }
                if (chorus) {                                             /* the lead */
                    uint32_t ph = step - (bar >= 28u ? 28u : 16u) * 16u;
                    while (li < NELEM(LEAD) && LEAD[li][0] < ph % 128u)
                        li++;
                    if (ph % 128u == 0u)
                        li = 0;
                    if (li < NELEM(LEAD) && LEAD[li][0] == ph % 128u)
                        play_legato(1, LEAD[li][1], 112, samples, (uint32_t)(step_len * LEAD[li][2] - CTL));
                } else if (!(outro && bar >= 39u)) {                      /* the arpeggio */
                    uint8_t n = ARP[c][AORD[s]];
                    play(1, &n, 1, s % 4u == 0u ? 120 : 100, samples, (uint32_t)(step_len * 0.55));
                }
                if (s == 0u && !(outro && bar >= 38u))                    /* the pad: a chord a bar */
                    play(2, PAD[c], 3, 100, samples, (uint32_t)(step_len * 15.5));
                {   /* the drums */
                    uint8_t hit[4];
                    uint32_t nh = 0;
                    int full = beat && !brk && !(outro && bar >= 38u);
                    if (full && s % 4u == 0u)
                        hit[nh++] = 36;
                    if (verse && full && (s == 4u || s == 12u))
                        hit[nh++] = 39;
                    if (verse && full && s % 4u == 2u)
                        hit[nh++] = 46;
                    else if (chorus && s % 2u == 1u)
                        hit[nh++] = 42;
                    if ((bar == 16u || bar == 28u) && s == 0u)
                        hit[nh++] = 49;
                    if (bar == 27u && s % 2u == 0u)                       /* the break's last bar: a clap roll */
                        hit[nh++] = 39;
                    if (nh)
                        play(3, hit, nh, (uint8_t)(hit[nh - 1] == 42 ? 70 : 116), samples, (uint32_t)(step_len * 0.5));
                }
                (void)intro;
            }
            step++;
            next += step_len;
        }
        for (i = 0; i < NPART; i++)
            if (off_at[i] && samples >= off_at[i])
                release(i);
        mix_block(o, CTL);
        for (i = 0; i < CTL; i++) {
            int32_t l = o[2 * i], r = o[2 * i + 1];
            if (l >= 32700 || l <= -32700 || r >= 32700 || r <= -32700)
                clips++;
            peak = abs(l) > peak ? abs(l) : peak;
            peak = abs(r) > peak ? abs(r) : peak;
            wav_put(w, l, r);
        }
        samples += CTL;
    }
    fclose(w);
    printf("hera_futurepop: %s, %.1f s, peak %d, %u samples at the rails, %u voices given up\n", out, (double)samples / FS, peak,
           clips, (unsigned)voice_kills);
    return 0;
}
