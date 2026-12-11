/* SPDX-License-Identifier: GPL-3.0-only
 * DUO's CLOCK (duo_app.c, the ARP pop-up; voice.c lfo_clk_*, seq.c lfo_clk_block), as the Pro-One's LFO / CLOCK:
 *   build/host/duo_clock_test OUT   ->  OUT/clk_arp.ppm (the ARP pop-up) and checks:
 * 1. power-on: CLOCK LFO (settings without its byte too); the tempo is the LFO's (a 1/16 a cycle of track 1's LFO).
 * 2. CLOCK LFO: the arpeggio steps on the LFO's edges, at RATE's frequency, and stays on them when RATE moves (TEMPO).
 * 3. the sequencer from PLAY: its steps on the LFO's edges too.
 * 4. TEMPO (the ARP pop-up, SEQ > SETUP, its CC) turns the LFO's RATE; the shown tempo is the LFO x 15.
 * 5. CLOCK MIDI: kept with the settings; the sequencer waits for the MIDI clock, from the inputs MIDI IN takes, and
 *    follows its tempo; nothing moves without it; back to LFO.
 * 6. CLOCK INT (v0.5.0): a fixed tempo, TEMPO in BPM (the LFO's RATE untouched), the sequencer at it; its CC; kept.
 *    CLK OUT: MIDI clock out on USB, 24 a beat at INT's tempo and at the LFO's, START with PLAY, STOP; none with CLOCK MIDI
 *    or CLK OUT OFF; kept. */
#define UI_TEST_NO_MAIN 1
#define FELUCCA_DUO_ONLY 1
#include "ui_test.c"
#include "../firmware/src/duo_app.c"
#include <stdio.h>
#include <math.h>

