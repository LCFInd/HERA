/* SPDX-License-Identifier: GPL-3.0-only
 * DUO's sequencer (duo_app.c SEQ, song_chain.c duo_pat[0] / duo_trn[0], seq.c key_on / seq_step, eng_duo.c ACCENT) and the
 * arpeggiator's OCTAVE:   build/host/duo_seq_test OUT   ->  OUT/seq_*.ppm (the screens) and checks:
 * 1. STEPS: KNOB 1..4 and ALGORITHM edit the step under the cursor (NOTE, TIME, ACCENT, SLIDE, RATCHET); an empty step
 *    takes the note before it; step entry (a key, stopped) writes the note and moves on; REC's take.
 * 2. the pattern plays as written: notes, rests, a tie held over, a slide legato, an accent at velocity 127, a ratchet.
 * 3. ACCENT on DUO: an accented note is louder and brighter than the same note without.
 * 4. KEYS TRANSPOSE: while it plays a key moves the sequence (C = 0), LATCH keeps it, HOLD lets it go with the key,
 *    STOP ends it; the keys play when SETUP > KEYS is PLAY; KEYS and TRANSPOSE are kept with the settings.
 * 5. PATTERN A / B: two patterns (steps 1..16 and 17..32), stopped the other at once, playing at the end of the pattern.
 * 6. ARP OCTAVE: each held note, then its octave.
 * 7. SETUP: LENGTH (1..16), GATE, SWING, TEMPO; EDIT goes STEPS <-> SETUP; the texts fit. */
#define UI_TEST_NO_MAIN 1
#define FELUCCA_DUO_ONLY 1
#include "ui_test.c"
#include "../firmware/src/duo_app.c"
#include <stdio.h>
#include <math.h>

