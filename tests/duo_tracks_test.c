/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 LCFInd
 * DUO's four tracks and SONG (v0.9.0: duo_app.c da_trk_select / da_home_keys / da_song_*, song_chain.c duo_pat[] /
 * duo_mute / duo_seq_step):   build/host/duo_tracks_test OUT   ->  OUT/trk_*.ppm (the screens) and checks:
 * 1. HOME: a tap goes HOME as it is let go; held, the TRACKS overlay; held + F G A B selects track 1..4 (no HOME after),
 *    the keys sound nothing meanwhile; the pages, the keys and PRESETS then work on that track.
 * 2. HOME held + C D E F: a track's sequence muted / unmuted; a muted track still plays from the keys.
 * 3. each track its own patterns A..D (steps 1..16 .. 49..64); the SEQ pop-up edits the selected track's; all four play
 *    together; PATTERN C reads steps 33..48.
 * 4. SONG: sections in turn (a pattern per track, x repeats), "-" silent, all tracks change on the same step; the song
 *    starts again after its last section; the SONG page's knobs: patterns, repeats, END adds a section, left past x1 ends
 *    the song there.
 * 5. the song settings (SONG ON, mutes, patterns) kept in the chain record's reserved bytes; a session from before
 *    v0.9.0 (zeros): SONG OFF, nothing muted, A everywhere.
 * 6. MIDI notes go to the selected track; the texts fit. */
#define UI_TEST_NO_MAIN 1
#define FELUCCA_DUO_ONLY 1
#include "ui_test.c"
#include "../firmware/src/duo_app.c"
#include <stdio.h>