static int bad;
static void ccheck(const char *what, int ok)
{
    printf("duo clock: %-96s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
}
static void dump(const char *dir, const char *name)
{
    char p[256];
    uint32_t i;
    FILE *f;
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
static uint32_t nblk;                                   /* blocks rendered: the time, CTL samples each */
static void block(void)
{
    int32_t o[2 * CTL];
    mix_block(o, CTL);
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
static uint32_t want_step(uint32_t r)                  /* 2^32 x CTL / LFO_INC[r], rounded down */
{
    return (uint32_t)((((uint64_t)1 << 32) * CTL) / LFO_INC[r]);
}
/* the blocks the LFO of track 1 starts a cycle in (its phase wrapped), the blocks the arp starts a step in, over nb blocks:
 * how many arp steps there were, how many of them were not within a block of an LFO edge, and their mean spacing */
static uint32_t arp_vs_lfo(uint32_t nb, uint32_t *off_edge, uint32_t *mean)
{
    uint32_t i, j, steps = 0, first = 0, last = 0, prev_idx = trk[0].arp_idx, ph = trk[0].lfo_ph;
    static uint8_t wrap[20000], fire[20000];
    for (i = 0; i < nb && i < 20000u; i++) {
        block();
        wrap[i] = trk[0].lfo_ph < ph;
        fire[i] = trk[0].arp_idx != prev_idx;
        ph = trk[0].lfo_ph;
        prev_idx = trk[0].arp_idx;
    }
    *off_edge = 0;
    for (i = 0; i < nb && i < 20000u; i++) {
        int near = 0;
        if (!fire[i])
            continue;
        for (j = i ? i - 1u : 0u; j <= i + 1u && j < nb; j++)
            near |= wrap[j];
        *off_edge += !near;
        if (!steps)
            first = i;
        last = i;
        steps++;
    }
    *mean = steps > 1u ? (last - first) * CTL / (steps - 1u) : 0u;
    return steps;
}
/* the USB MIDI out queue drained: how many clocks, STARTs and STOPs went out */
static uint32_t n_f8, n_fa, n_fc;
static void drain(void)
{
    while (mo_r != mo_w) {
        uint32_t st = (midi_out_q[mo_r % MQ] >> 8) & 0xFFu;
        n_f8 += st == 0xF8u;
        n_fa += st == 0xFAu;
        n_fc += st == 0xFCu;
        mo_r++;
    }
}
static void blocks_out(uint32_t nb) { uint32_t k; for (k = 0; k < nb; k++) { block(); drain(); } }
/* MIDI clock in from source src (1 USB, 2 TRS) */
static void rt(uint32_t status, uint32_t src) { midi_enqueue(status << 8 | 0x0Fu, src); }

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    uint32_t i, off, mean, steps;
    { uint32_t gi; for (gi = 0; gi < G_COUNT; gi++) song.g[gi] = GP[gi].def; }
    panel_init();
    da_init();
    for (i = 0; i < 20u; i++)
        fframe();

    /* 1. power-on */
    ccheck("power-on: CLOCK LFO (no settings saved yet), G_CLOCK internal", da_clk == 0 && lfo_clk_on && !song.g[G_CLOCK]);
    *da_cfg_byte(0) = 0xD0; *da_cfg_byte(1) = 0x01; *da_cfg_byte(DA_CFG_CLK) = 0; da_cfg_load();
    ccheck("settings from before CLOCK (its byte 0): LFO", da_clk == 0 && lfo_clk_on);
    trk[0].p[P_LRATE] = 96;
    block();
    ccheck("the tempo is the LFO's: a 1/16 one cycle of track 1's LFO (RATE 96, 7.82 Hz)",
          lfo_clk_step == want_step(96) && div_samples(2) == want_step(96) && beat_samples() == 4u * want_step(96));

    /* 2. the arpeggio on the LFO's edges */
    {
        uint32_t s0;
        apply_preset_to(&trk[0], 8);                    /* D9 FP ARP: UP, 1/16 */
        trk[0].p[P_E7] = 8;
        da_factory_extras(&trk[0], 8);
        ccheck("D9 FP ARP brings its arpeggio and an LFO of 117 BPM (RATE 96)", trk[0].p[P_AMODE] == 1 && trk[0].p[P_LRATE] == 96);
        trk[0].p[P_LTRIG] = 0;
        trk[0].p[P_ASWING] = 0;                          /* (TRIG NOTE: CLOCK LFO keeps track 1's LFO free all the same) */
        for (i = 0; i < 37u; i++)
            block();                                    /* (somewhere in the LFO's cycle) */
        s0 = trk[0].lfo_ph;
        input_on(&trk[0], 60, 100); input_on(&trk[0], 64, 100); input_on(&trk[0], 67, 100);
        ccheck("a key does not restart the clocking LFO", trk[0].lfo_ph == s0);
        steps = arp_vs_lfo(8000, &off, &mean);           /* (5.8 s: about 45 steps) */
        printf("   %u steps, %u off an edge, %u samples apart (a cycle %u)\n", steps, off, mean, want_step(96));
        ccheck("the arpeggio: every step after the first on an LFO edge, a cycle apart", steps >= 40u && off <= 1u &&
              (mean + 32u > want_step(96) && mean < want_step(96) + 32u));
        /* TEMPO moves RATE while it plays: the steps stay on the edges, at the new rate */
        fframe();                                       /* (the app sees the new sound: HOME, which closes pop-ups) */
        da_ar = 1; da_ar_row = 5; da_ar_until = 0;
        fturn(EN_ALGO, 1); fturn(EN_ALGO, 1); fturn(EN_ALGO, 1);
        ccheck("TEMPO in the ARP pop-up turns the LFO's RATE (three detents: 99)", trk[0].p[P_LRATE] == 99);
        steps = arp_vs_lfo(8000, &off, &mean);
        printf("   %u steps, %u off an edge, %u samples apart (a cycle %u)\n", steps, off, mean, want_step(99));
        ccheck("  ... the arpeggio follows, still on the edges", off == 0u && mean + 32u > want_step(99) && mean < want_step(99) + 32u);
        for (i = 0; i < 6u; i++) {                       /* a sweep, a block apart: the clock never loses the LFO */
            trk[0].p[P_LRATE] = (int16_t)(80 + i * 7u);
            block();
        }
        trk[0].p[P_LRATE] = 105;
        steps = arp_vs_lfo(3000, &off, &mean);
        printf("   after a sweep: %u steps, %u off an edge\n", steps, off);
        ccheck("  ... and after RATE swept, a block a step: on the edges", steps > 20u && off == 0u);
        trk_all_off(&trk[0]);
        arp_forget(&trk[0]);
        trk[0].nheld = 0;
        trk[0].p[P_AMODE] = 0;
    }

    /* 3. the sequencer from PLAY: step 0 at once, the next on the LFO's edges */
    {
        uint32_t idx, ph, edge_bad = 0, n = 0, k;
        for (i = 0; i < 4u; i++) {
            memset(&trk[0].step[i], 0, sizeof trk[0].step[i]);
            trk[0].step[i].note[0] = (uint8_t)(48 + i); trk[0].step[i].n = 1; trk[0].step[i].time = ST_NOTE; trk[0].step[i].vel = 100;
        }
        trk[0].p[P_SLEN] = 4; trk[0].p[P_SDIV] = 2; trk[0].p[P_LRATE] = 100;
        for (i = 0; i < 11u; i++)
            block();
        transport_req = 1;
        block();
        ccheck("PLAY: playing, track 1's LFO from its edge", song.playing && trk[0].lfo_ph <= 2u * lfo_clk_inc);
        idx = trk[0].seq_idx; ph = trk[0].lfo_ph;
        for (k = 0; k < 4000u; k++) {
            int wrapped;
            block();
            wrapped = trk[0].lfo_ph < ph;
            if (trk[0].seq_idx != idx) {
                n++;
                edge_bad += !wrapped && trk[0].lfo_ph > 2u * lfo_clk_inc && trk[0].lfo_ph < 0xFFFFFFFFu - 2u * lfo_clk_inc;
            }
            idx = trk[0].seq_idx; ph = trk[0].lfo_ph;
        }
        printf("   %u steps, %u off an edge\n", n, edge_bad);
        ccheck("the sequencer steps on the LFO's edges", n >= 25u && edge_bad == 0u);
        transport_req = 2;
        block();
    }

    /* 4. TEMPO: the SEQ pop-up, its CC, what it shows */
    {
        char b[16];
        da_ar = 0; da_sq = 2; da_su_row = 3;             /* SEQ > SETUP > TEMPO */
        trk[0].p[P_LRATE] = 96;
        fturn(EN_ALGO, -1);
        ccheck("TEMPO in SEQ > SETUP: the LFO's RATE (96 -> 95)", trk[0].p[P_LRATE] == 95);
        da_sq = 0;
        da_ctl_apply(DA_NPG + 5u, 127);
        ccheck("TEMPO's CC (77): the LFO's RATE", trk[0].p[P_LRATE] == 127);
        trk[0].p[P_LRATE] = 96; da_tempo_text(b);
        ccheck("the tempo shown at RATE 96: 117 (7.82 Hz x 15)", !strcmp(b, "117"));
        trk[0].p[P_LRATE] = 60; da_tempo_text(b);
        ccheck("  ... at 60 (1.18 Hz): 17.7", !strcmp(b, "17.7"));
        trk[0].p[P_LRATE] = 96;
        da_ar = 1; da_ar_row = 6; da_ar_until = 0;
        ui.force = 1; da_draw(); dump(dir, "clk_arp");
        fturn(EN_SELECT, 1);
        ccheck("the ARP pop-up: SELECT from CLOCK to CLK OUT", da_ar_row == 7);
        fturn(EN_SELECT, 1);
        ccheck("  ... and from there it wraps to MODE", da_ar_row == 0);
    }

    /* 5. CLOCK MIDI */
    {
        uint32_t idx, moved = 0, k, t_ms, pulses;
        da_ar = 1; da_ar_row = 6; da_ar_until = 0;
        fturn(EN_ALGO, 1);
        ccheck("CLOCK: ALGORITHM right from LFO, INT (v0.5.0): G_CLOCK internal, the LFO free of it",
               da_clk == DA_CLK_INT && song.g[G_CLOCK] == 0 && !lfo_clk_on);
        fturn(EN_ALGO, 1);
        ccheck("CLOCK: ALGORITHM right again, MIDI: G_CLOCK external, the LFO free of it", da_clk == 1 && song.g[G_CLOCK] == 1 && !lfo_clk_on);
        ccheck("  ... kept with the settings", *da_cfg_byte(DA_CFG_CLK) == 1);
        da_clk = 0; da_cfg_load();
        ccheck("  ... and read back", da_clk == 1 && song.g[G_CLOCK] == 1);
        fturn(EN_ALGO, 1);
        ccheck("  ... ALGORITHM right again: MIDI still", da_clk == 1);
        ui.force = 1; da_draw(); dump(dir, "clk_arp_midi");
        da_ar = 0;
        block();
        transport_req = 1;                              /* PLAY on the FM-1 (Felucca's external clock: as a Start) */
        block();
        idx = trk[0].seq_idx;
        for (k = 0; k < 1000u; k++) {                   /* (0.73 s) */
            block();
            moved += trk[0].seq_idx != idx;
            idx = trk[0].seq_idx;
        }
        ccheck("no MIDI clock: PLAY waits, no step goes by, and it stops after half a second", !moved && !song.playing);
        fm_midi_src = 0;                                /* MIDI IN: USB */
        rt(0xFA, 2);
        for (k = 0; k < 4u; k++)
            block();
        ccheck("MIDI IN USB: a Start from the TRS input is not taken", !song.playing);
        fm_midi_src = 3;                                /* ALL */
        rt(0xFA, 2);
        block();
        ccheck("MIDI IN ALL: the TRS input's Start starts it", song.playing);
        idx = trk[0].seq_idx;
        t_ms = fm1_ms; pulses = 0;
        for (k = 0; k < 3000u; k++) {                   /* 24 a beat at 150 BPM: one each 16.67 ms */
            while (fm1_ms >= t_ms + pulses * 50u / 3u) {
                rt(0xF8, 2);
                pulses++;
            }
            block();
            moved += trk[0].seq_idx != idx;
            idx = trk[0].seq_idx;
        }
        printf("   %u pulses, %u steps, tempo %d\n", pulses, moved, song.g[G_BPM]);
        ccheck("the sequencer follows the MIDI clock (150 BPM: a 1/16 each 6 pulses)", song.g[G_BPM] == 150 &&
              moved + 2u >= pulses / 6u && moved <= pulses / 6u + 2u);
        for (k = 0; k < 1000u; k++)
            block();
        ccheck("the clock stops: so does the sequencer (half a second)", !song.playing);
        da_ar = 1; da_ar_row = 6; da_ar_until = 0;
        fturn(EN_ALGO, -1);
        fturn(EN_ALGO, -1);
        block();
        ccheck("CLOCK back to LFO (left twice: INT, LFO)", da_clk == 0 && !song.g[G_CLOCK] && lfo_clk_on && beat_samples() == 4u * lfo_clk_step);
    }

    /* 6. CLOCK INT and CLK OUT (v0.5.0) */
    {
        uint32_t idx, moved = 0, k, rate = (uint32_t)trk[0].p[P_LRATE];
        char b[16];
        usb.config = 1;                                 /* (USB up: MIDI out goes into the queue) */
        drain();
        n_f8 = n_fa = n_fc = 0;
        blocks_out(1378);                               /* CLOCK LFO, CLK OUT ON (the default): the LFO's tempo goes out */
        ccheck("CLK OUT is ON at power-on", clk_out_on == 1);
        {
            double beats = 1378.0 * CTL / beat_samples(), want = beats * 24;
            printf("   LFO: %u clocks in 1 s, want %.1f\n", n_f8, want);
            ccheck("CLOCK LFO: 24 clocks a beat of the LFO's tempo go out", fabs(n_f8 - want) <= 2);
        }
        da_ar = 1; da_ar_row = 6; da_ar_until = 0;
        fturn(EN_ALGO, 1);
        ccheck("CLOCK INT", da_clk == DA_CLK_INT && !lfo_clk_on && !song.g[G_CLOCK]);
        song.g[G_BPM] = 120;
        da_ar_row = 5;
        fturn(EN_ALGO, 3);
        ccheck("TEMPO under INT: the BPM (120 -> 123), the LFO's RATE untouched", song.g[G_BPM] == 123 && trk[0].p[P_LRATE] == (int16_t)rate);
        da_tempo_text(b);
        ccheck("  ... shown as 123", !strcmp(b, "123"));
        da_ctl_apply(DA_NPG + 5u, 127);
        ccheck("  ... its CC: 127 -> 240 BPM", song.g[G_BPM] == 240);
        da_ctl_apply(DA_NPG + 5u, 0);
        ccheck("  ... 0 -> 40 BPM", song.g[G_BPM] == 40);
        song.g[G_BPM] = 150;
        ccheck("  ... a beat at 150 BPM is 0.4 s", beat_samples() == (uint32_t)FS * 60u / 150u);
        ccheck("CLOCK INT kept with the settings", *da_cfg_byte(DA_CFG_CLK) == DA_CLK_INT);
        da_clk = 0; da_cfg_load();
        ccheck("  ... and read back", da_clk == DA_CLK_INT && !lfo_clk_on);
        ui.force = 1; da_draw(); dump(dir, "clk_arp_int");
        da_ar = 0;
        drain();
        n_f8 = n_fa = n_fc = 0;
        transport_req = 1;                              /* PLAY */
        block();
        drain();
        ccheck("PLAY: START goes out, then the first clock in the same block", n_fa == 1 && n_f8 == 1);
        idx = trk[0].seq_idx;
        n_f8 = 0;
        for (k = 0; k < 4134u; k++) {                   /* 3 s at 150 BPM: 7.5 beats, 30 sixteenths, 180 clocks */
            block();
            drain();
            moved += trk[0].seq_idx != idx;
            idx = trk[0].seq_idx;
        }
        printf("   INT 150 BPM, 3 s: %u steps, %u clocks\n", moved, n_f8);
        ccheck("the sequencer at 150 BPM (30 sixteenths in 3 s), 180 clocks out (24 a beat)",
               moved >= 29u && moved <= 31u && n_f8 >= 178u && n_f8 <= 182u);
        transport_req = 2;                              /* stop */
        block();
        drain();
        ccheck("the stop: STOP goes out", n_fc == 1 && !song.playing);
        da_ar = 1; da_ar_row = 7; da_ar_until = 0;
        fturn(EN_ALGO, -1);
        ccheck("CLK OUT: ALGORITHM left, OFF; kept", clk_out_on == 0 && *da_cfg_byte(DA_CFG_CLKOUT) == 1);
        clk_out_on = 1; da_cfg_load();
        ccheck("  ... and read back", clk_out_on == 0);
        n_f8 = 0;
        blocks_out(700);
        ccheck("  ... nothing goes out", n_f8 == 0);
        fturn(EN_ALGO, 1);
        da_ar_row = 6;
        fturn(EN_ALGO, 1);                              /* CLOCK MIDI */
        ccheck("CLK OUT ON, CLOCK MIDI", clk_out_on == 1 && da_clk == DA_CLK_MIDI);
        n_f8 = 0;
        blocks_out(700);
        ccheck("  ... no clock goes out (none back where it came from)", n_f8 == 0);
        fturn(EN_ALGO, -1);
        fturn(EN_ALGO, -1);
        usb.config = 0;
        ccheck("back to CLOCK LFO", da_clk == DA_CLK_LFO && lfo_clk_on);
    }
    printf(bad ? "duo_clock_test: %d FAILED\n" : "duo_clock_test: ok\n", bad);
    return bad ? 1 : 0;
}
