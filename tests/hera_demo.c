/* SPDX-License-Identifier: GPL-3.0-only
 * A HERA demo with an EBM feel, played by the firmware itself on the host (hostsim.c): the four tracks through the real
 * mixer and effects (fx.c mix_block: HERA's HPF and chorus, the DRIVE, the reverb, the delay, the master).
 *   cc -O2 -Ibuild/gen -Ifirmware/src -Itests -o build/host/hera_demo tests/hera_demo.c -lm; build/host/hera_demo OUT.wav
 *   T1  HERA bass: a galloping 16th line (D minor: Dm Dm Bb C), saw + sub at 16', its filter opened over the song
 *   T2  HERA stabs: two-note stabs on the off-beats, pulse + saw, CHORUS II, a dotted-eighth delay
 *   T3  HERA pad: slow chords, PWM by the LFO, CHORUS I, the hall
 *   T4  DRUM (TIGHT KIT): the kick on the beats, snare and clap on 2 and 4, hats
 * 124 BPM, 36 bars: intro (kick, bass), the beat, the stabs, everything, a break, the last drive, the end. */
#define FELUCCA_DUO_ONLY 1                                   /* (the firmware's own build: its mixer and effects) */
#define main hostsim_main
#include "hostsim.c"
#undef main
static void da_seq_note(track_t *t, uint32_t note) { (void)t; (void)note; }   /* (duo_app.c's: no SEQ pop-up here) */

#define BPM 124.0
#define BARS 36u
#define STEPS (BARS * 16u)

static uint8_t pb[DP_SIZE], ps[DP_SIZE], pp[DP_SIZE];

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

static void hera_track(uint32_t tr, const uint8_t *p, uint32_t mode, int level, int rev, int dly, int cho, int pan)
{
    track_t *t = &trk[tr];
    host_preset(t, ENGI_HERA, 0);
    t->p[P_E7] = DUO_OWN;
    t->p[P_VOICE] = (int16_t)mode;
    t->p[P_LEVEL] = (int16_t)level;
    t->p[P_REV] = (int16_t)rev;
    t->p[P_DLY] = (int16_t)dly;
    t->p[P_CHOR] = (int16_t)cho;
    t->p[P_DIST] = 0;
    t->p[P_PAN] = (int16_t)pan;
    t->p[P_LTRIG] = 1;
    duo_set_patch(tr, p);
}