static int bad;
static void sq_check(const char *what, int ok)
{
    printf("duo seq: %-100s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
}
static void dump(const char *dir, const char *name)
{
    char p[256];
    uint32_t i;
    FILE *f;
    ui.force = 1;
    da_draw();
    snprintf(p, sizeof p, "%s/%s.ppm", dir, name);
    f = fopen(p, "wb");
    if (!f)
        return;
    fprintf(f, "P6\n240 240\n255\n");
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t c = swap16(host_screen[i]);
        uint8_t b[3] = {(uint8_t)((c >> 11) * 255u / 31u), (uint8_t)(((c >> 5) & 63u) * 255u / 63u), (uint8_t)((c & 31u) * 255u / 31u)};
        fwrite(b, 1, 3, f);
    }
    fclose(f);
}
static uint32_t nblk;
static int32_t last_out[2 * CTL];
static void block(void)
{
    mix_block(last_out, CTL);
    nblk++;
    fm1_ms = (uint32_t)((uint64_t)nblk * CTL * 1000u / FS);
}
static void fframe(void) { host_ticks += 16000u; da_input(); }
static void fturn(uint32_t role, int32_t d)
{
    host_enc[panel.enc[role]] += d * panel.dir[role];
    fframe();
    host_ticks += 200000u;
}
static void fpress(uint32_t label)
{
    fm1_in.buttons |= 1u << panel.btn[label];
    host_pressed |= 1u << panel.btn[label];
    fframe();
    fm1_in.buttons &= ~(1u << panel.btn[label]);
    fframe();
}
/* the notes track 1 sounds now (its voices with the gate on), as a bit mask over 0..127 in four words */
static uint32_t sounding(uint32_t *lowest)
{
    uint32_t i, n = 0, lo = 999;
    for (i = 0; i < NVOICE; i++)
        if (trk[0].v[i].active && trk[0].v[i].gate) {
            n++;
            lo = trk[0].v[i].note < lo ? trk[0].v[i].note : lo;
        }
    *lowest = lo;
    return n;
}
/* the steps' starts while it plays: the note sounding just after each step began, and its velocity */
#define MAXS 64
static uint32_t st_note[MAXS], st_vel[MAXS], st_idx[MAXS], nst;
static void play_steps(uint32_t blocks)
{
    uint32_t k, idx = trk[0].seq_idx, lo;
    nst = 0;
    for (k = 0; k < blocks; k++) {
        block();
        if (trk[0].seq_idx != idx && nst < MAXS) {
            uint32_t i, v = 0;
            idx = trk[0].seq_idx;
            st_idx[nst] = idx;
            st_note[nst] = sounding(&lo) ? lo : 0u;
            for (i = 0; i < NVOICE; i++)
                if (trk[0].v[i].active && trk[0].v[i].gate && trk[0].v[i].note == lo)
                    v = trk[0].v[i].vel;
            st_vel[nst] = v;
            nst++;
        }
    }
}
static void clear_pattern(step_t *p)
{
    uint32_t i;
    for (i = 0; i < 16u; i++)
        memset(&p[i], 0, sizeof p[i]);
}
static void put(step_t *p, uint32_t i, uint32_t note, uint32_t time, uint32_t flags)
{
    memset(&p[i], 0, sizeof p[i]);
    p[i].note[0] = (uint8_t)note;
    p[i].n = note ? 1 : 0;
    p[i].time = (uint8_t)time;
    p[i].flags = (uint8_t)flags;
    p[i].vel = 100;
}
/* a key of the FM-1 down / up (seq.c keyboard_block: as the scan finds it) */
static void key(uint32_t k, int down)
{
    if (down)
        fm1_in.notes |= 1u << k;
    else
        fm1_in.notes &= ~(1u << k);
    block();
}
static uint32_t key_of(uint32_t note)               /* the key that plays note (OCT 0) */
{
    uint32_t k;
    for (k = 0; k < 27u; k++)
        if (kb_map(&trk[0], k) == note)
            return k;
    return 99u;
}
/* RMS and the mean |difference| (brightness) of track 1's sound over nb blocks */
static void measure(uint32_t nb, double *rms, double *bright)
{
    double s = 0, d = 0;
    int32_t prev = 0;
    uint32_t k, i, n = 0;
    for (k = 0; k < nb; k++) {
        block();
        for (i = 0; i < CTL; i++) {
            int32_t x = last_out[2u * i];
            s += (double)x * x;
            d += fabs((double)(x - prev));
            prev = x;
            n++;
        }
    }
    *rms = sqrt(s / n);
    *bright = d / n / (*rms > 1 ? *rms : 1);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    uint32_t i, k;
    step_t *A = trk[0].step, *B = trk[0].step + 16;
    ui_power_on();                                    /* (main.c felucca_init: the tracks' defaults) */
    song.master_q12 = 2048;
    panel_init();
    da_init();
    for (i = 0; i < 20u; i++)
        fframe();
    for (i = 0; i < 100u; i++)
        block();
    kb_boot_hold = 0;
    trk[0].p[P_LRATE] = 100;                         /* (CLOCK LFO: 9.7 Hz, a 1/16 every 4565 samples) */

    /* 1. STEPS */
    clear_pattern(A);
    clear_pattern(B);
    trk[0].p[P_SLEN] = 16;
    fpress(B_SEQ);
    sq_check("SEQ opens STEPS on pattern A, the cursor on step 1", da_sq == 1 && duo_pat[0] == 0 && da_sq_step == 0);
    fturn(EN_K1, 1);
    sq_check("KNOB 1 on an empty step: a NOTE, C3 (no note before it)", A[0].n == 1 && A[0].note[0] == 48 && A[0].time == ST_NOTE);
    fturn(EN_K1, 3);
    sq_check("  ... KNOB 1 again: up three semitones (D#3)", A[0].note[0] == 51);
    fturn(EN_SELECT, 1);
    fturn(EN_K1, 1);
    sq_check("the next step: it takes the note before it", da_sq_step == 1 && A[1].note[0] == 51 && A[1].n == 1);
    fturn(EN_K2, 1);
    sq_check("KNOB 2 right: NOTE -> TIE", A[1].time == ST_TIE);
    fturn(EN_K2, 1);
    sq_check("  ... -> REST", A[1].time == ST_REST);
    fturn(EN_K2, 1);
    sq_check("  ... REST stays (no wrap)", A[1].time == ST_REST);
    fturn(EN_K2, -1); fturn(EN_K2, -1);
    sq_check("  ... back to NOTE, its note kept", A[1].time == ST_NOTE && A[1].note[0] == 51);
    fturn(EN_K3, 1);
    fturn(EN_K4, 1);
    sq_check("KNOB 3 right ACCENT on, KNOB 4 right SLIDE on", (A[1].flags & SF_ACCENT) && (A[1].flags & SF_SLIDE));
    fturn(EN_K3, -1);
    sq_check("  ... KNOB 3 left: ACCENT off, SLIDE stays", !(A[1].flags & SF_ACCENT) && (A[1].flags & SF_SLIDE));
    fturn(EN_ALGO, 1); fturn(EN_ALGO, 1); fturn(EN_ALGO, 1); fturn(EN_ALGO, 1);
    sq_check("ALGORITHM: RATCHET x1 -> x4 (and no further)", step_ratchet(&A[1]) == 4u);
    fturn(EN_ALGO, -3);
    sq_check("  ... back to x1", step_ratchet(&A[1]) == 1u);
    fturn(EN_SELECT, -2);
    sq_check("SELECT wraps: from step 1 left to 16", da_sq_step == 15);
    /* step entry */
    da_sq_step = 4;
    {
        uint32_t kc = key_of(65);                       /* F4 */
        key(kc, 1); key(kc, 0);
        sq_check("step entry: a key (stopped) writes its note into the step (5: F4) and the cursor moves on",
                 A[4].n == 1 && A[4].note[0] == 65 && da_sq_step == 5);
    }
    for (i = 0; i < 40u; i++)
        block();
    /* the screens: a pattern with every mark */
    clear_pattern(A);
    {
        static const uint8_t PN[16] = {36, 36, 48, 36, 0, 36, 46, 48, 36, 36, 43, 36, 0, 39, 41, 36};
        for (i = 0; i < 16u; i++)
            put(A, i, PN[i], PN[i] ? ST_NOTE : ST_REST, 0);
        A[0].flags = SF_ACCENT; A[5].flags = SF_ACCENT; A[8].flags = SF_ACCENT; A[13].flags = SF_ACCENT;
        A[6].flags = SF_SLIDE; A[14].flags = SF_SLIDE;
        A[9].time = ST_TIE;
        step_set_ratchet(&A[11], 2);
    }
    da_sq_step = 6;
    dump(dir, "seq_steps");
    fpress(B_EDIT);
    sq_check("EDIT: SETUP", da_sq == 2);
    da_su_row = 4;
    dump(dir, "seq_setup");
    fpress(B_EDIT);
    sq_check("EDIT again: SONG (v0.9.0)", da_sq == 3);
    dump(dir, "seq_song");
    fpress(B_EDIT);
    sq_check("EDIT again: STEPS", da_sq == 1);

    /* 2. it plays as written */
    {
        uint32_t ok = 1, j;
        transport_req = 1;
        block();
        play_steps(16u * 4565u / CTL + 40u);
        for (j = 0; j < nst; j++) {
            uint32_t ix = st_idx[j];
            const step_t *s = &A[ix];
            if (s->time == ST_NOTE && s->n && (st_note[j] != s->note[0] || st_vel[j] != ((s->flags & SF_ACCENT) ? 127u : 100u))) {
                printf("   step %u: note %u vel %u (want %u %s)\n", ix + 1, st_note[j], st_vel[j], s->note[0],
                       (s->flags & SF_ACCENT) ? "accent" : "");
                ok = 0;
            }
            if (s->time == ST_REST && st_note[j]) {
                printf("   step %u: a rest sounds %u\n", ix + 1, st_note[j]);
                ok = 0;
            }
            if (s->time == ST_TIE && st_note[j] != A[ix - 1].note[0]) {
                printf("   step %u: the tie holds %u\n", ix + 1, st_note[j]);
                ok = 0;
            }
        }
        printf("   %u steps\n", nst);
        sq_check("the pattern plays as written: its notes, rests silent, the tie holds, accents at 127", ok && nst >= 15u);
        dump(dir, "seq_play");
        transport_req = 2;
        block();
    }
    {   /* the ratchet: step 12 strikes twice */
        uint32_t strikes = 0, was = 0, lo, kblk;
        transport_req = 1;
        block();
        while (trk[0].seq_idx != 11u)
            block();
        for (kblk = 0; kblk < 4565u / CTL; kblk++) {
            uint32_t on = 0, v;
            block();
            for (v = 0; v < NVOICE; v++)
                on |= trk[0].v[v].active && trk[0].v[v].gate;
            if (on && !was)
                strikes++;
            was = on;
        }
        (void)lo;
        sq_check("RATCHET x2: the step strikes twice", strikes == 2u);
        transport_req = 2;
        block();
    }

    /* 3. ACCENT on DUO */
    {
        double r0, b0, r1, b1;
        trk_all_off(&trk[0]);
        for (i = 0; i < 400u; i++)
            block();
        uint8_t keep[DP_SIZE], pp[DP_SIZE];
        int16_t slot = trk[0].p[P_E7];
        memcpy(keep, duo_cur(0, DUO_OWN), DP_SIZE);
        memcpy(pp, duo_cur(0, slot), DP_SIZE);
        pp[HR_D] = 57;                                  /* (HERA v0.5.0: the sound with a DECAY of about 1 s to -20 dB and */
        pp[HR_FREQ] = 32;                               /* FREQ low (50 Hz), as the track's own patch, so the accent's
                                                         * extra sweep lasts the measurement and shows) */
        duo_set_patch(0, pp);
        trk[0].p[P_E7] = DUO_OWN;
        trk_note_on(&trk[0], 48, 100);
        measure(300, &r0, &b0);
        trk_note_off(&trk[0], 48);
        for (i = 0; i < 2000u; i++)
            block();
        trk_note_on(&trk[0], 48, 127);
        measure(300, &r1, &b1);
        trk_note_off(&trk[0], 48);
        for (i = 0; i < 2000u; i++)
            block();
        printf("   rms %.0f -> %.0f (x%.2f), brightness %.3f -> %.3f\n", r0, r1, r1 / r0, b0, b1);
        duo_set_patch(0, keep);
        trk[0].p[P_E7] = slot;
        sq_check("ACCENT (velocity 127): louder (x1.2 or more) and brighter than at 100", r1 > r0 * 1.2 && b1 > b0 * 1.05);
    }

    /* 4. KEYS TRANSPOSE */
    {
        uint32_t kc = key_of(60), kf = key_of(65), kg = key_of(55), j, ok = 1;
        clear_pattern(A);
        for (i = 0; i < 16u; i++)
            put(A, i, 36 + (i & 1u) * 12u, ST_NOTE, 0);
        sq_check("the keys: C4, F4, G3 on the keyboard (OCT 0)", kc < 27u && kf < 27u && kg < 27u);
        transport_req = 1;
        block();
        key(kf, 1);
        sq_check("playing, F4 down: the sequence +5, no F4 sounds", duo_trn[0] == 5 && !trk[0].p[P_AMODE]);
        key(kf, 0);
        sq_check("  ... let go: LATCH keeps +5", duo_trn[0] == 5);
        play_steps(6u * 4565u / CTL);
        for (j = 0; j < nst; j++)
            if (st_note[j] != A[st_idx[j]].note[0] + 5u)
                ok = 0;
        sq_check("  ... and the steps play 5 semitones up", ok && nst >= 4u);
        da_sq = 1;
        dump(dir, "seq_transpose");
        key(kg, 1); key(kg, 0);
        sq_check("G3: -5", duo_trn[0] == -5);
        key(kc, 1); key(kc, 0);
        sq_check("C4: as written (0)", duo_trn[0] == 0);
        fpress(B_OCTDN);
        key(kc, 1); key(kc, 0);
        sq_check("OCT- then the same key (now C3): -12; F (F3): -7", duo_trn[0] == -12 && (key(kf, 1), key(kf, 0), duo_trn[0] == -7));
        fpress(B_OCTDN);
        key(kg, 1); key(kg, 0);
        sq_check("OCT -2, the G key (G1): -29", duo_trn[0] == -29);
        fpress(B_OCTUP); fpress(B_OCTUP); fpress(B_OCTUP);
        key(kc, 1); key(kc, 0);
        sq_check("OCT +1, the C key (C5): +12", duo_trn[0] == 12);
        fpress(B_OCTDN);
        key(kc, 1); key(kc, 0);
        sq_check("OCT 0 again: C4 = 0", song.octave == 0 && duo_trn[0] == 0);
        da_sq = 2; da_su_row = 5;
        fturn(EN_ALGO, -1);
        sq_check("SETUP > TRANSPOSE left: HOLD", !duo_trn_latch && *da_cfg_byte(DA_CFG_LATCH) == 1u);
        key(kf, 1);
        sq_check("HOLD: F4 down +5", duo_trn[0] == 5);
        key(kf, 0);
        sq_check("  ... let go: 0", duo_trn[0] == 0);
        fturn(EN_ALGO, 1);
        sq_check("SETUP > TRANSPOSE right: LATCH again", duo_trn_latch && *da_cfg_byte(DA_CFG_LATCH) == 0u);
        key(kf, 1); key(kf, 0);
        transport_req = 2;
        block();
        sq_check("STOP: the transposition ends", duo_trn[0] == 0);
        da_su_row = 4;
        fturn(EN_ALGO, -1);
        sq_check("SETUP > KEYS left: PLAY (kept with the settings)", !duo_trn_keys && *da_cfg_byte(DA_CFG_KEYS) == 1u);
        for (i = 0; i < 16u; i++)                       /* (rests: MONO, the lowest note wins, as on the Pro-One) */
            A[i].time = ST_REST;
        transport_req = 1;
        block();
        key(kf, 1);
        {
            uint32_t lo, any = 0, kb;
            for (kb = 0; kb < 30u; kb++) {
                block();
                if (sounding(&lo))
                    for (j = 0; j < NVOICE; j++)
                        any |= trk[0].v[j].active && trk[0].v[j].gate && trk[0].v[j].note == 65u;
            }
            sq_check("  ... playing, F4 plays F4, no transposition", duo_trn[0] == 0 && any);
        }
        key(kf, 0);
        transport_req = 2;
        block();
        da_su_row = 4;
        fturn(EN_ALGO, 1);
        sq_check("SETUP > KEYS right: TRANSPOSE", duo_trn_keys);
        duo_trn_keys = 0; duo_trn_latch = 0;
        da_cfg_load();
        sq_check("KEYS and TRANSPOSE read back from the settings", duo_trn_keys == 1 && duo_trn_latch == 1);
    }

    /* 5. PATTERN A / B */
    {
        uint32_t switched_at = 99, kb;
        clear_pattern(A);
        clear_pattern(B);
        for (i = 0; i < 16u; i++) {
            put(A, i, 40, ST_NOTE, 0);
            put(B, i, 52, ST_NOTE, 0);
        }
        da_sq = 2; da_su_row = 6;
        fturn(EN_ALGO, 1);
        block();
        sq_check("stopped: PATTERN B at once (the sequencer reads steps 17..32)", duo_pat[0] == 1 && duo_pat_play[0] == 1 &&
                 seq_steps(&trk[0]) == B);
        da_sq = 1; da_sq_step = 2;
        fturn(EN_K1, 2);
        sq_check("STEPS edits B: step 3 of B moved, A's untouched", B[2].note[0] == 54 && A[2].note[0] == 40);
        B[2].note[0] = 52;
        da_sq = 2;
        fturn(EN_ALGO, -1);
        block();
        transport_req = 1;
        block();
        sq_check("A again, playing A", duo_pat_play[0] == 0 && song.playing);
        for (kb = 0; kb < 5u * 4565u / CTL; kb++)
            block();
        fturn(EN_ALGO, 1);
        sq_check("playing: B asked for, A plays on", duo_pat[0] == 1 && duo_pat_play[0] == 0);
        {
            char v[12];
            da_su_value(6, v);
            sq_check("  ... SETUP shows A > B", !strcmp(v, "A > B"));
        }
        dump(dir, "seq_setup_ab");
        for (kb = 0; kb < 20u * 4565u / CTL && switched_at == 99u; kb++) {
            block();
            if (duo_pat_play[0] == 1u)
                switched_at = trk[0].seq_idx;
        }
        sq_check("  ... B starts with the pattern's first step", switched_at == 0u);
        {
            uint32_t lo;
            for (kb = 0; kb < 10u; kb++)
                block();
            sq_check("  ... and B's notes play", sounding(&lo) && lo == 52u);
        }
        transport_req = 2;
        block();
        fturn(EN_ALGO, -1);
        block();
    }

    /* 6. ARP OCTAVE */
    {
        uint32_t seq[8], n = 0, last = 0, kb;
        da_sq = 0;
        trk[0].p[P_AMODE] = AM_OCT;
        trk[0].p[P_AOCT] = 1;
        trk[0].p[P_ARATE] = 2;
        trk[0].p[P_AHOLD] = 0;
        sq_check("ARP MODE has OCTAVE (its name)", !strcmp(N_AMODE[AM_OCT], "OCTAVE"));
        input_on(&trk[0], 48, 100);
        input_on(&trk[0], 52, 100);
        for (kb = 0; kb < 9u * 4565u / CTL && n < 8u; kb++) {
            block();
            if (trk[0].arp_note && trk[0].arp_note != last)
                seq[n++] = last = trk[0].arp_note;
            else if (!trk[0].arp_note)
                last = 0;
        }
        printf("   %u %u %u %u %u %u\n", seq[0], seq[1], seq[2], seq[3], seq[4], seq[5]);
        sq_check("OCTAVE: C3 C4 E3 E4 C3 C4 (each note, then its octave)", n >= 6u && seq[0] == 48 && seq[1] == 60 &&
                 seq[2] == 52 && seq[3] == 64 && seq[4] == 48 && seq[5] == 60);
        input_off(&trk[0], 48);
        input_off(&trk[0], 52);
        trk[0].p[P_AMODE] = 0;
    }

    /* 7. SETUP's lines; the texts fit */
    {
        da_sq = 2;
        da_su_row = 0;
        trk[0].p[P_SLEN] = 16;
        fturn(EN_ALGO, 3);
        sq_check("LENGTH: 16 at most", trk[0].p[P_SLEN] == 16);
        fturn(EN_ALGO, -4);
        sq_check("  ... left: 12", trk[0].p[P_SLEN] == 12);
        da_su_row = 1;
        {
            int16_t g = trk[0].p[P_SGATE];
            fturn(EN_ALGO, 1);
            sq_check("GATE moves", trk[0].p[P_SGATE] != g);
        }
        da_su_row = 2;
        fturn(EN_ALGO, 1);
        sq_check("SWING moves", trk[0].p[P_SSWING] > 0);
        trk[0].p[P_SSWING] = 0;
        trk[0].p[P_SLEN] = 16;
        sq_check("the hints fit the pop-up", text_w(&AF_X, "SELECT  ALGO  EDIT=STEPS  SEQ=CLOSE") <= 212 &&
                 text_w(&AF_X, "KEYS=TRANSPOSE  EDIT=SETUP  PLAY=STOP") <= 212 &&
                 text_w(&AF_X, "REC: PLAY NOTES  REC=END  SEQ=CLOSE") <= 212 &&
                 text_w(&AF_X, "KEY=NOTE  ALGO=RATCH  EDIT=SETUP") <= 212);
        sq_check("the step's line fits (C#4 TIE ACC SLD x4 beside STEP 16)",
                 text_w(&AF_S, "STEP 16") + text_w(&AF_S, "C#4 TIE ACC SLD x4") + 12 <= 208);
    }
    printf(bad ? "duo_seq_test: %d FAILED\n" : "duo_seq_test: ok\n", bad);
    return bad ? 1 : 0;
}
