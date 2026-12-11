/* the cases of fx_test.c */
#define NRT 6                            /* the TYPEs (params.c N_RTYPE) */
static const char *const RN[NRT] = {"ROOM", "HALL", "PLATE", "SPRING", "CLOUD", "GATED"};
static double rev_level[NRT], rev_rt[NRT];
static double rev_cost_hall = 1;                    /* (HALL's host cost: the EQ's against it) */
static void reverb_cases(const char *dir)
{
    uint32_t ty, n = 14u * 44100u, nb = 0;
    double per[NRT];
    for (ty = 0; ty < NRT; ty++) {
        double c, a, b;
        clock_t t0;
        fx_reset();
        song.g[G_RTYPE] = (int16_t)ty;
        clear_in();
        burst(44100u / 5u, 90000);
        t0 = clock();
        run_fx(n);
        per[ty] = (double)(clock() - t0) / CLOCKS_PER_SEC / ((double)n / 44100.0);
        a = rms(outL, 22050u, 44100u);
        b = rms(outL, 8u * 44100u, 10u * 44100u);
        c = corr(44100, 4u * 44100u);
        rev_level[ty] = a;
        rev_rt[ty] = rt60(n);
        printf("fx: %-8s tail rms %7.0f (0.5-1 s) %7.0f (8-10 s)  RT60 %5.2f s  L/R correlation %5.2f  host cpu %.1f %% of real time\n", RN[ty], a, b, rev_rt[ty], c, per[ty] * 100);
        {
            char nm[32];
            if (dir) {
                snprintf(nm, sizeof nm, "rev_%s", RN[ty]);
                wav(dir, nm, n);
            }
        }
        fxcheck("stereo: the tail's left and right are not alike (|r| < 0.6)", c < 0.6 && c > -0.6);
        if (ty != 5u)                                   /* (GATED: cut by then, gated_cases) */
            fxcheck("a real tail: not silent, not absurdly loud (rms 300 .. 60000 after 1 s)", a > 300 && a < 60000);
    }
    nb += 0;
    (void)nb;
}
static double goertzel(const int32_t *x, uint32_t a, uint32_t b, double f)
{
    double w = 2 * 3.14159265358979 * f / 44100.0, c = 2 * cos(w), s0 = 0, s1 = 0, s2 = 0;
    uint32_t i;
    for (i = a; i < b; i++) {
        s0 = x[i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return sqrt((s1 * s1 + s2 * s2 - c * s1 * s2) / (double)(b - a)) * 2 / sqrt(2.0);
}
static void corner_cases(void)
{
    uint32_t ty, dc, tn, bad_b = 0, bad_g = 0, n = 34u * 44100u;
    int32_t peak;
    uint32_t i;
    for (ty = 0; ty < NRT; ty++)
        for (dc = 0; dc < 2; dc++)
            for (tn = 0; tn < 2; tn++) {
                double e1, e2;
                fx_reset();
                song.g[G_RTYPE] = (int16_t)ty;
                song.g[G_RSIZE] = (int16_t)(dc ? 127 : 0);
                song.g[G_RDAMP] = (int16_t)(tn ? 127 : 0);
                clear_in();
                for (i = 0; i < 3u * 44100u; i++)
                    rin[i] = (i / 300u) % 2u ? 262000 : -262000;             /* the loudest: a square, the sum of four tracks' sends */
                run_fx(n);
                peak = 0;
                for (i = 0; i < n; i++) {
                    peak = outL[i] > peak ? outL[i] : peak;
                    peak = -outL[i] > peak ? -outL[i] : peak;
                }
                e1 = rms(outL, 5u * 44100u, 8u * 44100u);
                e2 = rms(outL, 28u * 44100u, 31u * 44100u);
                if (peak > (1 << 22))
                    bad_b++;
                if (e2 > e1 * 0.8 + 64)                                  /* (ROOM's old comb loops keep an idle offset of a few LSB: 37 rms at most) */
                    bad_g++;
                if (peak > (1 << 22) || e2 > e1 * 0.8 + 64)
                    printf("fx: corner %s decay %u tone %u: peak %d  rms 5-8 s %.0f  28-31 s %.0f\n", RN[ty], dc * 127, tn * 127, peak, e1, e2);
            }
    fxcheck("corners (6 types x decay 0/127 x tone 0/127, 3 s of full-scale square sends): bounded (peak < 2^22)", !bad_b);
    fxcheck("corners: the tails fall (28-31 s quieter than 5-8 s) - nothing sustains or grows", !bad_g);
}
static void switch_cases(void)
{
    uint32_t a, b, i, n = 3u * 44100u, sw = 44100u + 32u * 40u, bad = 0;
    for (a = 0; a < NRT; a++)
        for (b = 0; b < NRT; b++) {
            int32_t pk = 0, jmp = 0, jprev = 0;
            if (a == b)
                continue;
            fx_reset();
            song.g[G_RTYPE] = (int16_t)a;
            clear_in();
            burst(44100u / 5u, 90000);
            run_fx(sw);
            song.g[G_RTYPE] = (int16_t)b;
            for (i = 0; i < n - sw; i++)
                cin[i] = din[i] = rin[i] = 0;
            {
                static int32_t keep[NMAX];
                memcpy(keep, outL, sw * 4u);
                run_fx(n - sw);
                for (i = 1; i < sw; i++) {
                    int32_t j = keep[i] - keep[i - 1];
                    jprev = (j < 0 ? -j : j) > jprev ? (j < 0 ? -j : j) : jprev;
                }
                for (i = 1; i < 44100u; i++) {
                    int32_t j = outL[i] - outL[i - 1];
                    jmp = (j < 0 ? -j : j) > jmp ? (j < 0 ? -j : j) : jmp;
                    pk = (outL[i] < 0 ? -outL[i] : outL[i]) > pk ? (outL[i] < 0 ? -outL[i] : outL[i]) : pk;
                }
            }
            if (jmp > 3 * jprev + 200) {
                printf("fx: switch %s -> %s: biggest step %d after, %d before\n", RN[a], RN[b], jmp, jprev);
                bad++;
            }
        }
    fxcheck("a type change while the tail rings: no click (no step in the next second over 3x the biggest step before it)", !bad);
}
static void bypass_case(void)
{
    uint32_t i, n = 44100u, nz = 0;
    fx_reset();
    trk[0].p[P_REV] = 0;
    clear_in();
    run_fx(n);
    for (i = 0; i < n; i++)
        nz += outL[i] != 0 || outR[i] != 0;
    fxcheck("REVERB MIX 0 (and a silent send): off, no output, nothing running", !nz && !fx.rev_on);
    trk[0].p[P_REV] = 100;
    burst(2000, 50000);
    run_fx(n);
    fxcheck("..and back on from MIX 0: it runs again", fx.rev_on);
}
static void cost_case(void)
{
    uint32_t ty, rep, n = 4u * 44100u;
    double t[NRT];
    for (ty = 0; ty < NRT; ty++) {
        clock_t t0;
        fx_reset();
        song.g[G_RTYPE] = (int16_t)ty;
        clear_in();
        burst(n, 60000);
        t[ty] = 1e9;
        for (rep = 0; rep < 5; rep++) {                 /* the best of five: a noisy host */
            double dt;
            t0 = clock();
            run_fx(n);
            dt = (double)(clock() - t0) / CLOCKS_PER_SEC / ((double)n / 44100.0);
            t[ty] = dt < t[ty] ? dt : t[ty];
        }
    }
    rev_cost_hall = t[1];
    printf("fx: host cost (share of real time, -O1; the device is ~50x slower): ROOM %.2f %% HALL %.2f %% PLATE %.2f %% SPRING %.2f %% CLOUD %.2f %% GATED %.2f %%\n", t[0] * 100, t[1] * 100, t[2] * 100, t[3] * 100, t[4] * 100, t[5] * 100);
    fxcheck("cost: no type more than 4x HALL's", t[0] < 4 * t[1] && t[2] < 4 * t[1] && t[3] < 4 * t[1] && t[4] < 4 * t[1] && t[5] < 4 * t[1]);
}
static const char *const DN[7] = {"ANALOG", "DIGITAL", "TAPE", "P-PONG", "MULTI", "SLAP", "REVERSE"};
static double peakpos(const int32_t *x, uint32_t a, uint32_t b, double *mag)   /* the biggest |x| in [a, b): its position (ms) */
{
    uint32_t i, bi = a;
    int32_t m = 0;
    for (i = a; i < b; i++)
        if (abs(x[i]) > m) {
            m = abs(x[i]);
            bi = i;
        }
    if (mag)
        *mag = m;
    return bi * 1000.0 / 44100.0;
}
static double band(const int32_t *x, double ms0, double ms1)
{
    return rms(x, (uint32_t)(ms0 * 44.1), (uint32_t)(ms1 * 44.1));
}
static void delay_setup(uint32_t ty, int32_t ms)
{
    int32_t v;
    fx_reset();
    trk[0].p[P_REV] = 0;
    trk[0].p[P_DLY] = 100;
    song.g[G_DTIME] = (int16_t)ty;
    for (v = 0; v < 127 && dly_ms(v) < ms; v++)
        ;
    song.g[G_DRREV] = (int16_t)v;
    song.g[G_DFDBK] = 60;
    clear_in();
}
static void delay_cases(const char *dir)
{
    uint32_t ty, n = 4u * 44100u, i;
    double T, m;
    int ok;
    for (ty = 0; ty < 7; ty++) {
        delay_setup(ty, 200);
        T = dly_ms(song.g[G_DRREV]);
        din[0] = 100000;
        run_fx(n);
        if (dir) {
            char nm[32];
            snprintf(nm, sizeof nm, "dly_%s", DN[ty]);
            for (i = 0; i < n; i++)
                din[i] = 0;
            wav(dir, nm, n);
        }
        switch (ty) {
        case 0: case 1: case 2:
            ok = fabs(peakpos(outL, 100, 44100, &m) - T) < (ty == 2 ? 40 : 14) && m > 1000;
            fxcheck("echo at TIME, then a second at 2 TIME, quieter", ok && band(outL, 2 * T - 30, 2 * T + 30) > 0 && band(outL, 2 * T - 30, 2 * T + 30) < band(outL, T - 30, T + 30));
            break;
        case 3:
            fxcheck("P-PONG: the first echo is on the left (at TIME), the second on the right (2 TIME), the third left again",
                    band(outL, T - 15, T + 15) > 4 * band(outR, T - 15, T + 15) && band(outR, 2 * T - 15, 2 * T + 15) > 3 * band(outL, 2 * T - 15, 2 * T + 15) &&
                    band(outL, 3 * T - 15, 3 * T + 15) > 3 * band(outR, 3 * T - 15, 3 * T + 15));
            break;
        case 4:
            fxcheck("MULTI: four taps at T/4 T/2 3T/4 T, left and right unlike",
                    band(outL, T / 4 - 10, T / 4 + 10) > 100 && band(outR, T / 2 - 10, T / 2 + 10) > 100 && band(outL, T - 10, T + 10) > 100 &&
                    band(outL, T / 4 - 10, T / 4 + 10) > 2 * band(outR, T / 4 - 10, T / 4 + 10) && band(outR, T / 2 - 10, T / 2 + 10) > 2 * band(outL, T / 2 - 10, T / 2 + 10));
            break;
        case 5:
            ok = fabs(peakpos(outL, 100, 44100, &m) - (30 + T / 10)) < 12;
            fxcheck("SLAP: one short echo at 30 ms + TIME / 10, the repeat much smaller", ok && band(outL, 2 * (30 + T / 10) - 15, 2 * (30 + T / 10) + 15) < 0.5 * band(outL, 30 + T / 10 - 15, 30 + T / 10 + 15));
            break;
        default: {
            /* a click followed by a swell is heard backwards: noise whose envelope RISES with time (0 .. 150 ms) comes back falling */
            delay_setup(6, 200);
            for (i = 0; i < 6615; i++)
                din[i] = (int32_t)(noise(120000) * ((double)i / 6615.0));
            run_fx(n);
            fxcheck("REVERSE: a swell (noise rising over 150 ms) comes back as a fade (loud at T + 50 .. 125 ms, 6 x quieter at T + 150 .. 200)",
                    band(outL, T + 50, T + 125) > 4 * band(outL, T + 150, T + 200) && band(outL, T + 50, T + 125) > 3000);
            break;
        }
        }
    }
}
static void delay_extra(void)
{
    uint32_t ty, i, n = 14u * 44100u, bad_b = 0, bad_f = 0;
    int32_t pk;
    for (ty = 0; ty < 7; ty++) {
        double e1, e2;
        delay_setup(ty, 150);
        song.g[G_DFDBK] = 127;
        for (i = 0; i < 3u * 44100u; i++)
            din[i] = (i / 200u) % 2u ? 262000 : -262000;
        run_fx(n);
        pk = 0;
        for (i = 0; i < n; i++)
            pk = abs(outL[i]) > pk ? abs(outL[i]) : pk;
        e1 = rms(outL, 4u * 44100u, 6u * 44100u);
        e2 = rms(outL, 11u * 44100u, 13u * 44100u);
        if (pk > (1 << 22))
            bad_b++;
        if (e2 > e1 * 0.7 + 64) {
            bad_f++;
            printf("fx: %s at FEEDBACK 127: 4-6 s %.0f, 11-13 s %.0f\n", DN[ty], e1, e2);
        }
    }
    fxcheck("all seven types at FEEDBACK 127 after 3 s of loud square sends: bounded", !bad_b);
    fxcheck("..and the repeats fall away (no type sustains or grows)", !bad_f);
    {   /* TIME turned while it rings: no click */
        uint32_t k, bad = 0;
        for (ty = 0; ty < 7; ty++) {
            int32_t jmp = 0, jprev = 0;
            delay_setup(ty, 150);
            for (i = 0; i < 22050u; i++)
                din[i] = (int32_t)(40000 * sin(2 * 3.14159265358979 * 330.0 * i / 44100.0));
            run_fx(2u * 44100u);
            for (i = 1; i < 2u * 44100u; i++)
                jprev = abs(outL[i] - outL[i - 1]) > jprev ? abs(outL[i] - outL[i - 1]) : jprev;
            for (k = 0; k < 2; k++) {
                song.g[G_DRREV] = (int16_t)(song.g[G_DRREV] + 20);
                for (i = 0; i < 44100u; i++)
                    din[i] = 0;
                {
                    static int32_t keep[NMAX];
                    run_fx(32u * 400u);
                    memcpy(keep, outL, 32u * 400u * 4u);
                    for (i = 1; i < 32u * 400u; i++)
                        jmp = abs(keep[i] - keep[i - 1]) > jmp ? abs(keep[i] - keep[i - 1]) : jmp;
                }
            }
            if (jmp > 3 * jprev + 300) {
                printf("fx: TIME turn on %s: biggest step %d, before %d\n", DN[ty], jmp, jprev);
                bad++;
            }
        }
        fxcheck("TIME turned (+20 twice) while it rings: no click (the delay glides)", !bad);
    }
}
static const char *const CN[3] = {"STEREO", "JUNO", "MULTI"};
static void chorus_cases(const char *dir)
{
    uint32_t ty, i, n = 3u * 44100u;
    for (ty = 0; ty < 3; ty++) {
        double c0, c1, d0, d127, lv, ratio0, ratio127, g0, g1;
        fx_reset();
        trk[0].p[P_REV] = 0;
        trk[0].p[P_CHOR] = 100;
        song.g[G_ENGGO] = (int16_t)ty;
        clear_in();
        for (i = 0; i < n; i++)
            cin[i] = noise(50000);
        run_fx(n);
        c0 = corr(44100, n);
        lv = rms(outL, 44100, n) / 28900.0;
        if (dir) {
            char nm[32];
            snprintf(nm, sizeof nm, "cho_%s", CN[ty]);
            wav(dir, nm, n);
        }
        fxcheck("CHORUS: stereo: left and right differ on noise (|r| < 0.97) and it is about as loud as the send (0.3 .. 1.6)", fabs(c0) < 0.97 && lv > 0.3 && lv < 1.6);
        for (i = 0; i < n; i++)
            cin[i] = (int32_t)(40000 * sin(2 * 3.14159265358979 * 1000.0 * i / 44100.0));
        song.g[G_CDEPTH] = 0;
        fx_reset();
        trk[0].p[P_REV] = 0;
        trk[0].p[P_CHOR] = 100;
        song.g[G_ENGGO] = (int16_t)ty;
        song.g[G_CDEPTH] = 0;
        run_fx(n);
        d0 = goertzel(outL, 44100, n, 1000);
        ratio0 = d0;
        fx_reset();
        trk[0].p[P_REV] = 0;
        trk[0].p[P_CHOR] = 100;
        song.g[G_ENGGO] = (int16_t)ty;
        song.g[G_CDEPTH] = 127;
        run_fx(n);
        d127 = goertzel(outL, 44100, n, 1000);
        ratio127 = d127;
        g0 = rms(outL, 44100, n);
        (void)c1; (void)g1; (void)g0;
        printf("fx: %s: the 1 kHz carrier of a 1 kHz tone: DEPTH 0 %.0f, DEPTH 127 %.0f\n", CN[ty], ratio0, ratio127);
        fxcheck("CHORUS: DEPTH 0 leaves a pure delayed tone, DEPTH 127 modulates it (sidebands: the carrier weakens)", ratio0 > 15000 && ratio127 < 0.8 * ratio0);
    }
}
/* (v0.9.5) the DRIVE's TYPE, TONE and OUTPUT of track k: bytes of its sound (eng_duo.c DP_DTYPE ..), as the DRIVE pop-up writes them */
static void drv_set(uint32_t k, int ty, int tone, int out)
{
    uint8_t p[DP_SIZE];
    memcpy(p, duo_cur(k, trk[k].p[P_E7]), DP_SIZE);
    p[DP_DTYPE] = (uint8_t)ty;
    p[DP_DTONE] = (uint8_t)tone;
    p[DP_DOUT] = (uint8_t)out;
    duo_set_patch(k, p);
    trk[k].p[P_E7] = DUO_OWN;
    duo_eff[k].ok = 0;                                  /* (track_dist reads the patch the track has: no render here) */
}
static void drive_cases(void)
{
    static int32_t blk[CTL], full[44100];
    uint32_t ty, i, k;
    double lvl[3], h2[3], h3[3], base;
    for (ty = 0; ty < 3; ty++) {
        host_tracks_init();
        trk[0].p[P_DIST] = 64;
        drv_set(0, (int)ty, 64, 64);
        memset(&trk[0].dist_hp, 0, 4 * sizeof(int32_t));
        memset(rat_st, 0, sizeof rat_st);
        for (k = 0; k < 44100u / CTL; k++) {
            for (i = 0; i < CTL; i++)
                blk[i] = (int32_t)(20000 * sin(2 * 3.14159265358979 * 220.0 * (k * CTL + i) / 44100.0));
            track_dist(&trk[0], blk, CTL);
            for (i = 0; i < CTL; i++)
                full[k * CTL + i] = blk[i];
        }
        lvl[ty] = rms(full, 22050, 44100 - 100);
        h2[ty] = goertzel(full, 22050, 44100 - 100 - (44100 - 100 - 22050) % 200, 440) / goertzel(full, 22050, 44100 - 100, 220);
        h3[ty] = goertzel(full, 22050, 44100 - 100, 660) / goertzel(full, 22050, 44100 - 100, 220);
    }
    printf("fx: DRIVE at GAIN 64 on a 220 Hz tone: SOFT rms %.0f (2nd %.3f, 3rd %.3f of the fundamental), TUBE rms %.0f (2nd %.3f, 3rd %.3f)\n", lvl[0], h2[0], h3[0], lvl[1], h2[1], h3[1]);
    fxcheck("TUBE: as loud as SOFT within 6 dB, with real harmonics, and not SOFT's spectrum", lvl[1] > 0.5 * lvl[0] && lvl[1] < 2 * lvl[0] && h2[1] > 0.02 && fabs(h2[1] - h2[0]) + fabs(h3[1] - h3[0]) > 0.01);
    printf("fx: DIST at GAIN 64 / TONE 64: rms %.0f (%.1f dB re SOFT), 2nd %.3f, 3rd %.3f of the fundamental\n", lvl[2], 20 * log10(lvl[2] / lvl[0]), h2[2], h3[2]);
    fxcheck("DIST: as loud as SOFT within 3 dB; a symmetric hard clip: a strong 3rd (> 0.15), the 2nd far below it (< 1/5)",
            fabs(20 * log10(lvl[2] / lvl[0])) < 3.0 && h3[2] > 0.15 && h2[2] < h3[2] / 5);
    {   /* DIST (v0.8.8, the black op-amp pedal): what its circuit does. A quiet tone (no clipping) through the gain stage:
         * its gain rises with frequency (the 560R / 47R legs); at full GAIN the LM308's bandwidth closes it again (8 kHz
         * far below 1 kHz). FILTER (TONE): a first-order low pass, 475 Hz at 0, open at 127, on a driven tone at low GAIN */
        static const double FQ[4] = {100.0, 3000.0, 1000.0, 8000.0};
        static const int16_t GN[4] = {24, 24, 127, 127};
        double r[4], hi[2];
        uint32_t fi, tt;
        for (fi = 0; fi < 4; fi++) {
            host_tracks_init();
            memset(rat_st, 0, sizeof rat_st);
            trk[0].p[P_DIST] = GN[fi]; drv_set(0, 2, 127, 64);
            for (k = 0; k < 44100u / CTL; k++) {
                for (i = 0; i < CTL; i++)
                    blk[i] = (int32_t)((GN[fi] == 127 ? 60 : 300) * sin(2 * 3.14159265358979 * FQ[fi] * (k * CTL + i) / 44100.0));
                track_dist(&trk[0], blk, CTL);
                for (i = 0; i < CTL; i++)
                    full[k * CTL + i] = blk[i];
            }
            r[fi] = rms(full, 22050, 44100 - 100);
        }
        printf("fx: DIST, a quiet tone: GAIN 24 100 Hz %.0f, 3 kHz %.0f; GAIN 127 1 kHz %.0f, 8 kHz %.0f\n", r[0], r[1], r[2], r[3]);
        fxcheck("DIST: the gain stage's gain rises with frequency (GAIN 24: 3 kHz over 3x 100 Hz)", r[1] > 3 * r[0]);
        fxcheck("DIST: at full GAIN the LM308's bandwidth closes it (8 kHz below 1/4 of 1 kHz)", r[3] < r[2] / 4);
        for (tt = 0; tt < 2; tt++) {
            host_tracks_init();
            memset(rat_st, 0, sizeof rat_st);
            trk[0].p[P_DIST] = 24; drv_set(0, 2, tt ? 127 : 0, 64);
            for (k = 0; k < 44100u / CTL; k++) {
                for (i = 0; i < CTL; i++)
                    blk[i] = (int32_t)(20000 * sin(2 * 3.14159265358979 * 220.0 * (k * CTL + i) / 44100.0));
                track_dist(&trk[0], blk, CTL);
                for (i = 0; i < CTL; i++)
                    full[k * CTL + i] = blk[i];
            }
            hi[tt] = goertzel(full, 22050, 44100 - 100 - (44100 - 100 - 22050) % 200, 3300) / goertzel(full, 22050, 44100 - 100 - (44100 - 100 - 22050) % 200, 220);
        }
        printf("fx: DIST TONE 0 / 127 at GAIN 24: the 15th harmonic (3.3 kHz) re the fundamental %.4f / %.4f\n", hi[0], hi[1]);
        fxcheck("DIST TONE (FILTER): 127 far brighter than 0 (the 15th harmonic x4 or more)", hi[1] > 4 * hi[0]);
    }
    {   /* OUTPUT */
        double o[3];
        int32_t outv[3] = {32, 64, 127}, v;
        for (v = 0; v < 3; v++) {
            host_tracks_init();
            trk[0].p[P_DIST] = 64;
            drv_set(0, 1, 64, (int)outv[v]);
            for (k = 0; k < 44100u / CTL; k++) {
                for (i = 0; i < CTL; i++)
                    blk[i] = (int32_t)(20000 * sin(2 * 3.14159265358979 * 220.0 * (k * CTL + i) / 44100.0));
                track_dist(&trk[0], blk, CTL);
                for (i = 0; i < CTL; i++)
                    full[k * CTL + i] = blk[i];
            }
            o[v] = rms(full, 22050, 44100 - 100);
        }
        printf("fx: OUTPUT 32 / 64 / 127: rms %.0f %.0f %.0f\n", o[0], o[1], o[2]);
        fxcheck("OUTPUT: 32 is half of 64, 127 about twice", fabs(o[0] / o[1] - 0.5) < 0.04 && fabs(o[2] / o[1] - 1.98) < 0.1);
    }
    base = 0;
    {   /* the corners: loudest input, highest GAIN: bounded, no overflow */
        int32_t pk = 0;
        for (ty = 0; ty < 3; ty++) {
            host_tracks_init();
            trk[0].p[P_DIST] = 127;
            drv_set(0, (int)ty, 64, 127);
            for (k = 0; k < 44100u / CTL; k++) {
                for (i = 0; i < CTL; i++)
                    blk[i] = (k / 40u) % 2u ? 230000 : -230000;
                track_dist(&trk[0], blk, CTL);
                for (i = 0; i < CTL; i++)
                    pk = abs(blk[i]) > pk ? abs(blk[i]) : pk;
            }
        }
        fxcheck("DRIVE at GAIN 127 / OUTPUT 127 on the loudest square: bounded (below 2^17)", pk < (1 << 17));
    }
    {   /* (v0.9.5) each track its own DRIVE: track 1 DIST, track 2 SOFT on the same tone; then track 2 TUBE, OUTPUT 127: track 1
         * renders exactly as before; and a sound of before (format 4) takes the shared settings it played with */
        static int32_t a[2][44100];
        uint32_t pass, tr;
        double h3d, h3s;
        int same = 1;
        for (pass = 0; pass < 2; pass++) {
            host_tracks_init();
            memset(rat_st, 0, sizeof rat_st);
            drv_set(0, 2, 64, 64);
            drv_set(1, pass ? 1 : 0, 64, pass ? 127 : 64);
            for (tr = 0; tr < 2; tr++) {
                trk[tr].p[P_DIST] = 64;
                memset(&trk[tr].dist_hp, 0, 4 * sizeof(int32_t));
            }
            for (k = 0; k < 44100u / CTL; k++)
                for (tr = 0; tr < 2; tr++) {
                    for (i = 0; i < CTL; i++)
                        blk[i] = (int32_t)(20000 * sin(2 * 3.14159265358979 * 220.0 * (k * CTL + i) / 44100.0));
                    track_dist(&trk[tr], blk, CTL);
                    for (i = 0; i < CTL; i++) {
                        if (tr == 0 && pass && a[0][k * CTL + i] != blk[i])
                            same = 0;
                        if (!pass)
                            a[tr][k * CTL + i] = blk[i];
                    }
                }
        }
        h3d = goertzel(a[0], 22050, 44100 - 100, 660) / goertzel(a[0], 22050, 44100 - 100, 220);
        h3s = goertzel(a[1], 22050, 44100 - 100, 660) / goertzel(a[1], 22050, 44100 - 100, 220);
        printf("fx: per track: track 1 DIST 3rd %.3f, track 2 SOFT 3rd %.3f\n", h3d, h3s);
        fxcheck("DRIVE per track: track 1 DIST and track 2 SOFT at once, each its own (the 3rd harmonic apart)", fabs(h3d - h3s) > 0.03);
        fxcheck("  ... track 2's TYPE and OUTPUT changed: track 1 the same, sample for sample", same);
        /* (DUO's check of a format-4 sound taking the shared DRIVE settings: HERA's patches have the DRIVE bytes from their first format) */
    }
    (void)base;
}
/* GATED (fx.c rev_gate): a drum-like hit (a 20 ms noise burst) at SIZE s, amplitude amp: the 2 ms envelope (rms) of the left
 * output into env[0 .. 500) (0 .. 1 s); returns the time (ms) after which it stays under fr times its loudest */
static uint32_t gated_hit(int32_t s, int32_t amp, double *env, double fr)
{
    uint32_t i, j, cut = 0;
    double mx = 0;
    fx_reset();
    song.g[G_RTYPE] = 5;
    song.g[G_RSIZE] = (int16_t)s;
    clear_in();
    for (i = 0; i < 882u; i++)
        rin[i] = (int32_t)(noise(amp) * (1.0 - i / 882.0));
    run_fx(44100u);
    for (j = 0; j < 500u; j++) {
        env[j] = rms(outL, j * 88u, j * 88u + 88u);
        mx = env[j] > mx ? env[j] : mx;
    }
    for (j = 0; j < 500u; j++)
        if (env[j] > mx * fr)
            cut = 2u * j + 2u;
    return cut;
}
static double env_mean(const double *env, uint32_t a_ms, uint32_t b_ms)
{
    double t = 0;
    uint32_t j;
    for (j = a_ms / 2u; j < b_ms / 2u; j++)
        t += env[j];
    return t / (double)(b_ms / 2u - a_ms / 2u);
}
static void gated_cases(const char *dir)
{
    static double e0[500], e1[500], e2[500], eq[500];
    uint32_t c0 = gated_hit(0, 90000, e0, 0.01), c2 = gated_hit(127, 90000, e2, 0.01), cq, c30, c1 = gated_hit(64, 90000, e1, 0.01);
    double body = env_mean(e1, 60, 150), early = env_mean(e1, 20, 60), after = env_mean(e1, 400, 990);
    if (dir)
        wav(dir, "rev_GATED_hit", 44100u);
    c30 = gated_hit(64, 90000, eq, 0.0316);             /* (30 dB down: the quiet hit's measure) */
    cq = gated_hit(64, 90000 / 32, eq, 0.0316);         /* (30 dB quieter) */
    printf("fx: GATED: a hit's burst 40 dB down at %u ms (SIZE 0), %u ms (64), %u ms (127); at 64 the burst %.0f (20-60 ms) %.0f (60-150 ms), "
           "after the fade %.1f; 30 dB down at %u ms, a hit 30 dB quieter at %u ms\n", c0, c1, c2, early, body, after, c30, cq);
    fxcheck("GATED: a hit opens the plate, held, then faded: 40 dB down at SIZE 0 ~0.1 s, 64 ~0.27 s, 127 ~0.8 s",
            c0 >= 80u && c0 <= 130u && c1 >= 230u && c1 <= 330u && c2 >= 700u && c2 <= 900u);
    fxcheck("  ... a flat burst (60-150 ms within 6 dB of 20-60 ms), then silence (400 ms .. 1 s 60 dB under it)",
            body > early * 0.5 && body < early * 2.0 && after < body * 0.001);
    fxcheck("  ... a hit 30 dB quieter opens it the same (the key against its own peak: 30 dB down within 10 ms)", cq + 10u >= c30 && cq <= c30 + 10u);
}
/* (v0.9.5) GATED's KEY: a hit on the send (the reverb's input) with KEY TRACK 2: the gate opens only when track 2 sounds (its
 * block, as mix_part hands it over: gate_key_take); KEY ALL: the send opens it. The left output's energy over 0.4 s */
static double gated_key_run(int key, int keyhit)
{
    static int32_t w[CTL], c[CTL], d[CTL], r[CTL], kb[CTL];
    uint32_t t, i, n = 17640u - 17640u % CTL;
    double e = 0;
    fx_reset();
    song.g[G_RTYPE] = 5;
    song.g[G_RSIZE] = 64;
    song.g[G_SYNC] = (int16_t)key;
    clear_in();
    for (i = 0; i < 882u; i++)
        rin[i] = (int32_t)(noise(90000) * (1.0 - i / 882.0));
    for (t = 0; t < n; t += CTL) {
        for (i = 0; i < CTL; i++) {
            c[i] = d[i] = 0;
            r[i] = rin[t + i];
            w[i] = 0;
            kb[i] = keyhit && t + i < 882u ? (int32_t)noise(40000) : 0;
        }
        if (key && (keyhit || t < CTL))                  /* (silent: mix_part hands nothing over) */
            gate_key_take(kb, 4096, CTL);
        fx_buses(c, d, r, w, CTL);
        for (i = 0; i < CTL; i++)
            e += (double)w[i] * w[i];
    }
    song.g[G_SYNC] = 0;
    return sqrt(e / n);
}
static void gated_key_cases(void)
{
    double all = gated_key_run(0, 0), k_off = gated_key_run(2, 0), k_on = gated_key_run(2, 1);
    printf("fx: GATED KEY: ALL %.0f; TRACK 2 silent %.0f, TRACK 2 hit %.0f\n", all, k_off, k_on);
    fxcheck("GATED KEY ALL: the send opens the gate", all > 100);
    fxcheck("  ... KEY TRACK 2: the send alone does not (track 2 silent: under 1/100 of ALL's)", k_off < all / 100);
    fxcheck("  ... KEY TRACK 2: track 2's hit opens it (as loud as ALL's within 6 dB)", k_on > all / 2 && k_on < all * 2);
}
/* (v0.9.9) DUO's master EQ (fx.c master_eq): each band's response, a sine at a time through it, against the RBJ formulas
 * the firmware follows (here in doubles, from the same knob laws); bypassed when flat; steady at its extremes */
static double eqd_hz(uint32_t which, uint32_t v)
{
    return which == 0u ? 20.0 * pow(25.0, ((double)v - 1.0) / 126.0) : which == 2u ? 1000.0 * pow(20.0, v / 126.0) : 30.0 * pow(16000.0 / 30.0, v / 127.0);
}
static double eqd_db(int kind, double f0, double gdb, double q, double f)   /* 0 HP, 1 peak, 2 LP: |H(f)| dB */
{
    double w0 = 2 * M_PI * f0 / 44100.0, c = cos(w0), al = sin(w0) / (2 * q), A = pow(10, gdb / 40), b0, b1, b2, a0, a1, a2;
    double w = 2 * M_PI * f / 44100.0, nr, ni, dr, di;
    if (kind == 1) b0 = 1 + al * A, b1 = -2 * c, b2 = 1 - al * A, a0 = 1 + al / A, a1 = -2 * c, a2 = 1 - al / A;
    else if (kind == 0) b0 = (1 + c) / 2, b1 = -(1 + c), b2 = b0, a0 = 1 + al, a1 = -2 * c, a2 = 1 - al;
    else b0 = (1 - c) / 2, b1 = 1 - c, b2 = b0, a0 = 1 + al, a1 = -2 * c, a2 = 1 - al;
    nr = b0 + b1 * cos(w) + b2 * cos(2 * w), ni = -b1 * sin(w) - b2 * sin(2 * w);
    dr = a0 + a1 * cos(w) + a2 * cos(2 * w), di = -a1 * sin(w) - a2 * sin(2 * w);
    return 10 * log10((nr * nr + ni * ni) / (dr * dr + di * di));
}
static double eq_measure(double f)                         /* the EQ as set: a sine of f through it, its gain in dB */
{
    static int32_t l[CTL], r[CTL];
    double ei = 0, eo = 0;
    uint32_t b, i, nb = 44100u / CTL;
    memset(eq_st, 0, sizeof eq_st);
    for (b = 0; b < nb; b++) {
        for (i = 0; i < CTL; i++)
            l[i] = r[i] = (int32_t)(8000 * sin(2 * M_PI * f * (b * CTL + i) / 44100.0));
        if (b >= nb / 2u)
            for (i = 0; i < CTL; i++)
                ei += (double)l[i] * l[i];
        master_eq(l, r, CTL);
        if (b >= nb / 2u)
            for (i = 0; i < CTL; i++)
                eo += (double)l[i] * l[i];
    }
    return 10 * log10(eo / ei);
}
static void eq_set(const uint8_t *v)
{
    memcpy(duo_mix.eq, v, 8);
    duo_eq_update();
    memcpy(eq_was, eq_on[eq_pub], sizeof eq_was);        /* (as running: no fresh start mid-measure) */
}
static void eq_cases(void)
{
    static const double TONES[] = {40, 100, 300, 1000, 3000, 8000, 15000};
    struct { uint8_t v[8]; const char *what; } C[] = {
        {{64, 64, 64, 64, 127, 96, 64, 64}, "LOW CUT at 64"},
        {{0, 76, 110, 80, 127, 96, 64, 64}, "BAND 1 near 1 kHz, +11 dB, Q ~4.6"},
        {{0, 64, 64, 64, 127, 100, 10, 20}, "BAND 2 near 4 kHz, -13 dB, Q ~0.8"},
        {{0, 64, 64, 64, 80, 96, 64, 64}, "HIGH CUT at 80"},
        {{30, 40, 90, 127, 100, 110, 20, 0}, "all four at once"}};
    uint32_t c, k, worst_ok = 1;
    double worst = 0;
    for (c = 0; c < sizeof C / sizeof C[0]; c++) {
        const uint8_t *v = C[c].v;
        double err = 0;
        eq_set(v);
        for (k = 0; k < sizeof TONES / sizeof TONES[0]; k++) {
            double want = 0, got = eq_measure(TONES[k]);
            if (v[EQ_LC]) want += eqd_db(0, eqd_hz(0, v[EQ_LC]), 0, M_SQRT1_2, TONES[k]);
            if (v[EQ_1G] != 64) want += eqd_db(1, eqd_hz(1, v[EQ_1F]), (v[EQ_1G] - 64) * 15.0 / 63.0, 0.5 * pow(16, v[EQ_1Q] / 127.0), TONES[k]);
            if (v[EQ_2G] != 64) want += eqd_db(1, eqd_hz(1, v[EQ_2F]), (v[EQ_2G] - 64) * 15.0 / 63.0, 0.5 * pow(16, v[EQ_2Q] / 127.0), TONES[k]);
            if (v[EQ_HC] < 127) want += eqd_db(2, eqd_hz(2, v[EQ_HC]), 0, M_SQRT1_2, TONES[k]);
            if (want > -40 && fabs(got - want) > err)
                err = fabs(got - want);
        }
        printf("fx: EQ %-36s largest difference from the formula %.2f dB (7 tones, 40 Hz .. 15 kHz)\n", C[c].what, err);
        worst = err > worst ? err : worst;
        worst_ok &= err < 0.5;
    }
    fxcheck("EQ: each band and all four together as the RBJ formulas (within 0.5 dB, 40 Hz .. 15 kHz)", worst_ok);
    {
        static const uint8_t flat[8] = {0, 64, 64, 64, 127, 96, 64, 64};
        eq_set(flat);
        fxcheck("  ... flat (LOW CUT OFF, both bands 0 dB, HIGH CUT OFF): not run at all", !duo_eq_active());
    }
    {   /* the extremes: 20 Hz and 20 kHz cuts, the bands at 30 Hz and 16 kHz, Q 8, +-15 dB: a loud noise for 2 s, bounded */
        static const uint8_t ex[8] = {1, 0, 127, 127, 126, 127, 0, 127};
        static int32_t l[CTL], r[CTL];
        uint32_t b, i;
        int32_t pk = 0;
        eq_set(ex);
        memset(eq_st, 0, sizeof eq_st);
        for (b = 0; b < 2u * 44100u / CTL; b++) {
            for (i = 0; i < CTL; i++)
                l[i] = r[i] = (int32_t)noise(30000);
            master_eq(l, r, CTL);
            for (i = 0; i < CTL; i++)
                pk = abs(l[i]) > pk ? abs(l[i]) : pk;
        }
        for (b = 0; b < 44100u / CTL; b++) {             /* then silence: it dies away */
            memset(l, 0, sizeof l); memset(r, 0, sizeof r);
            master_eq(l, r, CTL);
        }
        printf("fx: EQ at its extremes: peak %d on noise of 30000, then %d after 1 s of silence\n", pk, abs(l[CTL - 1]));
        fxcheck("  ... at its extremes (20 Hz / 20 kHz cuts, bands at 30 Hz / 16 kHz, Q 8, +-15 dB): bounded, then silent (under 16: -66 dB)",
                pk < 400000 && abs(l[CTL - 1]) < 16);
    }
    {   /* the cost: all four bands, against HALL */
        static const uint8_t all4[8] = {30, 40, 90, 127, 100, 110, 20, 0};
        static int32_t l[CTL], r[CTL];
        uint32_t b, rep;
        double best = 1e9;
        eq_set(all4);
        for (rep = 0; rep < 5u; rep++) {
            clock_t t0 = clock();
            for (b = 0; b < 4u * 44100u / CTL; b++)
                master_eq(l, r, CTL);
            double dt = (double)(clock() - t0) / CLOCKS_PER_SEC / 4.0;
            best = dt < best ? dt : best;
        }
        printf("fx: EQ host cost, all four bands: %.2f %% of real time (HALL %.2f %%)\n", best * 100, rev_cost_hall * 100);
        fxcheck("  ... all four bands cost less than three times HALL (which runs at half the rate; host timing is noisy)", best < 3 * rev_cost_hall);
        static const uint8_t flat[8] = {0, 64, 64, 64, 127, 96, 64, 64};
        eq_set(flat);
    }
}
static void fx_cases(const char *dir)
{
    reverb_cases(dir);
    gated_cases(dir);
    gated_key_cases();
    delay_cases(dir);
    delay_extra();
    chorus_cases(dir);
    drive_cases();
    corner_cases();
    switch_cases();
    bypass_case();
    cost_case();
    eq_cases();                                         /* (after the cost: against HALL's) */
}