static int bad;
static void ck(const char *what, int ok)
{
    printf("duo tracks: %-100s %s\n", what, ok ? "ok" : "FAIL");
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
static void mblocks(uint32_t n) { while (n--) block(); }
static void fframe(void) { host_ticks += 16000u; da_input(); }
static void fturn(uint32_t role, int32_t d)
{
    host_enc[panel.enc[role]] += d * panel.dir[role];
    fframe();
    host_ticks += 200000u;
}
static void btn(uint32_t label, int down)
{
    if (down) {
        fm1_in.buttons |= 1u << panel.btn[label];
        host_pressed |= 1u << panel.btn[label];
    } else
        fm1_in.buttons &= ~(1u << panel.btn[label]);
    fframe();
}
static void fpress(uint32_t label) { btn(label, 1); btn(label, 0); }
/* a key down / up, as the scan finds it (seq.c keyboard_block), and its press edge for the main loop */
static void key(uint32_t k, int down)
{
    if (down) {
        fm1_in.notes |= 1u << k;
        host_notes |= 1u << k;
    } else
        fm1_in.notes &= ~(1u << k);
    block();
    fframe();
}
/* the LEDs' places as on the FM-1 (hal/fm1_input.h FM1_KEYMAP; the host's stub map is empty): after da_leds' own first set-up */
static void real_led_pos(void)
{
    static const int8_t KM[6][11] = {
        {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}, {5, 11, 4, 10, 3, 9, 2, 8, -1, -1, -1},
        {34, 35, 36, 37, 38, 40, 39, 13, 7, 6, 12}, {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
        {0, 1, 15, 14, 17, 16, 19, 18, 20, 21, 22}, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}};
    uint32_t id, p, r;
    scrn.idle = fm1_ms;
    da_leds();
    for (id = 0; id < 41u; id++) {
        led_pos[id] = 0xFF;
        for (p = 0; p < 11u; p++)
            for (r = 1; r < 5u; r++)
                if (KM[r][p] == (int8_t)id)
                    led_pos[id] = (uint8_t)((p << 3) | r);
    }
}
static int ledq(const volatile uint8_t *a, uint32_t id)   /* LED id set in a picture (fm1_led, fm1_led_dim, ..) */
{
    uint8_t q = led_pos[id];
    return q != 0xFF && ((a[q >> 3] >> (q & 7u)) & 1u);
}
static uint32_t tgated(uint32_t t)
{
    uint32_t i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += trk[t].v[i].active && trk[t].v[i].gate;
    return n;
}
static uint32_t any_gated(void) { return tgated(0) + tgated(1) + tgated(2) + tgated(3); }
static void midi_rx_note(uint32_t status, uint32_t d1, uint32_t d2)   /* a USB MIDI note, as usb.c queues it */
{
    midi_enqueue((status >> 4) | status << 8 | d1 << 16 | d2 << 24, 1);
}
static void put(step_t *p, uint32_t i, uint32_t note)
{
    memset(&p[i], 0, sizeof p[i]);
    p[i].note[0] = (uint8_t)note;
    p[i].n = 1;
    p[i].time = ST_NOTE;
    p[i].vel = 100;
}
static void pattern(uint32_t t, uint32_t pat, uint32_t note)   /* a note on every step of track t's pattern */
{
    uint32_t i;
    for (i = 0; i < 16u; i++)
        put(trk[t].step + 16u * pat, i, note);
}
/* n blocks; bit k: track k sounded (a gated voice) at some point in them */
static uint32_t sounded(uint32_t n)
{
    uint32_t m = 0, k;
    while (n--) {
        block();
        for (k = 0; k < NTRK; k++)
            m |= tgated(k) ? 1u << k : 0u;
    }
    return m;
}
/* run until track t enters step 0 again, at most nb blocks; 1 if it did */
static int to_top(uint32_t t, uint32_t nb)
{
    uint32_t idx = trk[t].seq_idx;
    while (nb--) {
        block();
        if (trk[t].seq_idx != idx && !trk[t].seq_idx)
            return 1;
        idx = trk[t].seq_idx;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    uint32_t i, k;
    ui_power_on();
    song.master_q12 = 2048;
    panel_init();
    da_init();
    for (i = 0; i < 20u; i++)
        fframe();
    mblocks(100);
    kb_boot_hold = 0;
    for (k = 0; k < NTRK; k++) {
        trk[k].p[P_LRATE] = 100;                       /* (CLOCK LFO: a 1/16 every 4565 samples) */
        trk[k].p[P_SLEN] = 16;
        trk[k].p[P_AMODE] = 0;
        memset(trk[k].step, 0, sizeof trk[k].step);
    }

    /* 0. power-on: four DUO tracks, none muted, track 1 selected */
    ck("power-on: four DUO tracks, none muted (P_MUTE never set), track 1 selected",
       trk[1].eng_req == ENGI_DUO && trk[3].eng_req == ENGI_DUO && !trk[1].p[P_MUTE] && !trk[3].p[P_MUTE] && !duo_mute &&
       song.sel == 0);
    dump(dir, "trk_foot_t1");

    /* 1. HOME */
    da_goto(4);
    fpress(B_HOME);
    ck("HOME tapped: the first screen as it is let go", da_page == 0 && !da_hm);
    da_goto(4);
    btn(B_HOME, 1);
    ck("HOME down: nothing yet (the page stays)", da_page == 4 && da_hm == 1);
    host_ticks += 300000u;
    fm1_ms += 300u;
    fframe();
    ck("  ... held: the TRACKS overlay", da_hm == 2);
    dump(dir, "trk_overlay");
    {   /* (v0.9.6) its keys lit: the selected track's flashes, the other track keys and the mute / solo / pattern keys glow, the
         * playing pattern lit, every other key dark */
        static const uint8_t WK[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
        uint32_t sl = song.sel & 3u, ph[2], kk, j, dark = 1, glow = 1;
        real_led_pos();
        fm1_ms = (fm1_ms | 511u) + 1u;                 /* (the flash's dark half) */
        scrn.idle = fm1_ms;                             /* (HOME held is input: no idle animation; btn() here sets no fm1_in) */
        da_leds();
        ph[0] = ledq(fm1_led, 14u + WK[sl]) | (ledq(fm1_led_dim, 14u + WK[sl]) << 1);
        fm1_ms += 256u;
        scrn.idle = fm1_ms;
        da_leds();
        ph[1] = ledq(fm1_led, 14u + WK[sl]);
        for (kk = 0; kk < 27u; kk++) {
            int fn = 0;
            for (j = 0; j < 16u; j++)
                fn |= WK[j] == kk;
            if (!fn && (ledq(fm1_led, 14u + kk) || ledq(fm1_led_dim, 14u + kk) || ledq(fm1_led_breath, 14u + kk)))
                dark = 0;
            if (fn && kk != WK[sl] && kk != WK[12] && !ledq(fm1_led_dim, 14u + kk))
                glow = 0;
        }
        ck("  ... its keys: the selected track's flashes (lit, then glowing)", ph[0] == 2u && ph[1] == 1u);
        ck("  ... the other 15 glow, pattern A (playing) lit, the black keys and the rest dark", glow && dark && ledq(fm1_led, 14u + WK[12]));
    }
    key(2, 1);                                        /* G: track 2 */
    ck("  ... + G: track 2 selected, and no note on any track", song.sel == 1 && !any_gated());
    key(2, 0);
    btn(B_HOME, 0);
    ck("  ... let go: no HOME (a key was used), the page stays", da_page == 4 && !da_hm);
    dump(dir, "trk_foot_t2");
    key(14, 1);
    ck("a key now plays track 2 (not track 1)", tgated(1) && !tgated(0));
    key(14, 0);
    mblocks(400);
    {
        int16_t e1 = trk[0].p[P_E7], e2 = trk[1].p[P_E7];
        fturn(EN_PRESET, 1);
        ck("PRESETS on track 2: its sound changes, track 1's not", trk[1].p[P_E7] != e2 && trk[0].p[P_E7] == e1);
    }
    for (i = 0; i < 4u; i++) {                        /* every track selectable: F G A B */
        btn(B_HOME, 1);
        key(2u * i, 1);
        key(2u * i, 0);
        btn(B_HOME, 0);
        ck(i == 0 ? "HOME + F, G, A, B: track 1 .. 4" : "  ...", song.sel == i);
    }

    /* 2. mute */
    btn(B_HOME, 1);
    key(7, 1);                                        /* C: mute track 1 */
    key(7, 0);
    btn(B_HOME, 0);
    ck("HOME + C: track 1's sequence muted (the selection stays: 4)", duo_mute == 1u && song.sel == 3);
    dump(dir, "trk_overlay_muted");
    btn(B_HOME, 1);
    host_ticks += 300000u;
    fm1_ms += 300u;
    fframe();
    scrn.idle = fm1_ms;
    da_leds();
    ck("  ... HOME held again: its keys lit: C (track 1's mute) lit, D (track 2's) glowing", da_hm == 2 && ledq(fm1_led, 14u + 7u) &&
       !ledq(fm1_led, 14u + 9u) && ledq(fm1_led_dim, 14u + 9u));
    btn(B_HOME, 0);
    scrn.idle = fm1_ms;
    da_leds();
    ck("  ... let go: the keys back to the notes (C dark)", !ledq(fm1_led, 14u + 7u) && !ledq(fm1_led_dim, 14u + 7u));
    btn(B_HOME, 1);
    key(0, 1);
    key(0, 0);
    btn(B_HOME, 0);
    pattern(0, 0, 48);
    fpress(B_PLAY);
    mblocks(800);
    ck("  ... playing: track 1's pattern silent", !tgated(0));
    duo_trn_keys = 0;                                 /* (SETUP > KEYS: PLAY; with TRANSPOSE a key moves the sequence) */
    key(14, 1);
    ck("  ... the keys still play it (KEYS: PLAY)", tgated(0));
    key(14, 0);
    duo_trn_keys = 1;
    fpress(B_PLAY);
    mblocks(200);
    btn(B_HOME, 1);
    key(7, 1);
    key(7, 0);
    btn(B_HOME, 0);
    ck("HOME + C again: unmuted", duo_mute == 0u);

    /* 2b. (v0.9.1) solo: HOME + G A B C (white keys 9..12: 14 16 18 19) */
    pattern(0, 0, 48);
    pattern(1, 0, 55);
    btn(B_HOME, 1);
    key(16, 1);                                       /* A: solo track 2 */
    key(16, 0);
    btn(B_HOME, 0);
    ck("HOME + A (the 10th white key): track 2 soloed", duo_solo == 2u && !duo_mute);
    fpress(B_PLAY);
    ck("  ... playing: only track 2's sequence sounds", sounded(1600) == 2u);
    btn(B_HOME, 1);
    key(14, 1);                                       /* G: solo track 1 too */
    key(14, 0);
    btn(B_HOME, 0);
    ck("HOME + G: track 1 soloed too: both sound", duo_solo == 3u && sounded(1600) == 3u);
    dump(dir, "trk_overlay_solo");
    btn(B_HOME, 1);
    host_ticks += 300000u;
    fm1_ms += 300u;
    fframe();
    dump(dir, "trk_overlay2");
    key(14, 1);
    key(14, 0);
    key(16, 1);
    key(16, 0);
    btn(B_HOME, 0);
    ck("  ... both again: no solo", duo_solo == 0u);
    fpress(B_PLAY);
    mblocks(200);

    /* 2c. (v0.9.1) live: HOME + D E F G (white keys 13..16: 21 23 24 26) the selected track's pattern */
    memset(trk[0].step, 0, sizeof trk[0].step);
    pattern(0, 0, 48);
    pattern(0, 1, 50);
    da_trk_select(0);
    duo_pat[0] = 0;
    fpress(B_PLAY);
    mblocks(300);
    btn(B_HOME, 1);
    key(23, 1);                                       /* E: pattern B */
    key(23, 0);
    btn(B_HOME, 0);
    ck("HOME + E while playing: B asked for, A still playing (from its next start)", duo_pat[0] == 1 && duo_pat_play[0] == 0);
    ck("  ... (to its end)", to_top(0, 4000));
    mblocks(2);
    ck("  ... then B plays", duo_pat_play[0] == 1);
    fpress(B_PLAY);
    mblocks(200);
    btn(B_HOME, 1);
    key(21, 1);                                       /* D: A, stopped: at once */
    key(21, 0);
    btn(B_HOME, 0);
    fframe();
    mblocks(2);
    ck("HOME + D stopped: A at once", duo_pat[0] == 0 && duo_pat_play[0] == 0);

    /* 3. each track's patterns */
    for (k = 0; k < NTRK; k++)
        memset(trk[k].step, 0, sizeof trk[k].step);
    btn(B_HOME, 1);
    key(2, 1);
    key(2, 0);
    btn(B_HOME, 0);                                   /* track 2 */
    fpress(B_SEQ);
    fturn(EN_K1, 1);
    ck("SEQ on track 2: the step written into track 2's pattern A, track 1's untouched",
       trk[1].step[0].n == 1 && !trk[0].step[0].n && da_sq == 1);
    fpress(B_EDIT);
    da_su_row = 6;
    fturn(EN_ALGO, 2);
    ck("SETUP > PATTERN two right: C (track 2's alone)", duo_pat[1] == 2 && duo_pat[0] == 0);
    fpress(B_EDIT);
    fpress(B_EDIT);                                   /* (SONG, then STEPS) */
    fturn(EN_K1, 1);
    ck("  ... STEPS writes into C: steps 33..48", trk[1].step[32].n == 1);
    dump(dir, "trk_seq_t2c");
    fpress(B_SEQ);
    memset(trk[1].step, 0, sizeof trk[1].step);
    pattern(0, 0, 48);
    pattern(1, 2, 55);
    fpress(B_PLAY);
    mblocks(300);
    ck("PLAY: track 1 (A) and track 2 (C) sound together", tgated(0) && tgated(1));
    ck("  ... track 2 plays from its C (G3), track 1 its A (C3)", trk[1].v[0].note == 55u || trk[1].v[1].note == 55u);
    fpress(B_PLAY);
    mblocks(200);

    /* 3b. (v0.9.7) copy and paste a pattern, in the overlay: SAVE copies, SAVE pastes, REC takes it back */
    {
        static step_t was_c[16];
        int pg = da_page;
        trk[0].step[5].flags = SF_ACCENT;             /* (an accent: the whole step is copied) */
        memcpy(was_c, &trk[1].step[32], sizeof was_c);
        btn(B_HOME, 1);
        key(0, 1); key(0, 0);                         /* track 1 */
        key(21, 1); key(21, 0);                       /* its A */
        host_ticks += 300000u; fm1_ms += 300u; fframe();
        fpress(B_SAVE);
        ck("copy: HOME + SAVE copies track 1's A (no SAVE dialog, the overlay says so)", da_clip_on && !da_sv && da_hm >= 2u &&
           !strcmp(da_cp_msg, "COPIED T1A"));
        real_led_pos(); scrn.idle = fm1_ms; da_leds();
        ck("  ... SAVE lit while a pattern is copied", ledq(fm1_led, panel.btn[B_SAVE]));
        dump(dir, "trk_copied");
        key(2, 1); key(2, 0);                         /* track 2 */
        key(26, 1); key(26, 0);                       /* its D */
        fpress(B_SAVE);
        ck("paste: track 2, D, SAVE: track 2's D = track 1's A (notes, the accent), its C untouched",
           duo_pat[1] == 3 && !memcmp(&trk[1].step[48], &trk[0].step[0], 16 * sizeof(step_t)) && trk[1].step[53].flags == SF_ACCENT &&
           !memcmp(&trk[1].step[32], was_c, sizeof was_c) && !strcmp(da_cp_msg, "PASTED T1A > T2D"));
        dump(dir, "trk_pasted");
        fpress(B_REC);
        ck("  ... REC: the paste taken back (track 2's D empty again), no recording", !trk[1].step[48].n && !da_sq_rec &&
           !strcmp(da_cp_msg, "UNDONE T2D"));
        fpress(B_SAVE);
        key(24, 1); key(24, 0);                       /* its C */
        fpress(B_SAVE);
        ck("  ... SAVE again pastes again, anywhere: D, then C", trk[1].step[48].n == 1 && trk[1].step[32].note[0] == 48u);
        btn(B_HOME, 0);
        ck("  ... HOME let go: the copy forgotten, the page as it was (not HOME's tap)", !da_clip_on && !da_hm && da_page == pg);
        btn(B_HOME, 1);
        host_ticks += 300000u; fm1_ms += 300u; fframe();
        fpress(B_SAVE);
        ck("  ... the next hold: SAVE copies again (track 2's C)", da_clip_on && !strcmp(da_cp_msg, "COPIED T2C"));
        btn(B_HOME, 0);
        ck("  ... track 1's A never touched", trk[0].step[0].note[0] == 48u && trk[0].step[5].flags == SF_ACCENT);
        for (k = 0; k < NTRK; k++)
            duo_pat[k] = 0;
        memset(trk[1].step, 0, sizeof trk[1].step);
        trk[0].step[5].flags = 0;
    }

    /* 4. SONG */
    for (k = 0; k < NTRK; k++) {
        memset(trk[k].step, 0, sizeof trk[k].step);
        duo_pat[k] = 0;
    }
    pattern(0, 0, 48);                                /* T1: A C3, B D3 */
    pattern(0, 1, 50);
    pattern(1, 0, 55);                                /* T2: A G3, B A3 */
    pattern(1, 1, 57);
    chain_defaults(&chain_config);
    chain_config.count = 2;
    chain_config.row[0] = (chain_row_t){{0, 0, CHAIN_SILENT, CHAIN_SILENT}, 1};
    chain_config.row[1] = (chain_row_t){{1, 1, CHAIN_SILENT, CHAIN_SILENT}, 2};
    duo_song_on = 1;
    da_song_store();
    fpress(B_PLAY);
    mblocks(60);
    ck("SONG: PLAY starts its first section (T1 A, T2 A)", duo_song.row == 0 && duo_pat_play[0] == 0 && duo_pat_play[1] == 0);
    {
        uint32_t ok1 = to_top(0, 3000);
        mblocks(2);
        ck("  ... after one pass the second (x2): T1 B and T2 B, on the same step",
           ok1 && duo_song.row == 1 && duo_pat_play[0] == 1 && duo_pat_play[1] == 1 && trk[0].seq_idx == trk[1].seq_idx);
        mblocks(300);
        {   /* (HERA: any of its six voices) */
            uint32_t vk, hit = 0;
            for (vk = 0; vk < NVOICE; vk++)
                hit |= trk[1].v[vk].note == 57u && trk[1].v[vk].gate;
            ck("  ... T2 plays B (A3)", hit);
        }
        to_top(0, 3000);
        mblocks(2);
        ck("  ... its second repeat: still B", duo_song.row == 1 && duo_pat_play[0] == 1);
        to_top(0, 3000);
        mblocks(2);
        ck("  ... then the song again from its first", duo_song.row == 0 && duo_pat_play[0] == 0);
    }
    fpress(B_PLAY);
    mblocks(200);
    chain_config.row[0].slot[1] = CHAIN_SILENT;
    fpress(B_PLAY);
    mblocks(300);
    ck("a \"-\" in a section: that track silent there", tgated(0) && !tgated(1));
    fpress(B_PLAY);
    mblocks(200);
    /* the page's knobs */
    da_sq = 3;
    da_sg_row = 1;
    fturn(EN_K2, 1);
    ck("SONG page, line 1, KNOB 2: T2's pattern (- stays at the end: no wrap)", chain_config.row[0].slot[1] == CHAIN_SILENT);
    fturn(EN_K2, -2);
    ck("  ... left twice: C", chain_config.row[0].slot[1] == 2);
    fturn(EN_ALGO, 3);
    ck("  ... ALGORITHM: the repeats (1 -> 4)", chain_config.row[0].repeat == 4);
    da_sg_row = 3;                                    /* END */
    fturn(EN_ALGO, 1);
    ck("END, ALGORITHM right: a third section, a copy of the second", chain_config.count == 3 &&
       chain_config.row[2].slot[0] == 1 && chain_config.row[2].repeat == 2);
    dump(dir, "trk_song");
    da_sg_row = 2;
    fturn(EN_ALGO, -2);
    ck("line 2, ALGORITHM left past x1: the song ends before it (1 section)", chain_config.count == 1);
    da_sg_row = 0;
    fturn(EN_ALGO, -1);
    ck("MODE, ALGORITHM left: PATTERN", !duo_song_on);
    da_sq = 0;

    /* 5. kept with the session */
    duo_song_on = 1;
    duo_mute = 5;
    duo_pat[0] = 3; duo_pat[1] = 1; duo_pat[2] = 2; duo_pat[3] = 0;
    da_song_store();
    duo_song_on = 0; duo_mute = 0;
    memset((void *)duo_pat, 0, sizeof duo_pat);
    da_song_restore();
    ck("the song settings back from the chain record (SONG ON, mutes 1 + 3, D B C A)", duo_song_on == 1 && duo_mute == 5 &&
       duo_pat[0] == 3 && duo_pat[1] == 1 && duo_pat[2] == 2 && duo_pat[3] == 0 && chain_config.count == 1);
    chain_config.rsv[0] = chain_config.rsv[1] = chain_config.rsv[2] = 0;
    da_song_restore();
    ck("a session from before v0.9.0 (zeros): SONG OFF, nothing muted, A everywhere",
       !duo_song_on && !duo_mute && !duo_pat[0] && !duo_pat[1] && !duo_pat[2]);
    {   /* through a whole project, as the autosave keeps it */
        static project_t pj;
        duo_song_on = 1; duo_mute = 2; duo_pat[2] = 3;
        da_song_store();
        project_capture(&pj);
        duo_song_on = 0; duo_mute = 0; duo_pat[2] = 0;
        chain_defaults(&chain_config);
        ck("  (the session loads)", project_restore_runtime(&pj) == 0);
        da_song_restore();
        ck("  ... and through a saved session (the autosave's record)", duo_song_on == 1 && duo_mute == 2 && duo_pat[2] == 3);
    }

    {   /* (v0.9.1) a pattern key during a song: PATTERN mode, the tracks on where they were, a "-" one muted */
        chain_defaults(&chain_config);
        chain_config.count = 1;
        chain_config.row[0] = (chain_row_t){{1, 2, CHAIN_SILENT, 0}, 4};
        duo_song_on = 1;
        duo_mute = duo_solo = 0;
        da_song_store();
        da_trk_select(0);
        fpress(B_PLAY);
        mblocks(100);
        btn(B_HOME, 1);
        key(26, 1);                                   /* G: track 1, pattern D */
        key(26, 0);
        btn(B_HOME, 0);
        ck("a pattern key in a song: PATTERN mode; T1 asks D, T2 stays on C, T3 (\"-\") muted, T4 on A",
           !duo_song_on && duo_pat[0] == 3 && duo_pat[1] == 2 && (duo_mute & 4u) && duo_pat[3] == 0);
        fpress(B_PLAY);
        mblocks(200);
        duo_mute = 0;
        duo_solo = 9;
        da_song_store();
        duo_solo = 0;
        da_song_restore();
        ck("the solos kept with the mutes (rsv[1] high bits)", duo_solo == 9 && duo_mute == 0);
        duo_solo = 0;
        da_song_store();
    }

    /* 5b. (v0.9.8) PROJECTS: SAVE, EDIT; SAVE writes the music into P2, EDIT twice loads it back */
    {
        static step_t was[NTRK][64];
        static uint8_t pt[DP_SIZE];
        uint32_t tr;
        int pg = da_page;
        transport_req = 2; mblocks(20);
        for (tr = 0; tr < 4u; tr++) {
            memset(trk[tr].step, 0, sizeof trk[tr].step);
            pattern(tr, tr & 3u, 48u + tr);
            memcpy(was[tr], trk[tr].step, sizeof was[tr]);
        }
        chain_defaults(&chain_config); chain_config.count = 2;
        duo_song_on = 0; duo_mute = 4; duo_solo = 0; duo_pat[0] = 0; duo_pat[1] = 1; duo_pat[2] = 2; duo_pat[3] = 3;
        song.g[G_RTYPE] = 5; song.g[G_SYNC] = 2;
        memcpy(pt, duo_cur(1, trk[1].p[P_E7]), DP_SIZE); pt[HR_NOISE] = 99; pt[DP_DTYPE] = 2;
        duo_set_patch(1, pt); trk[1].p[P_E7] = DUO_OWN;
        fpress(B_SAVE);
        fpress(B_EDIT);
        ck("PROJECTS: SAVE, then EDIT opens it", da_sv == 2u);
        fturn(EN_PRESET, 1);
        ck("  ... PRESETS picks P2 (its name: SONG 2, the slot empty)", da_pj_slot == 1u && !strcmp(da_sv_name, "SONG 2") && !project_used(1));
        {
            uint32_t z = 1, i;
            for (i = 6; i < 13u; i++)
                z &= !da_sv_name[i];
            ck("  ... nothing of the name before left behind it", z);
        }
        dump(dir, "proj_dialog");
        fpress(B_SAVE);
        ck("  ... SAVE: the music in P2 (named), the dialog closed, \"SAVED(RAM) P2\"", !da_sv && project_used(1) &&
           !strcmp(da_msg, "SAVED(RAM) P2"));
        {
            char b[16];
            project_name(1, b);
            ck("  ... P2 named SONG 2", !strcmp(b, "SONG 2"));
        }
        for (tr = 0; tr < 4u; tr++)                       /* everything else */
            memset(trk[tr].step, 0, sizeof trk[tr].step);
        chain_defaults(&chain_config);
        duo_mute = 0; duo_pat[1] = duo_pat[2] = duo_pat[3] = 0; song.g[G_RTYPE] = 1; song.g[G_SYNC] = 0;
        pt[HR_NOISE] = 10; pt[DP_DTYPE] = 0; duo_set_patch(1, pt);
        fpress(B_SAVE);
        fpress(B_EDIT);
        ck("  ... PROJECTS again: on P2 (the one now)", da_sv == 2u && da_pj_slot == 1u);
        fpress(B_EDIT);
        ck("  ... EDIT once: asks (nothing loaded yet)", da_sv == 2u && da_pj_arm == 2u && !trk[0].step[0].n);
        dump(dir, "proj_ask");
        fpress(B_EDIT);
        {
            int same = 1;
            for (tr = 0; tr < 4u; tr++)
                same &= !memcmp(was[tr], trk[tr].step, sizeof was[tr]);
            ck("  ... EDIT again: P2 loaded: every track's patterns", !da_sv && same && !strcmp(da_msg, "LOADED P2"));
        }
        ck("  ... the SONG's (2 sections), the mutes, each track's pattern", chain_config.count == 2 && duo_mute == 4 &&
           duo_pat[1] == 1 && duo_pat[2] == 2 && duo_pat[3] == 3);
        ck("  ... the effects (GATED, KEY TRACK 2), track 2's sound (its bytes, its DRIVE DIST)", song.g[G_RTYPE] == 5 &&
           song.g[G_SYNC] == 2 && duo_cur(1, trk[1].p[P_E7])[HR_NOISE] == 99 && duo_cur(1, trk[1].p[P_E7])[DP_DTYPE] == 2);
        fpress(B_SAVE); fpress(B_EDIT);
        fturn(EN_PRESET, 1);                              /* P3: empty */
        fpress(B_EDIT); fpress(B_EDIT);
        ck("  ... an empty slot does not load (\"EMPTY SLOT\")", da_sv == 2u && !strcmp(da_msg, "EMPTY SLOT"));
        fpress(B_PLAY); mblocks(20);
        fpress(B_SAVE);
        ck("  ... playing, SAVE does not write (\"STOP TO SAVE\")", da_sv == 2u && !project_used(2) && !strcmp(da_msg, "STOP TO SAVE"));
        fpress(B_PLAY); mblocks(20);
        fpress(B_FX);
        ck("  ... a page button closes it", !da_sv);
        da_goto(pg);
        for (tr = 0; tr < 4u; tr++)
            memset(trk[tr].step, 0, sizeof trk[tr].step);
        chain_defaults(&chain_config);
        duo_mute = 0; memset((void *)duo_pat, 0, sizeof duo_pat); song.g[G_RTYPE] = 1; song.g[G_SYNC] = 0;
    }

    /* 7. (v0.9.9) the MIXER (HOME twice) and the EQ (FX after DRIVE) */
    {
        uint32_t tr;
        static project_t pj;
        transport_req = 2; mblocks(20);
        for (tr = 0; tr < 4u; tr++) {
            memset(trk[tr].step, 0, sizeof trk[tr].step);
            pattern(tr, 0, 48u + 7u * tr);
            trk[tr].p[P_LEVEL] = 104; trk[tr].p[P_PAN] = 0;
        }
        duo_mix.mute = duo_mix.solo = 0;
        da_goto(3);
        fpress(B_HOME);
        ck("MIXER: HOME (away): CTRL, no mixer yet", da_page == 0 && !da_mx);
        fpress(B_HOME);
        ck("  ... HOME again on CTRL: the MIXER", da_mx == 1u && da_mx_row == 0u);
        fturn(EN_K2, -10);
        ck("  ... K2 on LEVEL: track 2's level down 10, the others as they were", trk[1].p[P_LEVEL] == 94 && trk[0].p[P_LEVEL] == 104);
        fturn(EN_SELECT, 1);
        fturn(EN_K3, 20);
        ck("  ... SELECT: PAN; K3: track 3 right 20", da_mx_row == 1u && trk[2].p[P_PAN] == 20);
        fpress(B_PLAY);
        mblocks(300);
        da_mx_meters();
        ck("  ... playing: the four meters move", da_mx_m[0] && da_mx_m[1] && da_mx_m[2] && da_mx_m[3]);
        dump(dir, "mixer");
        fturn(EN_SELECT, 1);
        fturn(EN_K1, 1);
        mblocks(20);
        ck("  ... MUTE: K1 right mutes track 1: its sound fades to nothing (the sequence plays on)",
           duo_mix.mute == 1u && duo_mxg[0] == 0 && duo_mxg[1] == 4096 && song.playing);
        {
            int32_t pk = 0;
            uint32_t b;
            trk[0].peak = 0;                              /* (what it held from before the mute) */
            for (b = 0; b < 40u; b++) { block(); pk = trk[0].peak > pk ? trk[0].peak : pk; trk[0].peak = 0; }
            ck("  ... track 1 silent in the mix", pk == 0);
        }
        fturn(EN_K1, -1);
        fturn(EN_SELECT, 1);
        fturn(EN_K4, 1);
        mblocks(20);
        ck("  ... SOLO: K4 right solos track 4: the other three silent, track 4 sounds",
           !duo_mix.mute && duo_mix.solo == 8u && !duo_mxg[0] && !duo_mxg[1] && !duo_mxg[2] && duo_mxg[3] == 4096);
        dump(dir, "mixer_solo");
        project_capture(&pj);
        duo_mix.solo = 0; trk[1].p[P_LEVEL] = 104; trk[2].p[P_PAN] = 0;
        project_restore_runtime(&pj);
        ck("  ... kept with the session: the solo, track 2's level, track 3's pan", duo_mix.solo == 8u && trk[1].p[P_LEVEL] == 94 &&
           trk[2].p[P_PAN] == 20);
        fturn(EN_K4, -1);
        fpress(B_PLAY);
        mblocks(20);
        {   /* a sound loaded onto a track keeps the track's level and pan */
            int16_t lv = trk[1].p[P_LEVEL];
            fpress(B_HOME);                               /* (closes the mixer) */
            ck("  ... HOME in the mixer closes it", !da_mx);
            btn(B_HOME, 1); key(2, 1); key(2, 0); btn(B_HOME, 0);
            fturn(EN_PRESET, 3);
            ck("LEVEL and PAN the track's: a new sound on track 2 keeps its level", trk[1].p[P_LEVEL] == lv);
        }
        /* the EQ: FX, then FX through REVERB DELAY CHORUS DRIVE, then the EQ */
        fpress(B_FX);
        for (tr = 0; tr < 5u; tr++)
            fpress(B_FX);
        ck("EQ: FX after DRIVE's pop-up: the EQ", da_eq == 1u && !pnl_fx);
        fturn(EN_K1, 40);
        fturn(EN_K3, 20);
        fframe();                                         /* (the coefficients: the next frame's) */
        ck("  ... row 1: K1 LOW CUT on (40), K3 BAND 1's gain +20 (about +4.8 dB): both bands on", duo_mix.eq[EQ_LC] == 40 &&
           duo_mix.eq[EQ_1G] == 84 && eq_on[eq_pub][0] && eq_on[eq_pub][1] && !eq_on[eq_pub][3]);
        fturn(EN_SELECT, 1);
        fturn(EN_K1, -30);
        fframe();
        ck("  ... SELECT: row 2; K1 HIGH CUT down from OFF: on", da_eq_row == 1u && duo_mix.eq[EQ_HC] == 97 && eq_on[eq_pub][3]);
        { uint32_t w; for (w = 0; w < 200u; w++) { host_ticks += 16000u; fm1_ms += 16u; fframe(); } }   /* (the sound's name banner gone) */
        dump(dir, "eq");
        da_eq_resp();
        {
            int16_t c50 = da_eq_curve[0], c_hi = da_eq_curve[99];
            ck("  ... the curve: down at 20 Hz (LOW CUT), down at 20 kHz (HIGH CUT)", c50 < -60 && c_hi < -60);
        }
        {   /* (v0.9.10) the red dots: each frequency's x on the graph within a pixel; none for a cut set to OFF */
            static const uint8_t FI[4] = {EQ_LC, EQ_1F, EQ_HC, EQ_2F};
            uint32_t j, ok = 1;
            for (j = 0; j < 4u; j++) {
                uint32_t i = FI[j];
                double hz = (double)eq_hz_q8(i == EQ_LC ? 0u : i == EQ_HC ? 2u : 1u, duo_mix.eq[i]) / 256.0;
                double want = 200.0 * log2(hz / 20.0) / log2(1000.0);
                int32_t got = da_eq_dot_x(i);
                if (got < 0 || fabs(got - want) > 1.0)
                    ok = 0, printf("    dot %u: %d, %.1f Hz -> %.2f\n", i, got, hz, want);
            }
            {
                uint8_t lc = duo_mix.eq[EQ_LC], hc = duo_mix.eq[EQ_HC];
                duo_mix.eq[EQ_LC] = 0, duo_mix.eq[EQ_HC] = 127;
                ok &= da_eq_dot_x(EQ_LC) < 0 && da_eq_dot_x(EQ_HC) < 0;
                duo_mix.eq[EQ_LC] = lc, duo_mix.eq[EQ_HC] = hc;
            }
            ck("  ... the red dots: at each frequency on the graph (within 1 px); none for a cut set to OFF", ok);
        }
        fpress(B_FX);
        ck("  ... FX again: closed, the FX page", !da_eq && !pnl_fx && da_page == PNL_FXPG);
        project_capture(&pj);
        memcpy(duo_mix.eq, DUO_MIX_DEF, 8);
        project_restore_runtime(&pj);
        ck("  ... the EQ kept with the session", duo_mix.eq[EQ_LC] == 40 && duo_mix.eq[EQ_HC] == 97);
        memset(pj.fm6[0] + DP_SIZE, 0, 16);
        pj.sum = proj_sum(&pj);                           /* (as one saved before: its own checksum) */
        project_restore_runtime(&pj);
        ck("  ... a session before v0.9.9 (no mix record): flat, nothing muted or soloed",
           !memcmp(duo_mix.eq, DUO_MIX_DEF, 8) && !duo_mix.mute && !duo_mix.solo);
        da_goto(0);
        for (tr = 0; tr < 4u; tr++)
            memset(trk[tr].step, 0, sizeof trk[tr].step);
    }

    /* 6. MIDI, texts */
    da_trk_select(2);
    duo_mute = 0;
    mblocks(400);
    midi_rx_note(0x90u, 60u, 100u);
    mblocks(4);
    ck("MIDI note-on: the selected track (3) plays it", tgated(2) && !tgated(0));
    midi_rx_note(0x80u, 60u, 0u);
    mblocks(4);
    ck("the hints fit", text_w(&AF_X, "SELECT=LINE  K1-K4=PATTERN  ALGO=x") <= 212 &&
       text_w(&AF_X, "SELECT=LINE  ALGO=PATTERN / SONG") <= 212 && text_w(&AF_X, "F-B TRACK  C-F MUTE  G-C SOLO") <= 212 &&
       text_w(&AF_X, "SELECT  ALGO  EDIT=SONG  SEQ=CLOSE") <= 212);
    ck("the foot fits: S12 UNISON LEAD (the widest factory one) in the smaller font, a 12-letter saved name too",
       35 + text_w(&AF_M, "D12") + 6 + text_w(&AF_M, "OCTAVE BASS") <= 198 && 35 + text_w(&AF_M, "U32") + 6 + text_w(&AF_M, "MMMMMMMMMMMM") <= 238);
    trk[2].user = 0;
    trk[2].p[P_E7] = (int16_t)duo_slot_of(11);
    dump(dir, "trk_foot_long");
    printf(bad ? "duo_tracks_test: %d FAILED\n" : "duo_tracks_test: ok\n", bad);
    return bad ? 1 : 0;
}