/* the notes each track holds, to let go of them */
static uint8_t held[NPART][4];
static uint32_t off_at[NPART];
static void play(uint32_t tr, const uint8_t *n, uint32_t k, uint8_t vel, uint32_t now, uint32_t len)
{
    uint32_t i;
    for (i = 0; i < 4u; i++)
        if (held[tr][i])
            trk_note_off(&trk[tr], held[tr][i]), held[tr][i] = 0;
    for (i = 0; i < k && i < 4u; i++) {
        trk_note_on(&trk[tr], n[i], vel);
        held[tr][i] = n[i];
    }
    off_at[tr] = now + len;
}
static void release(uint32_t tr)
{
    uint32_t i;
    for (i = 0; i < 4u; i++)
        if (held[tr][i])
            trk_note_off(&trk[tr], held[tr][i]), held[tr][i] = 0;
    off_at[tr] = 0;
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "hera_demo.wav";
    FILE *w = fopen(out, "wb");
    double step_len = 60.0 / BPM / 4.0 * FS, next = 0;
    uint32_t step = 0, samples = 0, total, clips = 0, i;
    int32_t o[2 * CTL];
    int32_t peak = 0;
    /* D minor: Dm Dm Bb C, a bar each */
    static const uint8_t ROOT[4] = {38, 38, 34, 36};
    /* the bass's gallop: x . x x on every beat, the root, its octave on the last 16th of beats 2 and 4, the fifth on beat 3 */
    static const int8_t GAL[16] = {0, -1, 0, 0, 0, -1, 0, 12, 7, -1, 7, 0, 0, -1, 0, 12};
    /* the stabs: root and fifth, an octave up, on the off-beats; the pad: minor / major triads */
    static const uint8_t PAD[4][3] = {{50, 53, 57}, {50, 53, 57}, {46, 50, 53}, {48, 52, 55}};
    if (!w)
        return 1;

    host_tracks_init();
    song.g[G_DRREV] = 64;                                   /* the delay: 363 ms, a dotted eighth at 124 */
    song.g[G_DFDBK] = 45;
    song.g[G_RSIZE] = 100;
    /*           rng saw pls pwm pwmm sub frq res env kyb  A   D   S   R  cho hpf vca */
    hera_patch(pb, 0, 1, 0, 0, 1, 70, 26, 58, 76, 50, 0, 38, 12, 8, 0, 0, 118);   /* bass: the HPF's bass boost */
    hera_patch(ps, 1, 1, 1, 50, 0, 0, 56, 44, 72, 70, 0, 46, 0, 34, 2, 2, 127);   /* stabs */
    hera_patch(pp, 1, 1, 1, 70, 0, 0, 58, 10, 20, 60, 80, 90, 112, 62, 1, 2, 110); /* pad */
    pp[HR_LFOD] = 60;
    hera_track(0, pb, V_MONO, 112, 0, 0, 0, 0);
    hera_track(1, ps, V_POLY, 127, 18, 46, 0, -10);
    hera_track(2, pp, V_POLY, 82, 58, 0, 0, 10);
    trk[2].p[P_LRATE] = 60;
    host_preset(&trk[3], ENGI_DRUM, 2);                      /* TIGHT KIT */
    trk[3].p[P_LEVEL] = 98;
    trk[3].p[P_E7] = 48;                                     /* its drive: a little dirt */
    trk[3].p[P_CHOR] = trk[3].p[P_DLY] = trk[3].p[P_DIST] = 0;
    trk[3].p[P_REV] = 10;

    if (getenv("SOLO")) {                                   /* (SOLO=n: track n alone, for the balance) */
        uint32_t so = (uint32_t)atoi(getenv("SOLO"));
        for (i = 0; i < NPART; i++)
            if (i != so)
                trk[i].p[P_LEVEL] = 0;
    }
    total = (uint32_t)((STEPS + 48u) * step_len);           /* + three bars: the tails */
    wav_hdr(w, total / CTL * CTL);
    while (samples + CTL <= total) {
        if (samples >= (uint32_t)next) {
            uint32_t bar = step / 16u, s = step % 16u, root = ROOT[bar % 4u];
            int intro = bar < 4u, brk = bar >= 24u && bar < 28u, end = bar >= 32u;
            if (step < STEPS) {
                /* the bass's filter: shut at the intro, opening to bar 24, shut in the break, wide open after */
                uint8_t f = (uint8_t)(bar < 24u ? 24 + 30 * step / (24u * 16u) : brk ? 30 + (step - 24u * 16u) / 4u : 62);
                if (pb[HR_FREQ] != f) {
                    pb[HR_FREQ] = f;
                    duo_set_patch(0, pb);
                }
                if (GAL[s] >= 0 && !(end && bar == 35u && s > 8u)) {   /* the bass */
                    uint8_t n = (uint8_t)(root + GAL[s]);
                    play(0, &n, 1, s % 4u == 0 ? 120 : 96, samples, (uint32_t)(step_len * 0.6));
                }
                if (bar >= 8u && !brk && !end && (s % 4u == 2u || (bar >= 16u && s == 15u))) {   /* the stabs */
                    uint8_t n[2] = {(uint8_t)(root + 12u), (uint8_t)(root + 19u)};
                    if (s == 15u)
                        n[0] = (uint8_t)(root + 15u);
                    play(1, n, 2, s == 15u ? 100 : 124, samples, (uint32_t)(step_len * 0.8));
                }
                if (bar >= 16u && s == 0u && !end)             /* the pad: a chord a bar (from the break: held longer) */
                    play(2, PAD[bar % 4u], 3, 100, samples, (uint32_t)(step_len * (brk ? 15.5 : 14.0)));
                {   /* the drums */
                    uint8_t hit[4];
                    uint32_t nh = 0;
                    if (s % 4u == 0u && !(brk && bar < 27u) && !(bar == 35u && s > 8u))
                        hit[nh++] = 36;
                    if (!intro && !brk && !end && (s == 4u || s == 12u)) {
                        hit[nh++] = 38;
                        hit[nh++] = 39;
                    }
                    if (bar == 27u && s >= 8u && s % 2u == 0u)  /* the break's roll into the drop */
                        hit[nh++] = 38;
                    if (!intro && !end && bar % 4u == 3u && s == 14u)
                        hit[nh++] = 46;
                    else if ((!intro && !end && s % 4u == 2u) || (bar >= 16u && !brk && !end && s % 2u == 1u))
                        hit[nh++] = 42;
                    play(3, hit, nh, (uint8_t)(nh && hit[nh - 1] == 42 && s % 2u ? 72 : 118), samples, (uint32_t)(step_len * 0.5));
                }
            } else if (step == STEPS) {
                for (i = 0; i < NPART; i++)
                    release(i);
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
    printf("hera_demo: %s, %.1f s at %d Hz, peak %d, %u samples at the rails, %u voices given up\n", out, (double)samples / FS, FS,
           peak, clips, (unsigned)voice_kills);
    return 0;
}
