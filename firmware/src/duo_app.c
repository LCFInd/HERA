/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * DUO: the whole user interface of the DUO firmware (FELUCCA_DUO_ONLY=1), first written for FMini-1 by Guilherme Ruppert
 * and reworked for DUO. Felucca's menu, layers, sequencer pages and the rest of its screens are not reachable: main.c
 * calls da_input / da_leds / da_draw instead of ui_input / ui_leds / ui_draw, and da_splash instead of draw_splash. The
 * sound engine, the FX, MIDI, USB and the storage are Felucca's.
 *
 * The screen is drawn as the Pro-One's panel: white printing on black, each page's controls in a section box named in its
 * top line, black knobs with a white line and their dial numbers 0..10 all round, upright paddle switches, the tabs
 * CTRL OSC MIX FILT F.ENV A.ENV MOD FX (OSC holds OSC A and OSC B), the filter's response and the envelopes' contours,
 * the patch number and name bottom left and the battery bottom right.
 *
 * Controls: KNOB 1..4 the page's four knobs. SELECT moves a highlight over every control of every page (the knobs, the
 * switches; past the last control of a page it goes on to the next); ALGORITHM changes the highlighted control (a
 * switch: right = on, left = off). PRESETS: the factory sounds D1..D10, then the saved ones. Buttons: LFO (CTRL, again
 * MOD), SCL (OSC A, OSC B, MIX), EDIT (FILT), ENV (F.ENV, again A.ENV), FX (the effects, again their pop-ups); OCT- /
 * OCT+ the keys' octave; SAVE, ARP, SEQ, REC, PLAY, GLO their own. The keys, MIDI and the MASTER pot play and sound as
 * in Felucca. Track 1 is the instrument; the other tracks are muted.
 * Included by felucca.c before main.c. */
#if FELUCCA_DUO_ONLY
#define DA_RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define DA_OR DA_RGB(0xFF, 0xFF, 0xFF)                    /* values, curves, the active tab: white */
#define DA_CR DA_RGB(0xEE, 0xEE, 0xEA)                    /* labels: the silkscreen white */
#define DA_MU DA_RGB(0x8C, 0x8C, 0x88)                    /* muted */
#define DA_RED DA_RGB(0xD6, 0x38, 0x2B)
#define DA_BOX DA_RGB(0x0F, 0x0F, 0x0F)
#define DA_LINE DA_RGB(0x3A, 0x3A, 0x38)
#define DA_RULE DA_RGB(0x4A, 0x4A, 0x48)
#define DA_PANEL DA_RGB(0x0C, 0x0C, 0x0C)                 /* the panel's black */
#define DA_DLG DA_RGB(0x16, 0x16, 0x16)                   /* a pop-up's inside */
/* HERA: the 106's panel: black, white printing, its buttons' caps cream, blue and orange, each with a red LED */
#define DA_JCREAM DA_RGB(0xE6, 0xDE, 0xC4)
#define DA_JBLUE DA_RGB(0x3C, 0x74, 0xB8)
#define DA_JORANGE DA_RGB(0xEC, 0x76, 0x22)
#define DA_LED_ON DA_RGB(0xFF, 0x30, 0x1C)
#define DA_LED_OFF DA_RGB(0x4A, 0x14, 0x10)
#define DA_SLOT DA_RGB(0x8C, 0x8C, 0x88)                  /* a fader's slot: grey, as the splash's */
#define DA_JRED DA_RGB(0xBC, 0x00, 0x00)                  /* the panel's red: the sections' name bars, the rules (the splash's) */
#define DA_JSKY DA_RGB(0x1C, 0x8C, 0xE2)                  /* .. and its blue: the cursor, the strip under the tabs */
#define DA_HI DA_RGB(0x2C, 0x2C, 0x2C)                    /* a pop-up's highlighted line */
#define DA_NP (PNL_FXPG + 1u)                             /* the pages: seven, a tab each */
/* the pages by what they are (HERA: the 106's sections, left to right) */
enum { DAK_CTRL, DAK_LFO, DAK_DCO, DAK_HPF, DAK_FILT, DAK_ENV, DAK_FX };
static uint32_t da_kind(uint32_t pg) { return pg < DA_NP ? pg : DAK_FX; }
static uint8_t da_dbase_t[NTRK];                        /* each track's factory sound last loaded: the one PRESETS goes on from, edited or not */
#define da_dbase da_dbase_t[song.sel & 3u]                /* (v0.9.0: one a track) */

static uint8_t da_page;                                  /* 0..6 */
static uint32_t da_sig_prev = 0xFFFFFFFFu;

/* ---------------------------------------------------------- colours --- */
static uint16_t da_mix(uint16_t a, uint16_t b, uint32_t t)   /* a + (b - a) * t / 256 per channel */
{
    uint32_t r = ((a >> 11) * (256u - t) + (b >> 11) * t) >> 8, g = (((a >> 5) & 63u) * (256u - t) + ((b >> 5) & 63u) * t) >> 8,
             bl = ((a & 31u) * (256u - t) + (b & 31u) * t) >> 8;
    return (uint16_t)(r << 11 | g << 5 | bl);
}
static uint16_t da_bg(int32_t y)                         /* the panel: a flat black */
{
    (void)y;
    return DA_PANEL;
}
/* DUO: the Pro-One's knob, a black cap of radius r (lit a little from the upper left) with its fine rim; the pointer apart */
static void da_dknob_body(int32_t cx, int32_t cy, int32_t r)
{
    int32_t x, y, rr = r * r + r;                                                    /* (+r: a rounder edge) */
    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++) {
            int32_t r2 = x * x + y * y, hx = x + r / 2, hy = y + r / 2;
            if (r2 > rr)
                continue;
            if (r2 > rr - 3 * r)
                cv_pset(cx + x, cy + y, DA_RGB(0x5C, 0x5C, 0x5A));                   /* the rim */
            else
                cv_pset(cx + x, cy + y, da_mix(DA_RGB(0x36, 0x36, 0x35), DA_RGB(0x10, 0x10, 0x10),
                                               (uint32_t)clamp((hx * hx + hy * hy) * 256 / (2 * r * r), 0, 255)));
        }
}
static void da_dpointer(int32_t cx, int32_t cy, int32_t r, int32_t ratio)   /* the cap's white line, 0..1000 over 270 degrees */
{
    int32_t a = (ratio < 0 ? 0 : ratio) * 270 / 1000 + 225, ai = a % 360 * 1024 / 360, sn = SINE[ai & 1023], cs = SINE[(ai + 256) & 1023];
    cv_line_t(cx + sn * (r / 4) / 32768, cy - cs * (r / 4) / 32768, cx + sn * (r - 2) / 32768, cy - cs * (r - 2) / 32768, DA_RGB(0xF4, 0xF4, 0xF0), 2);
}
static void da_knob_draw(int32_t cx, int32_t cy) { da_dknob_body(cx, cy, 16); }   /* an FX pop-up's knob */

/* ------------------------------------------------------------- text --- */
static int32_t da_cap_y(const aafont_t *f) { return f == &AF_L ? AF_L_CAP_Y : f == &AF_N ? AF_N_CAP_Y : f == &AF_X ? AF_X_CAP_Y : f == &AF_S ? AF_S_CAP_Y : AF_M_CAP_Y; }
static int32_t da_cap_h(const aafont_t *f) { return f == &AF_L ? AF_L_CAP_H : f == &AF_N ? AF_N_CAP_H : f == &AF_X ? AF_X_CAP_H : f == &AF_S ? AF_S_CAP_H : AF_M_CAP_H; }
/* text with its capitals starting at row ytop, centred on cx */
static void da_ctext(int32_t cx, int32_t ytop, const aafont_t *f, const char *s, uint16_t fg)
{
    cv_text_on(cx - text_w(f, s) / 2, ytop - da_cap_y(f), f, s, fg, da_bg(ytop));
}
static void da_ltext(int32_t x, int32_t ytop, const aafont_t *f, const char *s, uint16_t fg)
{
    cv_text_on(x, ytop - da_cap_y(f), f, s, fg, da_bg(ytop));
}
static void da_rtext(int32_t xr, int32_t ytop, const aafont_t *f, const char *s, uint16_t fg)
{
    cv_text_r(xr, ytop - da_cap_y(f), f, s, fg, da_bg(ytop));
}

/* a polyline of points (x, y in 1/100 of w, h; y up) in the box x, y, w, h */
static void da_poly(const int16_t *pt, uint32_t n, int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    uint32_t i;
    for (i = 0; i + 1u < n; i++)
        cv_line_t(x + pt[2 * i] * w / 100, y + h / 2 - pt[2 * i + 1] * h / 200, x + pt[2 * i + 2] * w / 100,
                  y + h / 2 - pt[2 * i + 3] * h / 200, c, 2);
}
static const int16_t DA_WAVE[3][12] = {                 /* TRI SAW SQR: x 0..100, y -100..100 */
    {0, 0, 25, 100, 75, -100, 100, 0, -1, -1, -1, -1},
    {0, 0, 50, 100, 50, -100, 100, 0, -1, -1, -1, -1},
    {0, -100, 0, 100, 50, 100, 50, -100, 100, -100, -1, -1}};
static const uint8_t DA_WAVE_N[3] = {4, 4, 5};
enum { FW_TRI, FW_SAW, FW_SQR };

/* ------------------------------------------------------------ scene --- */
static void da_num(char *s, int32_t ratio)               /* 0..1000 -> "0.0" .. "10.0" */
{
    ratio = clamp(ratio, 0, 1000);
    fmt_int(s, ratio / 100);
    s += str_len(s);
    *s++ = '.';
    *s++ = (char)('0' + ratio % 100 / 10);
    *s = 0;
}

/* a knob's number: its ratio as 0.0 .. 10.0, the Pro-One's dials */
static void da_val(char *s, int32_t ratio, const pnlf_t *f)
{
    (void)f;
    da_num(s, ratio);
}

/* DUO: a section as the Pro-One's panel draws it: a white line with rounded corners, its name in a gap of the top line */
#define DA_SILK DA_RGB(0xEE, 0xEE, 0xEA)
/* HERA: a section as the 106's panel prints it (and the splash): its name in white on a red bar over it, a white line down
 * each side, a red rule under it. x, y: the bar's top left; h: down to the rule */
static void da_jbar(int32_t x0, int32_t x1, int32_t y, const char *title)
{
    cv_rect(x0, y, x1 - x0, 12, DA_JRED);
    if (title && *title)
        cv_text_on((x0 + x1) / 2 - text_w(&AF_X, title) / 2, y + 6 - AF_X_CAP_Y - AF_X_CAP_H / 2, &AF_X, title, DA_OR, DA_JRED);
}
static void da_dbox(int32_t x, int32_t y, int32_t w, int32_t h, const char *title)
{
    da_jbar(x, x + w, y, title);
    cv_rect(x, y + 12, 1, h - 12, DA_SILK);
    cv_rect(x + w - 1, y + 12, 1, h - 12, DA_SILK);
    cv_rect(x, y + h, w, 2, DA_JRED);
}
static void da_dlabel(int32_t cx, int32_t ytop, const char *s, int hot)
{
    if (hot) {
        int32_t w = text_w(&AF_X, s);
        cv_rect(cx - w / 2 - 3, ytop - 2, w + 6, AF_X_CAP_H + 4, DA_SILK);
        cv_text_on(cx - w / 2, ytop - AF_X_CAP_Y, &AF_X, s, DA_PANEL, DA_SILK);
    } else
        da_ctext(cx, ytop, &AF_X, s, DA_SILK);
}

/* (v0.6.1, the mockup's spacing) the knob row: the knobs' centre and radius, their name, their value (the small grey type) */
#define DA_KY 57
#define DA_KR 12
#define DA_KL 81
#define DA_KV 92
/* a circle of radius r, 2 px, colour c (the cursor's ring) */
static void da_ring(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t k;
    for (k = 0; k < 96; k++) {
        int32_t ai = k * 1024 / 96, sn = SINE[ai & 1023], cs = SINE[(ai + 256) & 1023];
        cv_pset(cx + sn * r / 32768, cy - cs * r / 32768, c);
        cv_pset(cx + sn * (r + 1) / 32768, cy - cs * (r + 1) / 32768, c);
    }
}
/* DUO: a knob as on the Pro-One's panel (v0.6.0): its scale printed round it as ticks (0, 5 and 10 long, white; the others
 * short, grey), or a switch's positions by their names (the octave's 0 .. 3); the black cap of radius r and its white line;
 * the cursor a red ring round the cap. Its name and value, if ly / vy >= 0, centred under it (the name turned over under the
 * cursor, the value in the small grey type) */
static void da_dknob(uint32_t pg, uint32_t i, int32_t cx, int32_t cy, int32_t r, int hot, int32_t ly, int32_t vy)
{
    const char *lb, *un;
    char val[16];
    int32_t ratio, k, n;
    uint32_t ic;
    const pnlf_t *f = pnl_field(pg, i);
    pnl_card_at(pg, i, -1, &lb, val, &un, &ratio, &ic);
    n = f->kind == FK_NAME ? (int32_t)pnl_nmax(f) + 1 : 11;
    for (k = 0; k < n; k++) {
        int32_t ai = (-135 + 270 * k / (n - 1) + 360) % 360 * 1024 / 360, sn = SINE[ai & 1023], cs = SINE[(ai + 256) & 1023];
        if (f->kind == FK_NAME) {
            const char *t = pnl_nname(f, (uint32_t)k);
            int on = (uint32_t)k == pnl_byte(f->a);
            cv_text_on(cx + sn * (r + 10) / 32768 - text_w(&AF_X, t) / 2, cy - cs * (r + 10) / 32768 - AF_X_CAP_H / 2 - AF_X_CAP_Y,
                       &AF_X, t, on ? DA_SILK : DA_MU, da_bg(0));
        } else {
            int major = k % 5 == 0, r1 = r + (major ? 8 : 6);
            cv_line_t(cx + sn * (r + 4) / 32768, cy - cs * (r + 4) / 32768, cx + sn * r1 / 32768, cy - cs * r1 / 32768,
                      major ? DA_SILK : DA_MU, 1);
        }
    }
    if (hot)                                               /* the cursor: a red ring round the cap */
        da_ring(cx, cy, r + 2, DA_RED);
    da_dknob_body(cx, cy, r);
    da_dpointer(cx, cy, r, ratio);
    if (ly >= 0)
        da_dlabel(cx, ly, f->lb, hot);
    if (vy < 0)
        return;
    if (f->kind == FK_NAME) {
        str_cpy(val, pnl_nname(f, pnl_byte(f->a)), 16);
    } else if (f->kind == FK_BYTE && (f->a == HR_PWM || f->a == HR_TUNE)) {
        /* (the card's own text: %, cents) */
    } else {
        da_val(val, ratio, f);
    }
    da_ctext(cx, vy, &AF_X, val, DA_MU);
}
static void da_dknob_col(uint32_t pg, uint32_t i, int32_t cx, int hot) { da_dknob(pg, i, cx, DA_KY, DA_KR, hot, DA_KL, DA_KV); }

/* (v0.8.0) a modulation source's bus, as the Pro-One's source switch: a two-position slide, up DIRECT, down WHEEL, the
 * positions' letters beside it (D / W, the chosen one white); the cursor a red frame */
static void da_src_sw(uint32_t pg, uint32_t i, int32_t cx, int hot)
{
    const pnlf_t *f = pnl_field(pg, i);
    uint32_t pos = pnl_byte(f->a) ? 1u : 0u;
    int32_t y = 45;
    if (hot) {
        cv_frame(cx - 8, y - 3, 17, 30, DA_RED);
        cv_frame(cx - 7, y - 2, 15, 28, DA_RED);
    }
    cv_rect(cx - 5, y, 11, 24, DA_RGB(0x5C, 0x5C, 0x5A));                /* the slot */
    cv_rect(cx - 4, y + 1, 9, 22, DA_RGB(0x1A, 0x1A, 0x1A));
    cv_rect(cx - 4, y + 2 + (int32_t)pos * 12, 9, 8, DA_SILK);            /* the slider */
    da_ltext(cx + 9, y + 1, &AF_X, "D", pos ? DA_MU : DA_SILK);
    da_ltext(cx + 9, y + 14, &AF_X, "W", pos ? DA_SILK : DA_MU);
}
/* CTRL's VOICES: MONO | POLY | UNISON, the chosen third filled */
static void da_voices(int hot)
{
    static const char *const L[3] = {"MONO", "POLY", "UNISON"};
    uint32_t sel = pnl_voices(), k;
    int32_t x = 36, y = 150, ty = y + 1 + (13 - AF_X_CAP_H) / 2 - AF_X_CAP_Y;
    const uint16_t dk = DA_PANEL, ink = DA_PANEL, bg = DA_SILK;
    if (hot)
        cv_frame(x - 2, y - 2, 172, 19, bg);                 /* the cursor: a second border */
    cv_rect(x, y, 168, 15, bg);
    cv_rect(x + 1, y + 1, 166, 13, dk);
    cv_rect(x + 1 + (int32_t)sel * 56, y + 1, 54, 13, bg);
    for (k = 0; k < 3u; k++)
        cv_text_on(x + 28 + (int32_t)k * 56 - text_w(&AF_X, L[k]) / 2, ty, &AF_X, L[k], k == sel ? ink : DA_MU, k == sel ? bg : dk);
}

/* a time (ms x 4, eng_hera_tables.h HERA_ENVMS4) as text: 2.5ms, 48ms, 250ms, 1.0s, 8.0s, 52s (v0.8.1: whole seconds from 10) */
static void da_ms(char *b, uint32_t q)
{
    if (q < 40u)
        fmt_fix(b, (int32_t)((q * 10u + 2u) / 4u), 1);               /* under 10 ms: a tenth */
    else if (q < 4000u)
        fmt_int(b, (int32_t)((q + 2u) / 4u));
    else if (q < 39800u)
        fmt_fix(b, (int32_t)((q + 200u) / 400u), 1);                 /* seconds: a tenth */
    else
        fmt_int(b, (int32_t)((q + 2000u) / 4000u));                  /* from 10 s: whole seconds */
    str_cpy(b + str_len(b), q < 4000u ? "ms" : "s", 3);
}
/* (DUO v0.5.3) the ENV page's playhead: where the newest sounding voice is on the envelope the page draws: its level and stage
 * read back to a time on the drawn segment through the curves that draw it (HERA_ENVSA, HERA_ENVSD: Q12 of the way left). The
 * decay done, it rests in the SUSTAIN hold while the key is down. 0: no voice sounds. *x the line, *y the level (the dot) */
/* (v0.6.1) the graphs (FILT's response, the CONTOURs): their box's top and height, the curve's baseline and its height */
#define DA_GT 124
#define DA_GH 70
#define DA_GY0 (DA_GT + DA_GH - 4)
#define DA_GA (DA_GH - 10)
static int32_t da_env_frac(const int16_t *tab, int32_t lv, int down)   /* where tab (17 points) reaches lv: 0 .. 4096 */
{
    int32_t i;
    for (i = 1; i <= 16; i++) {
        int32_t a = tab[i - 1], b = tab[i];
        if (down ? lv >= b : lv <= b) {
            int32_t f = a != b ? (lv - a) * 256 / (b - a) : 256;
            return ((i - 1) * 256 + clamp(f, 0, 256)) * 4096 / (16 * 256);
        }
    }
    return 4096;
}
static int da_env_pos(uint32_t pg, int32_t *x, int32_t *y)
{
    const track_t *t = TSEL;
    uint32_t a = pnl_byte(HR_A) & 127u, d = pnl_byte(HR_D) & 127u, su = pnl_byte(HR_S) & 127u, r = pnl_byte(HR_R) & 127u, k, st,
             best = NVOICE;
    int32_t sv, L, s4 = (int32_t)su * 4096 / 127, xd, xs, xr, rem;
    (void)pg;
    for (k = 0; k < NVOICE; k++)                          /* the newest voice that sounds */
        if (t->v[k].active && (best == NVOICE || t->v[k].age > t->v[best].age))
            best = k;
    if (best == NVOICE)
        return 0;
    sv = t->v[best].s[4];                                 /* (eng_hera.c: the envelope) */
    st = DUO_STG(sv);
    L = clamp((int32_t)(DUO_LVL(sv) >> 11), 0, 4096);
    if (!st)
        return 0;
    xd = 19 + HERA_ENVW[0][a];
    xs = xd + HERA_ENVW[1][d];
    xr = xs + 30;
    if (st == 1u) {                                       /* ATTACK */
        *x = 19 + HERA_ENVW[0][a] * da_env_frac(HERA_ENVSA, L, 0) / 4096;
    } else if (st == 2u) {                                /* DECAY, then the SUSTAIN hold */
        rem = s4 < 4096 ? (L - s4) * 4096 / (4096 - s4) : 0;
        *x = rem > HERA_ENVSD[16] ? xd + HERA_ENVW[1][d] * da_env_frac(HERA_ENVSD, rem, 1) / 4096 : xs + 15;
    } else {                                              /* RELEASE */
        int32_t ref = s4 > 0 ? s4 : 4096;
        rem = L * 4096 / ref;
        *x = rem >= 4096 ? xr : rem <= HERA_ENVSD[16] ? xr + HERA_ENVW[1][r] : xr + HERA_ENVW[1][r] * da_env_frac(HERA_ENVSD, rem, 1) / 4096;
    }
    *y = DA_GY0 - DA_GA * L / 4096;
    return 1;
}

/* the ENV page's CONTOUR (HERA: the 106's one envelope, eng_hera.c hera_env): a straight attack, the decay toward SUSTAIN and
 * the release to 0 exponential (-60 dB at their ends), each as wide as its time on a log scale (HERA_ENVW); the playhead */
static void da_contour(uint32_t pg)
{
    uint32_t a = pnl_byte(HR_A) & 127u, d = pnl_byte(HR_D) & 127u, su = pnl_byte(HR_S) & 127u, r = pnl_byte(HR_R) & 127u;
    int32_t x0 = 19, y0 = DA_GY0, h = DA_GA, x = x0, px = x0, py = y0, i, w, lv, s4 = (int32_t)su * 4096 / 127;
    char b[48], v[12];
    for (i = 1; i <= 16; i++) {                             /* ATTACK: 0 -> the peak */
        w = HERA_ENVW[0][a];
        lv = HERA_ENVSA[i];
        cv_line_t(px, py, x + w * i / 16, y0 - h * lv / 4096, DA_OR, 2);
        px = x + w * i / 16;
        py = y0 - h * lv / 4096;
    }
    x += HERA_ENVW[0][a];
    for (i = 1; i <= 16; i++) {                             /* DECAY: the peak -> SUSTAIN */
        w = HERA_ENVW[1][d];
        lv = s4 + (int32_t)(((int64_t)(4096 - s4) * HERA_ENVSD[i]) >> 12);
        cv_line_t(px, py, x + w * i / 16, y0 - h * lv / 4096, DA_OR, 2);
        px = x + w * i / 16;
        py = y0 - h * lv / 4096;
    }
    x += HERA_ENVW[1][d];
    cv_line_t(px, py, x + 30, y0 - h * s4 / 4096, DA_OR, 2);   /* SUSTAIN: held while the key is down */
    px = x + 30;
    py = y0 - h * s4 / 4096;
    x += 30;
    for (i = 1; i <= 16; i++) {                             /* RELEASE: SUSTAIN -> 0 */
        w = HERA_ENVW[1][r];
        lv = (int32_t)(((int64_t)s4 * HERA_ENVSD[i]) >> 12);
        cv_line_t(px, py, x + w * i / 16, y0 - h * lv / 4096, DA_OR, 2);
        px = x + w * i / 16;
        py = y0 - h * lv / 4096;
    }
    for (i = 0; i < DA_GA; i += 3)                          /* the key let go: a dotted line */
        cv_pset(x0 + HERA_ENVW[0][a] + HERA_ENVW[1][d] + 30, y0 - i, DA_MU);
    {   /* the playhead: a red line across the graph where the envelope is, a dot at its level */
        int32_t hx, hy;
        if (da_env_pos(pg, &hx, &hy)) {
            cv_rect(hx, DA_GT + 2, 1, DA_GH - 4, DA_RED);
            cv_rect(hx - 1, hy - 1, 3, 3, DA_OR);
        }
    }
    /* the times: A 2.5ms  D 1.0s  S 50%  R 15.8s */
    str_cpy(b, "A ", 3);
    da_ms(b + 2, HERA_ENVMS4[0][a]);
    str_cpy(b + str_len(b), "  D ", 5);
    da_ms(v, HERA_ENVMS4[1][d]);
    str_cpy(b + str_len(b), v, 12);
    str_cpy(b + str_len(b), "  S ", 5);
    fmt_int(v, (int32_t)(su * 100u + 63u) / 127);
    str_cpy(b + str_len(b), v, 12);
    str_cpy(b + str_len(b), "%  R ", 6);
    da_ms(v, HERA_ENVMS4[1][r]);
    str_cpy(b + str_len(b), v, 12);
    da_ltext(18, 198, &AF_X, b, DA_MU);
}

/* (v0.5.4) a cutoff (MIDI x 16, HERA_CUT's) as text: "440 Hz", "1.2 kHz", "12 kHz" (pitch_inc: 440 Hz x 2^((p / 16 - 69) / 12);
 * above its table's top, an octave lower doubled) */
static void da_cut_text(char *b, int32_t fo)
{
    uint32_t mul = 1u, hz;
    while (fo > 1983) {
        fo -= 192;
        mul <<= 1;
    }
    hz = (uint32_t)(((uint64_t)pitch_inc((uint32_t)clamp(fo, 0, 1983)) * FS * mul + (1ull << 31)) >> 32);
    if (hz < 1000u) {
        fmt_int(b, (int32_t)hz);
        str_cpy(b + str_len(b), " Hz", 4);
    } else if (hz < 10000u) {
        fmt_fix(b, (int32_t)((hz + 50u) / 100u), 1);
        str_cpy(b + str_len(b), " kHz", 5);
    } else {
        fmt_int(b, (int32_t)((hz + 500u) / 1000u));
        str_cpy(b + str_len(b), " kHz", 5);
    }
}

static void da_graph(uint32_t pg)
{
    int32_t x, i;
    cv_rect(14, DA_GT, 212, DA_GH, DA_LINE);
    cv_rect(15, DA_GT + 1, 210, DA_GH - 2, DA_BOX);
    if (da_kind(pg) == DAK_FILT) {                          /* the IR3109's response (HERA_GRAPH), the cutoff moving across it */
        const int16_t (*gr)[73] = HERA_GRAPH;
        int32_t fo = HERA_CUT[pnl_byte(HR_FREQ) & 127u], e = (int32_t)(pnl_byte(HR_RES) & 127u), er, ef, px = 0, py = 0, xs;
        er = e >= 120 ? 15 : e >> 3;                        /* between two of the table's 17 resonance rows (0, 8 .. 120, 127) */
        ef = e >= 120 ? (e - 120) * 256 / 7 : (e & 7) * 32;
        xs = 17 + (fo - 24 * 16) * 206 / (112 * 16);        /* the cutoff: a dotted line (the screen: MIDI 24 .. 136) */
        for (i = 0; i < DA_GH - 4; i += 4)
            cv_pset(xs, DA_GT + 2 + i, DA_MU);
        {   /* (v0.5.4) the cutoff's frequency over its line, above the graph (the CUTOFF knob's: at the keyboard's C, no envelope) */
            char cb[16];
            int32_t w, tx;
            da_cut_text(cb, fo);
            w = text_w(&AF_X, cb);
            tx = clamp(xs - w / 2, 18, 174 - w);           /* (HERA: inside the graph's top, clear of ENV + / -) */
            da_ltext(tx, DA_GT + 4, &AF_X, cb, DA_OR);
        }
        for (i = 0; i <= 206; i += 2) {
            int32_t c = (((24 * 16 + i * (112 * 16) / 206) - fo) * 256 / 24) + 48 * 256, ix, fr, a, b, db, y;
            c = clamp(c, 0, 71 * 256);
            ix = c >> 8;
            fr = c & 255;
            a = gr[er][ix] + (((gr[er][ix + 1] - gr[er][ix]) * fr) >> 8);
            b = gr[er + 1][ix] + (((gr[er + 1][ix + 1] - gr[er + 1][ix]) * fr) >> 8);
            db = (a + (((b - a) * ef) >> 8)) / 8;
            y = DA_GY0 - (clamp(db, -50, 30) + 50) * DA_GA / 80;   /* -50 .. +30 dB over the graph's height */
            x = 17 + i;
            if (i)
                cv_line_t(px, py, x, y, DA_OR, 2);
            px = x;
            py = y;
        }
        da_ltext(18, 198, &AF_X, "IR3109  4-POLE LOW PASS", DA_MU);
    } else {                                                /* the envelope's contour (eng_hera.c hera_env) */
        da_contour(pg);
    }
}

/* the FX page's EDIT button under each effect: a white frame, a black inside, EDIT; the cursor a second frame */
static void da_edit_btn(int32_t cx, int hot)
{
    int32_t x = cx - 22, y = 132, ty = y + 1 + (19 - AF_X_CAP_H) / 2 - AF_X_CAP_Y;
    if (hot)
        cv_frame(x - 3, y - 3, 50, 25, DA_OR);
    cv_rect(x, y, 44, 21, DA_JBLUE);                      /* (HERA: the 106's blue cap) */
    cv_rect(x, y + 20, 44, 1, da_mix(DA_JBLUE, DA_PANEL, 110));
    cv_text_on(cx - text_w(&AF_X, "EDIT") / 2, ty, &AF_X, "EDIT", DA_OR, DA_JBLUE);
}

/* one knob of an FX pop-up: a scale of ticks, the black knob and its white line, the label above and the value below */
static void da_pop_knob(uint32_t pg, uint32_t i, int32_t cx, int32_t cy, int hot)
{
    const char *lb, *un;
    char val[16];
    int32_t ratio, k, a;
    uint32_t ic;
    const pnlf_t *f = pnl_field(pg, i);
    pnl_card_at(pg, i, -1, &lb, val, &un, &ratio, &ic);
    for (k = 0; k < 11; k++) {
        int32_t ai = (-135 + 270 * k / 10 + 360) % 360 * 1024 / 360, sn = SINE[ai & 1023], cs = SINE[(ai + 256) & 1023];
        cv_line_t(cx + sn * 22 / 32768, cy - cs * 22 / 32768, cx + sn * 25 / 32768, cy - cs * 25 / 32768, DA_CR, 1);
    }
    if (hot)
        for (k = 0; k < 64; k++)
            cv_pset(cx + SINE[k * 16 & 1023] * 21 / 32768, cy - SINE[(k * 16 + 256) & 1023] * 21 / 32768, DA_OR);
    da_knob_draw(cx, cy);
    da_dpointer(cx, cy, 16, ratio);
    (void)a;
    da_ctext(cx, cy - 42, &AF_X, f->lb, hot ? DA_OR : DA_CR);
    if (f->kind == FK_PAR || f->kind == FK_BYTE || (f->kind == FK_GLB && GP[f->a].fmt == F_PCT))
        da_val(val, ratio, f);
    da_ctext(cx, cy + 32, &AF_S, val, DA_OR);
    {
        char kn[4] = {'K', (char)('1' + i), 0, 0};
        da_ctext(cx, cy + 50, &AF_X, kn, DA_RGB(0x5C, 0x5C, 0x5A));
    }
}
/* ---------------------------------------------------- (v0.9.9) the master EQ and the MIXER (fx.c duo_mix) --- */
/* EQ: the fifth FX pop-up (FX on DRIVE's). Two rows of four knobs, as K1..K4 turn them: LOW CUT, BAND 1 FREQ GAIN Q; then
 * HIGH CUT, BAND 2 FREQ GAIN Q. SELECT changes the row. Over them, the whole EQ's response from 20 Hz to 20 kHz (+-18 dB),
 * worked out from the coefficients the ISR plays (fx.c eq_c: each band's |H| at 100 frequencies, CORDIC and an integer
 * log2) when they change. MIXER: HOME on CTRL (a second HOME). Four columns, tracks 1..4: LEVEL (a fader, its meter
 * beside it), PAN, MUTE, SOLO (fx.c: the sound itself, keys too; the TRACKS overlay's mute is the sequence's). K1..K4
 * set the row SELECT picks, for tracks 1..4 (MUTE, SOLO: right on, left off) */
static uint8_t da_eq, da_eq_row, da_mx, da_mx_row;
static uint8_t da_mx_m[NTRK];                             /* the meters, px (fall a pixel a frame) */
static int16_t da_eq_curve[100];                          /* the response, tenths of dB */
static uint8_t da_eq_cv[8] = {255, 255, 255, 255, 255, 255, 255, 255};
static int32_t da_log2f_q16(uint64_t x)                   /* log2(x), Q16, with the fraction (2nd order: ~0.01) */
{
    int32_t e = 0;
    uint64_t m;
    int64_t f;
    if (!x)
        return -(40 << 16);
    while (x >> e > 1u)
        e++;
    m = e > 30 ? x >> (e - 30) : x << (30 - e);           /* 1.xxx, Q30 */
    f = (int64_t)(m - (1ull << 30)) >> 14;                /* the fraction, Q16 */
    return (e << 16) + (int32_t)((f * (94548 - ((f * 28999) >> 16))) >> 16);   /* t (1.4427 - 0.4425 t) */
}
static void da_eq_resp(void)                              /* da_eq_curve from the coefficients in play */
{
    uint32_t u = eq_pub, x, k;
    if (!memcmp(da_eq_cv, eq_done, 8))
        return;
    memcpy(da_eq_cv, eq_done, 8);
    for (x = 0; x < 100u; x++) {
        int64_t f = eq_freq(20, 653137, (int32_t)x, 99);  /* 20 Hz .. 20 kHz (log2 1000 = 9.97, Q16) */
        int64_t w = eq_div(6746518852LL * f, 44100LL * 256);
        int32_t sn, cs, s2, c2, db = 0;
        eq_sincos(w, &sn, &cs);
        s2 = (int32_t)(((int64_t)sn * cs) >> 29);         /* sin 2w, cos 2w: Q30 */
        c2 = (int32_t)((((int64_t)cs * cs) >> 29) - (1LL << 30));
        for (k = 0; k < 4u; k++) {
            const eqc_t *q = &eq_c[u][k];
            int64_t nr, ni, dr, di, num, den;
            if (!eq_on[u][k])
                continue;
            nr = q->b0 + (((int64_t)q->b1 * cs) >> 30) + (((int64_t)q->b2 * c2) >> 30);
            ni = -(((int64_t)q->b1 * sn) >> 30) - (((int64_t)q->b2 * s2) >> 30);
            dr = (1LL << 28) + (((int64_t)q->a1 * cs) >> 30) + (((int64_t)q->a2 * c2) >> 30);
            di = -(((int64_t)q->a1 * sn) >> 30) - (((int64_t)q->a2 * s2) >> 30);
            nr >>= 4, ni >>= 4, dr >>= 4, di >>= 4;
            num = nr * nr + ni * ni;
            den = dr * dr + di * di;
            db += (int32_t)(((int64_t)(da_log2f_q16((uint64_t)num + 1u) - da_log2f_q16((uint64_t)den + 1u)) * 30103) >> 16) / 1000;   /* 10 log10: x 3.0103, tenths */
        }
        da_eq_curve[x] = (int16_t)clamp(db, -300, 300);
    }
}
static void da_hz_text(char *b, uint32_t which, uint32_t v)   /* "95Hz", "1.2k", "16k" */
{
    int32_t hz = (int32_t)(eq_hz_q8(which, v) >> 8);
    if (hz < 1000)
        fmt_int(b, hz), str_cpy(b + str_len(b), "Hz", 3);
    else if (hz < 10000)
        fmt_fix(b, (hz + 50) / 100, 1), str_cpy(b + str_len(b), "k", 2);
    else
        fmt_int(b, (hz + 500) / 1000), str_cpy(b + str_len(b), "k", 2);
}
static void da_eq_text(char *b, uint32_t i)               /* eq value i as shown */
{
    uint32_t v = duo_mix.eq[i];
    if (i == EQ_LC && !v)
        str_cpy(b, "OFF", 4);
    else if (i == EQ_HC && v >= 127u)
        str_cpy(b, "OFF", 4);
    else if (i == EQ_LC || i == EQ_HC || i == EQ_1F || i == EQ_2F)
        da_hz_text(b, i == EQ_LC ? 0u : i == EQ_HC ? 2u : 1u, v);
    else if (i == EQ_1G || i == EQ_2G) {                 /* "+4.7dB", "0.0dB", "-12.4dB" */
        int32_t d = eq_gain_db10(v), a = d < 0 ? -d : d;
        char *o = b;
        if (d)
            *o++ = d > 0 ? '+' : '-';
        fmt_int(o, a / 10);
        o += str_len(o);
        *o++ = '.', *o++ = (char)('0' + a % 10);
        str_cpy(o, "dB", 3);
    } else {
        b[0] = 'Q';
        fmt_fix(b + 1, (int32_t)(5u * 32768u / exp2_neg(v * 4u * 65536u / 127u)), 1);   /* Q 0.5 * 16^(v/127), tenths */
    }
}
static const char *const DA_EQ_LB[8] = {"LOW CUT", "FREQ 1", "GAIN 1", "WIDTH 1", "HIGH CUT", "FREQ 2", "GAIN 2", "WIDTH 2"};
/* (v0.9.10) the x of EQ value i's frequency on the graph (0..199, 20 Hz .. 20 kHz), -1 for a cut set to OFF */
static int32_t da_eq_dot_x(uint32_t i)
{
    uint32_t v = duo_mix.eq[i];
    int32_t l;
    if ((i == EQ_LC && !v) || (i == EQ_HC && v >= 127u))
        return -1;
    l = da_log2f_q16(eq_hz_q8(i == EQ_LC ? 0u : i == EQ_HC ? 2u : 1u, v)) - 807537;   /* log2 (f / 20 Hz): 20 x 256 = 2^12.32 */
    return clamp(l * 200 / 653137, 0, 199);                                            /* log2 1000, Q16 */
}
static void da_eq_dot(int32_t x, int32_t y, int32_t r, uint16_t c)   /* a round dot, r 2 (5 px) or 3 (7 px) */
{
    cv_rect(x - r + 1, y - r, 2 * r - 1, 1, c);
    cv_rect(x - r, y - r + 1, 2 * r + 1, 2 * r - 1, c);
    cv_rect(x - r + 1, y + r, 2 * r - 1, 1, c);
}
static void da_eq_dialog(void)
{
    uint32_t r, k, x;
    int32_t px = 0, py = 0;
    da_eq_resp();
    cv_rect(12, 42, 216, 164, DA_OR);
    cv_rect(14, 44, 212, 160, DA_DLG);
    cv_rect(14, 44, 212, 16, DA_JRED);
    cv_text_on(120 - text_w(&AF_S, "EQ (THE WHOLE MIX)") / 2, 46, &AF_S, "EQ (THE WHOLE MIX)", DA_OR, DA_JRED);
    cv_rect(20, 92, 200, 1, DA_RULE);                     /* 0 dB; the graph: 20 Hz .. 20 kHz, +-18 dB in 64 px */
    for (k = 0; k < 4u; k++)                              /* 100 Hz, 1 kHz, 10 kHz */
        if (k)
            cv_rect(20 + (int32_t)k * 200 / 3 - 1, 62, 1, 60, DA_LINE);
    for (x = 0; x < 100u; x++) {
        int32_t xx = 20 + (int32_t)x * 2, yy = 92 - da_eq_curve[x] * 30 / 180;
        if (x)
            cv_line(px, py, xx, yy, DA_OR);
        px = xx, py = yy;
    }
    for (k = 0; k < 4u; k++) {                            /* (v0.9.10) red dots where the frequencies are, on the curve */
        static const uint8_t FI[4] = {EQ_LC, EQ_1F, EQ_HC, EQ_2F};
        int32_t dx = da_eq_dot_x(FI[k]), c, f, db, yy;
        if (dx < 0)
            continue;
        c = dx >> 1, f = dx & 1;                          /* the curve has a point every 2 px */
        db = c < 99 ? (da_eq_curve[c] * (2 - f) + da_eq_curve[c + 1] * f) / 2 : da_eq_curve[99];
        yy = 92 - db * 30 / 180;
        if ((FI[k] >= EQ_HC) == (da_eq_row == 1u))        /* the row the knobs turn: ringed in white */
            da_eq_dot(20 + dx, yy, 3, DA_OR);
        da_eq_dot(20 + dx, yy, 2, DA_RED);
    }
    for (r = 0; r < 2u; r++)
        for (k = 0; k < 4u; k++) {
            char b[12];
            uint32_t i = r * 4u + k;
            int32_t xx = 20 + (int32_t)k * 50, yy = 128 + (int32_t)r * 28;
            int hot = r == da_eq_row;
            da_eq_text(b, i);
            da_ltext(xx, yy, &AF_X, DA_EQ_LB[i], hot ? DA_OR : DA_MU);
            da_ltext(xx, yy + 10, &AF_X, b, hot ? DA_CR : DA_MU);
        }
    cv_frame(16, 125 + (int32_t)da_eq_row * 28, 208, 26, DA_OR);
    da_ctext(120, 190, &AF_X, "K1-K4 THE ROW  SELECT=ROW  FX=CLOSE", DA_MU);
}
static void da_mx_dialog(void)
{
    static const char *const ROW[4] = {"LEVEL", "PAN", "MUTE", "SOLO"};
    uint32_t k;
    cv_rect(12, 42, 216, 164, DA_OR);
    cv_rect(14, 44, 212, 160, DA_DLG);
    cv_rect(14, 44, 212, 16, DA_JRED);
    cv_text_on(120 - text_w(&AF_S, "MIXER") / 2, 46, &AF_S, "MIXER", DA_OR, DA_JRED);
    for (k = 0; k < NTRK; k++) {
        const track_t *t = &trk[k];
        int32_t x = 22 + (int32_t)k * 50, lv = t->p[P_LEVEL] & 127, h = lv * 56 / 127, pan = clamp(t->p[P_PAN], -64, 63);
        char b[12], tn[3] = {'T', (char)('1' + k), 0};
        const char *unit = "";
        int silent = duo_mx_silent(k);
        da_ltext(x, 64, &AF_S, tn, k == (song.sel & 3u) ? DA_OR : DA_CR);
        cv_frame(x + 2, 80, 10, 58, DA_LINE);              /* the fader */
        cv_rect(x + 3, 137 - h, 8, h, silent ? DA_MU : (da_mx_row == 0u ? DA_OR : DA_CR));
        cv_frame(x + 16, 80, 6, 58, DA_LINE);              /* the meter */
        if (da_mx_m[k])
            cv_rect(x + 17, 137 - da_mx_m[k], 4, da_mx_m[k], da_mx_m[k] > 52 ? DA_RED : DA_CR);
        param_format(param_desc_of(ENGI_DUO, P_LEVEL), lv, b, &unit);
        str_cpy(b + str_len(b), unit, 4);
        da_ltext(x, 141, &AF_X, b, da_mx_row == 0u ? DA_CR : DA_MU);
        cv_rect(x, 156, 36, 1, DA_LINE);                   /* PAN: the dot on its line */
        cv_rect(x + 18 + pan * 18 / 64 - 1, 153, 3, 7, da_mx_row == 1u ? DA_OR : DA_CR);
        cv_rect(x + 17, 154, 1, 5, DA_LINE);
        if ((duo_mix.mute >> k) & 1u)
            cv_rect(x, 164, 15, 13, DA_RED);
        else
            cv_frame(x, 164, 15, 13, da_mx_row == 2u ? DA_OR : DA_MU);
        da_ctext(x + 7, 166, &AF_X, "M", (duo_mix.mute >> k) & 1u ? DA_DLG : DA_MU);
        if ((duo_mix.solo >> k) & 1u)
            cv_rect(x + 20, 164, 15, 13, DA_OR);
        else
            cv_frame(x + 20, 164, 15, 13, da_mx_row == 3u ? DA_OR : DA_MU);
        da_ctext(x + 27, 166, &AF_X, "S", (duo_mix.solo >> k) & 1u ? DA_DLG : DA_MU);
    }
    {
        char b[40];
        str_cpy(b, "K1-K4 ", 8);
        str_cpy(b + 6, ROW[da_mx_row & 3u], 8);
        str_cpy(b + str_len(b), "  SELECT  HOME=CLOSE", 24);
        da_ctext(120, 190, &AF_X, b, DA_MU);
    }
}
static void da_mx_meters(void)                            /* each frame the mixer is up: the parts' peaks, 48 dB in 56 px */
{
    uint32_t k;
    for (k = 0; k < NTRK; k++) {
        int32_t pk = trk[k].peak, px = 0;
        trk[k].peak = 0;
        if (pk > 0)
            px = clamp((da_log2f_q16((uint64_t)pk) - (7 << 16)) * 56 / (8 << 16), 0, 56);
        da_mx_m[k] = (uint8_t)(px > da_mx_m[k] - 1 ? px : da_mx_m[k] - 1 < 0 ? 0 : da_mx_m[k] - 1);
    }
}

/* the controls SELECT walks in the FX pop-up open: the four knobs, and REVERB's KEY while TYPE is GATED (v0.9.5) */
static uint32_t da_fx_n(void) { return pnl_fx == 1u && song.g[G_RTYPE] == 5 ? 5u : 4u; }
static void da_fx_dialog(void)
{
    uint32_t pg = PNL_FXPG + pnl_fx, i;
    const uint16_t bgd = DA_DLG;
    cv_rect(12, 42, 216, 164, DA_OR);
    cv_rect(14, 44, 212, 160, bgd);
    cv_rect(14, 44, 212, 20, DA_JRED);                     /* (HERA: its name on the panel's red bar) */
    cv_text_on(120 - text_w(&AF_S, pnl_pdef(pg)->name) / 2, 48, &AF_S, pnl_pdef(pg)->name, DA_OR, DA_JRED);
    for (i = 0; i < 4u; i++)
        da_pop_knob(pg, i, 39 + (int32_t)i * 54, 112, pnl_cur[pg] == i);
    if (da_fx_n() == 5u) {                              /* GATED: what opens the gate (fx.c rev_gate), SELECT then ALGO */
        int hot = pnl_cur[pg] == 4u;
        char b[24];
        str_cpy(b, "KEY  ", 8);
        str_cpy(b + 5, N_GKEY[clamp(song.g[G_SYNC], 0, 4)], 12);
        if (hot)
            cv_frame(64, 170, 112, 15, DA_OR);
        da_ctext(120, 173, &AF_X, b, hot ? DA_OR : DA_CR);
    }
    da_ctext(120, 190, &AF_X, pnl_fx == 2u ? "K1-K4  SCL=TAP  FX=NEXT" : "K1-K4  SELECT  ALGO  FX=NEXT", DA_MU);
}

/* ------------------------------------------------------- presets --- */
/* the list PRESETS walks: the 10 factory sounds, then the user presets (SAVE) in slot order */
static uint32_t da_nuser(void)
{
    uint32_t k, n = 0;
    for (k = 0; k < UP_SLOTS; k++)
        n += (uint32_t)(up_used(k) && up_engine(k) == ENGI_DUO);
    return n;
}
static uint32_t da_user_nth(uint32_t n)                   /* the slot of the n-th user preset */
{
    uint32_t k;
    for (k = 0; k < UP_SLOTS; k++)
        if (up_used(k) && up_engine(k) == ENGI_DUO && !n--)
            return k;
    return 0;
}
static uint32_t da_user_rank(uint32_t slot)
{
    uint32_t k, n = 0;
    for (k = 0; k < slot && k < UP_SLOTS; k++)
        n += (uint32_t)(up_used(k) && up_engine(k) == ENGI_DUO);
    return n;
}
static int da_on_user(void)
{
    const track_t *t = TSEL;
    return t->user && up_used((uint32_t)t->user - 1u) && up_engine((uint32_t)t->user - 1u) == ENGI_DUO;
}

/* SAVE: a small dialog. PRESETS picks the slot U01..U32, SELECT moves along the name and ALGORITHM changes the letter,
 * SAVE writes it, any page button cancels */
static uint8_t da_sv;                                     /* 1: the dialog is open; 2: PROJECTS (v0.9.8, da_pj_dialog) */
static uint8_t da_sv_slot, da_sv_pos;
static char da_sv_name[13];
static uint32_t da_msg_until;                             /* "SAVED U05" shown until fm1_ms passes this */
static char da_msg[16];
static const char DA_CH[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";

static void da_sv_fill(void)                              /* the slot's own name (overwrite) or the playing patch's */
{
    uint32_t k = da_sv_slot;
    memset(da_sv_name, 0, sizeof da_sv_name);             /* (no letters of a longer name left behind its end) */
    if (up_used(k) && up_engine(k) == ENGI_DUO)
        up_name(k, da_sv_name);
    else if (da_on_user())
        up_name((uint32_t)TSEL->user - 1u, da_sv_name);
    else
        str_cpy(da_sv_name, DUO_PRESETS[duo_fac(TSEL->p[P_E7]) >= 0 ? (uint32_t)duo_fac(TSEL->p[P_E7]) : da_dbase % DUO_NFACTORY].name, 13);
}
static void da_sv_open(void)
{
    uint32_t k;
    da_sv = 1;
    da_sv_pos = 0;
    if (da_on_user())
        da_sv_slot = (uint8_t)(TSEL->user - 1u);
    else {                                                /* the first free slot */
        for (k = 0; k < UP_SLOTS && up_used(k); k++)
            ;
        da_sv_slot = (uint8_t)(k < UP_SLOTS ? k : 0u);
    }
    da_sv_fill();
}
static void da_say(const char *a, uint32_t k)
{
    char l[4];
    up_slot_label(l, k);
    str_cpy(da_msg, a, 9);
    str_cpy(da_msg + str_len(da_msg), l, 4);
    da_msg_until = fm1_ms + 1500u;
}
static uint8_t da_last_user;
static void da_sv_do(void)
{
    uint32_t k = da_sv_slot, n = str_len(da_sv_name);
    int rc;
    while (n && da_sv_name[n - 1u] == ' ')                /* no trailing blanks */
        da_sv_name[--n] = 0;
    rc = up_store(k, da_sv_name);
    da_sv = 0;
    if (rc == 0 || rc == 3) {
        TSEL->user = (uint8_t)(k + 1u);
        da_last_user = (uint8_t)(k + 1u);
        da_say(rc == 3 ? "SAVED(RAM) " : "SAVED ", k);
    } else
        str_cpy(da_msg, "SAVE ERROR", 16), da_msg_until = fm1_ms + 1500u;
    ui.force = 1;
}
static int da_msg_on(void) { return da_msg_until && (int32_t)(fm1_ms - da_msg_until) < 0; }

static void da_dialog(void)
{
    uint32_t k = da_sv_slot, i;
    char l[4], hdr[20];
    int used = up_used(k) && up_engine(k) == ENGI_DUO;
    const uint16_t bgd = DA_DLG;
    cv_rect(16, 62, 208, 112, DA_OR);
    cv_rect(18, 64, 204, 108, bgd);
    up_slot_label(l, k);
    cv_rect(18, 64, 204, 18, DA_JRED);
    cv_text_on(120 - text_w(&AF_S, "SAVE PRESET") / 2, 66, &AF_S, "SAVE PRESET", DA_OR, DA_JRED);
    str_cpy(hdr, l, 4);
    da_ltext(28, 92, &AF_M, hdr, DA_OR);
    da_ltext(28 + text_w(&AF_M, hdr) + 8, 95, &AF_X, used ? "OVERWRITE" : "EMPTY", used ? DA_RED : DA_MU);
    for (i = 0; i < 12u; i++) {                           /* the name, letter by letter, the cursor underlined */
        char c[2] = {da_sv_name[i] ? da_sv_name[i] : ' ', 0};
        int32_t x = 28 + (int32_t)i * 14;
        cv_rect(x, 124, 13, 1, i == da_sv_pos ? DA_OR : DA_LINE);
        if (i == da_sv_pos)
            cv_rect(x, 125, 13, 1, DA_OR);
        if (c[0] != ' ')
            da_ctext(x + 6, 108, &AF_M, c, i == da_sv_pos ? DA_OR : DA_CR);
    }
    da_ctext(120, 140, &AF_X, "PRESETS SLOT   SELECT/ALGO NAME", DA_MU);
    da_ctext(120, 154, &AF_X, "SAVE = WRITE   EDIT = PROJECTS", DA_MU);
}

static void da_song_store(void);
static void da_song_restore(void);
/* (v0.9.8) PROJECTS: EDIT in the SAVE dialog. The four project slots of the flash (project.c: P1..P4): each the whole music,
 * the four tracks' sounds, every pattern and sequencer setting, the SONG and its sections, the mutes and solos, the effects.
 * PRESETS picks the slot, SELECT / ALGORITHM name it (as a sound's), SAVE writes the music as it is now into it (stopped:
 * the flash), EDIT, twice, loads it (the music now replaced: the second press confirms), a page button closes */
static uint8_t da_pj_slot, da_pj_arm;                     /* da_pj_arm: slot + 1 after a first EDIT */
static void da_pj_fill(void)
{
    char b[PROJ_NAME_LEN + 1u];
    memset(da_sv_name, 0, sizeof da_sv_name);             /* (no letters of a longer name left behind its end) */
    if (project_name(da_pj_slot, b) && b[0])
        str_cpy(da_sv_name, b, 13);
    else if (project_cur_name(b), b[0])
        str_cpy(da_sv_name, b, 13);
    else {
        str_cpy(da_sv_name, "SONG ", 13);
        da_sv_name[5] = (char)('1' + da_pj_slot);
        da_sv_name[6] = 0;
    }
    da_pj_arm = 0;
}
static void da_pj_open(void)
{
    uint32_t k;
    da_sv = 2;
    da_sv_pos = 0;
    if (proj_cur < 4u)
        da_pj_slot = proj_cur;
    else {                                                /* (none loaded or saved yet: the first empty slot) */
        for (k = 0; k < 4u && project_used(k); k++)
            ;
        da_pj_slot = (uint8_t)(k < 4u ? k : 0u);
    }
    da_pj_fill();
}
static void da_pj_say(const char *a)
{
    str_cpy(da_msg, a, 14);
    da_msg[str_len(da_msg) + 1u] = 0;
    da_msg[str_len(da_msg)] = (char)('1' + da_pj_slot);
    da_msg_until = fm1_ms + 1500u;
}
static void da_pj_save(void)
{
    uint32_t n = str_len(da_sv_name);
    if (transport_busy()) {                               /* (writing the flash stops the sound) */
        str_cpy(da_msg, "STOP TO SAVE", 16), da_msg_until = fm1_ms + 1500u;
        return;
    }
    while (n && da_sv_name[n - 1u] == ' ')
        da_sv_name[--n] = 0;
    da_song_store();                                      /* (the SONG's DUO bytes into the chain: kept with it) */
    da_sv = 0;
    if (project_save_as(da_pj_slot, da_sv_name))
        str_cpy(da_msg, "SAVE ERROR", 16), da_msg_until = fm1_ms + 1500u;
    else
#if FELUCCA_FLASH
        da_pj_say(flash_ok ? "SAVED P" : "SAVED(RAM) P");
#else
        da_pj_say("SAVED(RAM) P");
#endif
    ui.force = 1;
}
static void da_pj_load(void)
{
    uint32_t k;
    if (!project_used(da_pj_slot)) {
        str_cpy(da_msg, "EMPTY SLOT", 16), da_msg_until = fm1_ms + 1500u;
        return;
    }
    if (da_pj_arm != da_pj_slot + 1u) {                   /* the first EDIT: asks */
        da_pj_arm = (uint8_t)(da_pj_slot + 1u);
        return;
    }
    project_load(da_pj_slot);                             /* (it stops the music first) */
    da_song_restore();
    for (k = 0; k < NTRK; k++)
        trk[k].p[P_MUTE] = 0;                             /* (DUO mutes a track's sequence, not its sound) */
    da_sv = 0;
    da_pj_say("LOADED P");
    ui.force = 1;
}
static void da_pj_dialog(void)
{
    uint32_t k, i;
    char b[PROJ_NAME_LEN + 1u], l[4] = {'P', 0, 0, 0};
    const uint16_t bgd = DA_DLG;
    cv_rect(16, 40, 208, 164, DA_OR);
    cv_rect(18, 42, 204, 160, bgd);
    da_ctext(120, 48, &AF_S, "PROJECTS", DA_CR);
    for (k = 0; k < 4u; k++) {                            /* the four slots: their names, the one picked framed */
        int32_t y = 66 + (int32_t)k * 15;
        int used = project_name(k, b);
        l[1] = (char)('1' + k);
        if (k == da_pj_slot)
            cv_frame(24, y - 2, 192, 15, DA_OR);
        da_ltext(30, y, &AF_X, l, k == da_pj_slot ? DA_OR : DA_CR);
        da_ltext(50, y, &AF_X, used ? (b[0] ? b : "(NO NAME)") : "EMPTY", used ? DA_CR : DA_MU);
        if (k == proj_cur)
            da_ltext(190, y, &AF_X, "NOW", DA_MU);
    }
    for (i = 0; i < 12u; i++) {                           /* the name to save it as, the cursor underlined */
        char c[2] = {da_sv_name[i] ? da_sv_name[i] : ' ', 0};
        int32_t x = 28 + (int32_t)i * 14;
        cv_rect(x, 146, 13, 1, i == da_sv_pos ? DA_OR : DA_LINE);
        if (i == da_sv_pos)
            cv_rect(x, 147, 13, 1, DA_OR);
        if (c[0] != ' ')
            da_ctext(x + 6, 130, &AF_M, c, i == da_sv_pos ? DA_OR : DA_CR);
    }
    if (da_pj_arm == da_pj_slot + 1u)
        da_ctext(120, 156, &AF_X, "EDIT AGAIN = LOAD (REPLACES ALL)", DA_RED);
    else
        da_ctext(120, 156, &AF_X, project_used(da_pj_slot) ? "SAVE = OVERWRITE   EDIT = LOAD" : "SAVE = WRITE", project_used(da_pj_slot) ? DA_RED : DA_MU);
    da_ctext(120, 170, &AF_X, "PRESETS SLOT   SELECT/ALGO NAME", DA_MU);
    da_ctext(120, 184, &AF_X, "ANY PAGE = CLOSE", DA_MU);
}

/* CLOCK (the ARP pop-up), as the Pro-One's: LFO, track 1's LFO clocks the arpeggiator and the sequencer, one cycle a
 * 1/16 step (voice.c lfo_clk_on; TEMPO is then LFO RATE, shown as the tempo it makes); INT (v0.5.0), a fixed tempo of its
 * own, TEMPO in BPM (G_BPM, 40..240, kept with the music), the LFO free; MIDI, the MIDI clock from the inputs MIDI IN
 * takes (G_CLOCK: the arpeggiator and the sequencer run while it plays, at its tempo; TEMPO shows it). CLK OUT (v0.5.0):
 * with LFO or INT, MIDI clock out on USB at that tempo (seq.c clk_out_block). Settings of the instrument, kept with
 * GLO's (da_cfg_save) */
enum { DA_CLK_LFO, DA_CLK_MIDI, DA_CLK_INT };             /* (the stored values: 0 and 1 from v0.2.0, INT appended) */
static uint8_t da_clk;
static const char *const DA_CLK_LB[3] = {"LFO", "MIDI", "INT"};
static const uint8_t DA_CLK_ORD[3] = {DA_CLK_LFO, DA_CLK_INT, DA_CLK_MIDI};   /* as ALGORITHM turns them, left to right */
static void da_clk_apply(void)
{
    lfo_clk_on = (uint8_t)(da_clk == DA_CLK_LFO);
    song.g[G_CLOCK] = (int16_t)(da_clk == DA_CLK_MIDI ? 1 : 0);   /* (1: external; seq.c takes it from MIDI IN's inputs) */
}
static void da_clk_turn(int32_t s)
{
    uint32_t k = 0, j;
    for (j = 0; j < 3u; j++)
        if (DA_CLK_ORD[j] == da_clk)
            k = j;
    j = (uint32_t)clamp((int32_t)k + (s > 0 ? 1 : -1), 0, 2);
    if (j != k) {
        da_clk = DA_CLK_ORD[j];
        da_clk_apply();
    }
}
/* the tempo as TEMPO shows it: LFO, the LFO's frequency x 15 (a cycle a 1/16: four a beat) in BPM; INT, its BPM; MIDI,
 * the clock's measured tempo, "--" before one comes */
static void da_tempo_text(char *b)
{
    if (da_clk == DA_CLK_INT) {
        fmt_int(b, song.g[G_BPM]);
    } else if (da_clk == DA_CLK_MIDI) {
        if (midi_beat_samples)
            fmt_int(b, song.g[G_BPM]);
        else
            str_cpy(b, "--", 3);
    } else {
        uint32_t x10 = (LFO_HZ_X100[trk[0].p[P_LRATE] & 127] * 15u + 5u) / 10u;   /* BPM x 10 */
        if (x10 < 1000u)
            fmt_fix(b, (int32_t)x10, 1);
        else
            fmt_int(b, (int32_t)((x10 + 5u) / 10u));
    }
}
/* TEMPO turned (the ARP pop-up, the SEQ pop-up): LFO, the LFO's RATE (track 1's, as on the CTRL page); INT, the BPM a
 * detent; MIDI, nothing (the clock sets it) */
static void da_tempo_turn(int32_t s)
{
    track_t *t = &trk[0];
    if (da_clk == DA_CLK_MIDI)
        return;
    if (da_clk == DA_CLK_INT) {
        song.g[G_BPM] = (int16_t)param_turn(&GP[G_BPM], song.g[G_BPM], s);
        return;
    }
    t->p[P_LRATE] = (int16_t)param_turn(track_desc(t, P_LRATE), t->p[P_LRATE], s);
    motion_capture(t, P_LRATE, t->p[P_LRATE]);
    ml_knob(t, P_LRATE);
}
static uint8_t da_cfg_dirty;
static void da_cfg_save(void);

/* ARP: a pop-up like SAVE's. KNOB 1..4 are MODE, RATE, OCT, GATE; SELECT picks a line (the sixth is the tempo, the seventh
 * the CLOCK, the eighth CLK OUT) and ALGORITHM changes it; ARP again, HOME or a page button closes it. The arpeggio goes on
 * after closing */
static uint8_t da_ar;                                     /* 1: the pop-up is open */
static uint8_t da_ar_row;                                 /* 0 MODE, 1 RATE, 2 OCT, 3 GATE, 4 HOLD, 5 TEMPO, 6 CLOCK, 7 CLK OUT */
#define DA_AR_N 6u                                        /* the lines with a CC (GLO > MIDI CC) */
#define DA_AR_ROWS 8u                                     /* .. and CLOCK, CLK OUT */
static const uint8_t DA_AR_ID[5] = {P_AMODE, P_ARATE, P_AOCT, P_AGATE, P_AHOLD};
static const char *const DA_AR_LB[DA_AR_ROWS] = {"MODE", "RATE", "OCTAVES", "GATE", "HOLD", "TEMPO", "CLOCK", "CLK OUT"};

static void da_ar_turn(uint32_t row, int32_t s)
{
    track_t *t = TSEL;
    if (row < 5u) {
        const param_desc_t *d = track_desc(t, DA_AR_ID[row]);
        int16_t *vp = &t->p[DA_AR_ID[row]];
        *vp = (int16_t)param_turn(d, *vp, s);
        motion_capture(t, DA_AR_ID[row], *vp);
        ml_knob(t, DA_AR_ID[row]);
    } else if (row == 5u) {
        da_tempo_turn(s);
    } else if (row == 6u) {                               /* CLOCK: LFO, INT, MIDI from left to right */
        da_clk_turn(s);
        da_cfg_dirty = 1;
        da_cfg_save();
    } else if ((s > 0) != (clk_out_on != 0)) {            /* CLK OUT: right ON, left OFF */
        clk_out_on = (uint8_t)(s > 0);
        da_cfg_dirty = 1;
        da_cfg_save();
    }
}
/* a pop-up's frame: the white border, the title (the same size for every pop-up) on the panel's red bar (HERA) */
static void da_frame(const char *title)
{
    cv_rect(10, 24, 220, 186, DA_OR);
    cv_rect(12, 26, 216, 182, DA_DLG);
    cv_rect(12, 26, 216, 22, DA_JRED);
    cv_text_on(120 - text_w(&AF_M, title) / 2, 29, &AF_M, title, DA_OR, DA_JRED);
}
/* a line of a pop-up: the label on the left, the value on the right, the highlight under the chosen one */
static void da_line(int32_t y, const char *lb, const char *val, int hot)
{
    if (hot)
        cv_rect(16, y - 5, 208, 21, DA_HI);
    da_ltext(22, y, &AF_M, lb, hot ? DA_OR : DA_CR);
    da_rtext(218, y, &AF_M, val, hot ? DA_OR : DA_CR);
}
static void da_ar_dialog(void)
{
    const track_t *t = TSEL;
    uint32_t i;
    da_frame("ARPEGGIATOR");
    for (i = 0; i < DA_AR_ROWS; i++) {
        char val[16];
        const char *un;
        if (i < 5u)
            param_format(track_desc(t, DA_AR_ID[i]), t->p[DA_AR_ID[i]], val, &un);
        else if (i == 5u)
            da_tempo_text(val);
        else if (i == 6u)
            str_cpy(val, DA_CLK_LB[da_clk % 3u], 5);
        else
            str_cpy(val, da_clk == DA_CLK_MIDI ? "--" : clk_out_on ? "ON" : "OFF", 4);   /* (MIDI: none goes out) */
        da_line(52 + (int32_t)i * 18, DA_AR_LB[i], val, i == da_ar_row);
    }
    da_ctext(120, 196, &AF_S, "SELECT  ALGO  K1-K4  ARP=CLOSE", DA_MU);
}

/* the ARP button: a tap turns it on / off, held HOLD on / off; the pop-up shows the settings for a few seconds */
static uint8_t da_arp_down, da_arp_done, da_ar_last = 1;
static uint32_t da_arp_t0, da_ar_until;

/* ----------------------------------------------------------- SEQ --- */
/* SEQ: the sequencer pop-up, two pages (EDIT goes from one to the other).
 * STEPS: the pattern's 16 steps over note lanes, as a piano roll on its side (a semitone a row, the rows of the sharps
 * dark grey, a C labelled), the step's bar on its note's row; under it the marks of ACCENT (a triangle) and SLIDE (a
 * slant), a TIE joined to the step before, a RATCHET's bar in parts. SELECT moves the cursor; KNOB 1 NOTE, 2 TIME (NOTE,
 * TIE, REST), 3 ACCENT, 4 SLIDE (right on, left off); ALGORITHM the RATCHET (x1..x4). Stopped, a key writes its note into
 * the step under the cursor and the cursor moves on (step entry; the note sounds, an edit lets the step sound). REC
 * records what is played into the next steps from the first (a take: 16 notes end it, or REC again). While it plays the
 * keys transpose the sequence (SETUP > KEYS: TRANSPOSE; middle C as played = as written, so OCT- / OCT+ reach octaves
 * below and above; the box shows by how much; the lanes stay as written), else they play.
 * SETUP: LENGTH, GATE, SWING, TEMPO, KEYS (TRANSPOSE / PLAY), TRANSPOSE (LATCH: it stays; HOLD: while the key is
 * down), PATTERN (A..D: playing, the one asked for starts when this one ends). The steps are the selected track's
 * (v0.9.0; track 1's before), its pattern duo_pat[k] (song_chain.c: A steps 1..16 .. D 49..64) */
static uint8_t da_sq;                                     /* 0 closed, 1 STEPS, 2 SETUP */
static uint8_t da_sq_rec;                                 /* REC armed */
static uint8_t da_sq_cur;                                 /* the step the next note of a take goes into */
static uint8_t da_sq_fresh;                               /* armed, nothing played yet: the old take is still there */
static uint8_t da_sq_step;                                /* the cursor (0..15) */
static uint8_t da_su_row;                                 /* SETUP's line */
/* (v0.9.0) HOME held: the TRACKS overlay (da_tracks_draw). 1 down (a tap goes HOME as it is let go), 2 the overlay shown,
 * 3 a key used (no HOME on letting go). While HOME is down the keys are a layer (seq.c: none sounds): the four lowest
 * white keys (F G A B) select track 1..4, the next four (C D E F) mute its sequence on / off */
static uint8_t da_hm;
static uint32_t da_hm_t;
/* SONG (da_sq 3): the line (0 MODE, 1..count the sections, count + 1 the END line to add one) and the column a knob last
 * turned (0..3 the tracks, 4 the repeats) */
static uint8_t da_sg_row, da_sg_col;
#define DA_SU_N 7u
static const char *const DA_SU_LB[DA_SU_N] = {"LENGTH", "GATE", "SWING", "TEMPO", "KEYS", "TRANSPOSE", "PATTERN"};
static uint32_t da_sq_blink(void) { return da_sq_rec ? (fm1_ms >> 8) & 1u : 0u; }
static void da_song_dialog(void);
static void da_preset_label(char *num, char *name);
static uint32_t da_k(void) { return song.sel & 3u; }    /* the selected track (v0.9.0: HOME held + key) */
static step_t *da_pat(void) { return TSEL->step + DUO_PATLEN * (duo_pat[da_k()] & 3u); }   /* the pattern edited */
static uint32_t da_sq_len(void) { return (uint32_t)clamp(TSEL->p[P_SLEN], 1, 16); }
static char da_pat_ch(uint32_t p) { return p < 4u ? (char)('A' + p) : '-'; }

/* the note a step plays (a TIE: the note it holds over, from the steps before); -1 none */
static int32_t da_step_pitch(const step_t *p, uint32_t i)
{
    uint32_t k;
    for (k = 0; k < 16u; k++) {
        const step_t *s = &p[(i + 16u - k) % 16u];
        if (s->time == ST_REST || (s->time == ST_NOTE && !s->n))
            return -1;
        if (s->time == ST_NOTE)
            return s->note[0];
    }
    return -1;
}
/* an empty step made a NOTE: the note of the nearest step before it, else C3 */
static void da_step_fill(step_t *p, uint32_t i)
{
    step_t *s = &p[i];
    int32_t x = -1;
    uint32_t k;
    if (s->n) {
        s->time = ST_NOTE;
        return;
    }
    for (k = 1; k < 16u && x < 0; k++)
        if (p[(i + 16u - k) % 16u].n)
            x = p[(i + 16u - k) % 16u].note[0];
    s->note[0] = (uint8_t)(x < 0 ? 48 : x);
    s->n = 1;
    s->time = ST_NOTE;
    s->vel = 100;
}
/* the step under the cursor sounds once (stopped: seq.c seq_audition) */
static void da_step_hear(void)
{
    if (!song.playing)
        aud_req = (uint16_t)((DUO_PATLEN * (duo_pat[da_k()] & 3u) + da_sq_step) << 8 | (da_k() + 1u));
}

/* a key (seq.c input_on, the ISR): REC's take, or step entry (stopped, STEPS open) */
static void da_seq_note(track_t *t, uint32_t note)
{
    step_t *s, *p = da_pat();
    uint32_t i;
    if (t != TSEL || note > 127u)
        return;
    if (!da_sq_rec) {
        if (da_sq == 1u && !song.playing) {               /* step entry: the note into the step, the cursor on */
            s = &p[da_sq_step];
            s->note[0] = (uint8_t)note;
            s->n = 1;
            s->time = ST_NOTE;
            s->vel = s->vel ? s->vel : 100u;
            if (da_sq_step >= da_sq_len())
                t->p[P_SLEN] = (int16_t)(da_sq_step + 1u);
            da_sq_step = (uint8_t)((da_sq_step + 1u) % 16u);
        }
        return;
    }
    if (da_sq_fresh) {                                    /* the first note of a take: the old pattern goes */
        for (i = 0; i < DUO_PATLEN; i++)
            memset(&p[i], 0, sizeof p[i]);
        da_sq_fresh = 0;
        da_sq_cur = 0;
    }
    if (da_sq_cur >= 16u)
        return;
    s = &p[da_sq_cur];
    memset(s, 0, sizeof *s);
    s->note[0] = (uint8_t)note;
    s->n = 1;
    s->time = ST_NOTE;
    s->vel = 100;
    da_sq_cur++;
    t->p[P_SLEN] = da_sq_cur;
    if (da_sq_cur >= 16u)
        da_sq_rec = 0;                                    /* 16 notes: the take is done */
}

/* the step under the cursor: KNOB k (0 NOTE, 1 TIME, 2 ACCENT, 3 SLIDE) or ALGORITHM (k 4: RATCHET) turned by s */
static void da_step_turn(uint32_t k, int32_t s)
{
    step_t *p = da_pat(), *st = &p[da_sq_step];
    switch (k) {
    case 0:                                               /* NOTE: an empty step or a rest takes the note before first */
        if (!st->n || st->time == ST_REST)
            da_step_fill(p, da_sq_step);
        else
            st->note[0] = (uint8_t)clamp((int32_t)st->note[0] + s, 0, 127);
        break;
    case 1: {                                             /* TIME: NOTE, TIE, REST (no wrap) */
        static const uint8_t ORD[3] = {ST_NOTE, ST_TIE, ST_REST};
        int32_t at = st->time == ST_TIE ? 1 : (st->time == ST_REST || !st->n) ? 2 : 0;
        at = clamp(at + s, 0, 2);
        if (ORD[at] == ST_NOTE)
            da_step_fill(p, da_sq_step);
        st->time = ORD[at];
        break;
    }
    case 2:
    case 3: {                                             /* ACCENT, SLIDE: right on, left off */
        uint8_t f = k == 2u ? SF_ACCENT : SF_SLIDE;
        st->flags = (uint8_t)(s > 0 ? st->flags | f : st->flags & ~f);
        break;
    }
    default:                                              /* RATCHET x1..x4 */
        step_set_ratchet(st, (uint32_t)clamp((int32_t)step_ratchet(st) + s, 1, 4));
        break;
    }
    if (k != 3u)
        da_step_hear();
}

static void da_note_name(char *b, uint32_t note)
{
    static const char NM[12][3] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    uint32_t n = note % 12u;
    uint32_t k = 0;
    b[k++] = NM[n][0];
    if (NM[n][1])
        b[k++] = NM[n][1];
    b[k++] = (char)('0' + (int32_t)(note / 12u) - 1);     /* C4 = 60 */
    b[k] = 0;
}

/* SETUP's line r turned by s (KEYS and TRANSPOSE are settings: kept with GLO's) */
static void da_su_turn(uint32_t r, int32_t s)
{
    track_t *t = TSEL;
    static const uint8_t PID[3] = {P_SLEN, P_SGATE, P_SSWING};
    if (r < 3u) {
        int16_t *vp = &t->p[PID[r]];
        *vp = (int16_t)param_turn(track_desc(t, PID[r]), *vp, s);
        if (r == 0u)
            *vp = (int16_t)clamp(*vp, 1, 16);             /* (a pattern is 16 steps) */
    } else if (r == 3u) {
        da_tempo_turn(s);
    } else if (r == 4u || r == 5u) {
        volatile uint8_t *f = r == 4u ? &duo_trn_keys : &duo_trn_latch;   /* right: TRANSPOSE / LATCH */
        if ((s > 0) != (*f != 0)) {
            *f = (uint8_t)(s > 0);
            da_cfg_dirty = 1;
            da_cfg_save();
        }
    } else {
        duo_pat[da_k()] = (uint8_t)clamp((int32_t)duo_pat[da_k()] + s, 0, 3);   /* PATTERN: A..D */
        da_sq_step = 0;
    }
}
static void da_su_value(uint32_t r, char *val)
{
    const track_t *t = TSEL;
    const char *un;
    static const uint8_t PID[3] = {P_SLEN, P_SGATE, P_SSWING};
    if (r < 3u)
        param_format(track_desc(t, PID[r]), t->p[PID[r]], val, &un);
    else if (r == 3u)
        da_tempo_text(val);
    else if (r == 4u)
        str_cpy(val, duo_trn_keys ? "TRANSPOSE" : "PLAY", 10);
    else if (r == 5u)
        str_cpy(val, duo_trn_latch ? "LATCH" : "HOLD", 6);
    else if (song.playing && !duo_song_live() && duo_pat_play[da_k()] != duo_pat[da_k()]) {   /* the next waits for this one's end */
        val[0] = da_pat_ch(duo_pat_play[da_k()]);
        str_cpy(val + 1, " > ", 4);
        val[4] = da_pat_ch(duo_pat[da_k()]);
        val[5] = 0;
    } else {
        val[0] = da_pat_ch(duo_pat[da_k()]);
        val[1] = 0;
    }
}

/* the note lanes: x0 the first step's left edge, y0 the top row; DA_ROWS semitones from lo up, DA_CW pixels a step */
#define DA_ROWS 18
#define DA_RH 4
#define DA_CW 12
static int32_t da_roll_lo(const step_t *p)
{
    int32_t lo = 999, hi = -1, c, i;
    for (i = 0; i < 16; i++)
        if (p[i].time == ST_NOTE && p[i].n) {
            lo = p[i].note[0] < lo ? p[i].note[0] : lo;
            hi = p[i].note[0] > hi ? p[i].note[0] : hi;
        }
    if (hi < 0)
        return 48;                                        /* nothing yet: C3 up */
    c = lo - lo % 12;                                     /* from the C at or under the lowest */
    if (hi - c < DA_ROWS)
        return c;
    c = da_step_pitch(p, da_sq_step);                     /* too wide: around the cursor's note */
    c = c < 0 ? lo : c;
    return clamp(c - DA_ROWS / 2, 0, 128 - DA_ROWS);
}
static void da_roll(int32_t x0, int32_t y0)
{
    const step_t *p = da_pat();
    uint32_t len = da_sq_len(), now = song.playing && duo_pat_play[da_k()] == duo_pat[da_k()] ? TSEL->seq_idx % len : 99u;
    int32_t lo = da_roll_lo(p), r, i, h = DA_ROWS * DA_RH;
    for (r = 0; r < DA_ROWS; r++) {                       /* the rows, the highest at the top */
        int32_t semi = lo + DA_ROWS - 1 - r, y = y0 + r * DA_RH, pc = semi % 12;
        int sharp = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        cv_rect(x0, y, 16 * DA_CW, DA_RH, sharp ? DA_RGB(0x2A, 0x2A, 0x2A) : DA_RGB(0, 0, 0));
        if (!pc) {
            char b[6];
            da_note_name(b, (uint32_t)semi);
            da_rtext(x0 - 2, y - 4, &AF_X, b, DA_MU);
            cv_rect(x0, y + DA_RH - 1, 16 * DA_CW, 1, DA_LINE);   /* a line under each C */
        }
    }
    for (i = 1; i < 4; i++)
        cv_rect(x0 + i * 4 * DA_CW, y0, 1, h, DA_RULE);  /* the beats */
    if (len < 16u)                                        /* past LENGTH: dimmed */
        for (i = (int32_t)len; i < 16; i++)
            cv_rect(x0 + i * DA_CW + 1, y0, DA_CW - 1, h, DA_RGB(0x12, 0x12, 0x12));
    for (i = 0; i < 16; i++) {
        const step_t *s = &p[i];
        int32_t x = x0 + i * DA_CW, pitch = da_step_pitch(p, (uint32_t)i), row, y, hits = (int32_t)step_ratchet(s), k, w;
        int hot = i == (int32_t)da_sq_step || (s->flags & SF_ACCENT) || i == (int32_t)now;
        uint16_t c = hot ? DA_OR : DA_RGB(0xAF, 0xAF, 0xAA);
        if (i >= (int32_t)len)
            c = DA_RGB(0x5A, 0x5A, 0x58);
        if (pitch >= 0) {
            row = DA_ROWS - 1 - (pitch - lo);
            row = clamp(row, -1, DA_ROWS);                /* off the lanes: a sliver at the edge */
            y = y0 + row * DA_RH;
            if (row < 0 || row >= DA_ROWS)
                cv_rect(x + 2, row < 0 ? y0 : y0 + h - 1, DA_CW - 4, 1, c);
            else if (s->time == ST_TIE)                   /* TIE: the bar goes on from the step before */
                cv_rect(x - 2, y + 1, DA_CW, DA_RH - 2, c);
            else {
                w = (DA_CW - 3 - (hits - 1)) / hits;      /* RATCHET: the bar in parts */
                for (k = 0; k < hits; k++)
                    cv_rect(x + 2 + k * (w + 1), y, w, DA_RH - 1, c);
            }
        }
        if (i == (int32_t)da_sq_step)                     /* the cursor: the step's column outlined */
            cv_frame(x, y0 - 1, DA_CW + 1, h + 2, DA_OR);
        if (s->n && s->time == ST_NOTE && (s->flags & SF_ACCENT)) {   /* ACCENT: a triangle */
            int32_t cx = x + DA_CW / 2, ty = y0 + h + 3;
            for (k = 0; k < 4; k++)
                cv_rect(cx - k, ty + k, 2 * k + 1, 1, DA_CR);
        }
        if (s->n && (s->flags & SF_SLIDE))                /* SLIDE: a slant */
            cv_line(x + 3, y0 + h + 13, x + DA_CW - 3, y0 + h + 9, DA_CR);
        if (i == (int32_t)now)
            cv_rect(x + 1, y0 + h + 16, DA_CW - 1, 3, DA_RED);   /* the step playing */
        if (da_sq_rec && i == (int32_t)da_sq_cur && da_sq_blink())
            cv_rect(x + 1, y0 + h + 16, DA_CW - 1, 3, DA_RED);   /* REC: where the next note goes */
    }
}

static void da_seq_dialog(void)
{
    const step_t *st = &da_pat()[da_sq_step];
    char b[24], v[12];
    uint32_t i;
    if (da_sq == 3u) {                                    /* SONG (v0.9.0) */
        da_song_dialog();
        return;
    }
    if (da_sq == 2u) {                                    /* SETUP */
        str_cpy(b, "SEQUENCER SETUP  T1 A", 22);
        b[18] = (char)('1' + da_k());
        b[20] = da_pat_ch(duo_pat[da_k()]);
        da_frame(b);
        for (i = 0; i < DA_SU_N; i++) {
            da_su_value(i, v);
            da_line(56 + (int32_t)i * 20, DA_SU_LB[i], v, i == da_su_row);
        }
        da_ctext(120, 196, &AF_X, "SELECT  ALGO  EDIT=SONG  SEQ=CLOSE", DA_MU);
        return;
    }
    str_cpy(b, "SEQUENCER  T1 A", 16);
    b[12] = (char)('1' + da_k());
    b[14] = da_pat_ch(duo_pat[da_k()]);
    da_frame(b);
    da_roll(32, 56);
    /* the step: its number, note, time and marks */
    str_cpy(b, "STEP ", 6);
    fmt_int(b + 5, (int32_t)da_sq_step + 1);
    da_ltext(16, 150, &AF_S, b, DA_CR);
    b[0] = 0;
    if (st->time == ST_REST || !st->n)
        str_cpy(b, "REST", 5);
    else {
        int32_t pt = da_step_pitch(da_pat(), da_sq_step);
        if (pt >= 0)
            da_note_name(b, (uint32_t)pt);
        str_cpy(b + str_len(b), st->time == ST_TIE ? " TIE" : "", 5);
        if (st->flags & SF_ACCENT)
            str_cpy(b + str_len(b), " ACC", 5);
        if (st->flags & SF_SLIDE)
            str_cpy(b + str_len(b), " SLD", 5);
        if (step_ratchet(st) > 1u) {
            str_cpy(b + str_len(b), " x", 3);
            fmt_int(b + str_len(b), (int32_t)step_ratchet(st));
        }
    }
    da_rtext(224, 150, &AF_S, b, DA_OR);
    if (song.playing && duo_trn_keys) {                   /* playing: the keys transpose, the box says by how much */
        cv_frame(16, 168, 66, 26, DA_CR);
        da_ctext(49, 170, &AF_X, "TRANSPOSE", DA_MU);
        b[0] = duo_trn[da_k()] > 0 ? '+' : 0;
        fmt_int(b + (duo_trn[da_k()] > 0), duo_trn[da_k()]);
        da_ctext(49, 180, &AF_S, b, DA_OR);
        cv_rect(92, 171, 7, 7, DA_RED);                   /* a red lamp: text is drawn in the palette's greys */
        da_ltext(104, 168, &AF_S, da_sq_rec ? "REC" : "PLAY", DA_OR);
        da_su_value(6, v);
        str_cpy(b, "PATTERN ", 9);
        str_cpy(b + 8, v, 6);
        da_ltext(92, 182, &AF_X, b, DA_CR);
        str_cpy(b, DA_CLK_LB[da_clk % 3u], 5);
        str_cpy(b + str_len(b), " ", 2);
        da_tempo_text(b + str_len(b));
        da_rtext(224, 182, &AF_X, b, DA_MU);
        da_ctext(120, 196, &AF_X, "KEYS=TRANSPOSE  EDIT=SETUP  PLAY=STOP", DA_MU);
        return;
    }
    {   /* the four knobs and what they hold */
        static const char *const LB[4] = {"NOTE", "TIME", "ACCENT", "SLIDE"};
        for (i = 0; i < 4u; i++) {
            int32_t cx = 43 + (int32_t)i * 52;
            da_ctext(cx, 166, &AF_X, LB[i], DA_MU);
            if (i == 0u) {
                int32_t pt = st->time == ST_REST || !st->n ? -1 : da_step_pitch(da_pat(), da_sq_step);
                if (pt >= 0)
                    da_note_name(v, (uint32_t)pt);
                else
                    str_cpy(v, "-", 2);
            } else if (i == 1u)
                str_cpy(v, st->time == ST_TIE ? "TIE" : st->time == ST_REST || !st->n ? "REST" : "NOTE", 5);
            else
                str_cpy(v, (st->flags & (i == 2u ? SF_ACCENT : SF_SLIDE)) ? "ON" : "OFF", 4);
            da_ctext(cx, 177, &AF_S, v, DA_OR);
        }
    }
    da_ctext(120, 196, &AF_X, da_sq_rec ? "REC: PLAY NOTES  REC=END  SEQ=CLOSE" : "KEY=NOTE  ALGO=RATCH  EDIT=SETUP", DA_MU);
}

/* ---------------------------------------------------------- SONG --- */
/* (v0.9.0) the session's song settings, kept in the chain record's reserved bytes (song_chain.c: saved with the session
 * and its autosave, which follows chain_config): rsv[0] bit 0 SONG ON, bit 7 set when the bytes are DUO's; rsv[1] the
 * mutes (bits 0..3) and the solos (4..7, v0.9.1; 0 before); rsv[2] the pattern each track asks for, 2 bits a track. A session from before v0.9.0 has 0: SONG OFF, nothing
 * muted, pattern A everywhere (v0.4..v0.8: track 1's A / B choice was not kept either) */
static void da_song_store(void)
{
    uint32_t k, pk = 0;
    for (k = 0; k < NTRK; k++)
        pk |= (uint32_t)(duo_pat[k] & 3u) << (2u * k);
    chain_config.rsv[0] = (uint8_t)(0x80u | (duo_song_on & 1u));
    chain_config.rsv[1] = (uint8_t)((duo_mute & 15u) | (duo_solo & 15u) << 4);   /* (v0.9.1: the solos above) */
    chain_config.rsv[2] = (uint8_t)pk;
}
static void da_song_restore(void)
{
    uint32_t k, on = chain_config.rsv[0] & 0x80u;
    duo_song_on = (uint8_t)(on ? chain_config.rsv[0] & 1u : 0u);
    duo_mute = (uint8_t)(on ? chain_config.rsv[1] & 15u : 0u);
    duo_solo = (uint8_t)(on ? chain_config.rsv[1] >> 4 : 0u);
    for (k = 0; k < NTRK; k++)
        duo_pat[k] = (uint8_t)(on ? (chain_config.rsv[2] >> (2u * k)) & 3u : 0u);
    if (!chain_valid(&chain_config))
        chain_defaults(&chain_config);
}
/* a section added at the end: the one before it again (the first: every track on A, once) */
static void da_song_add(void)
{
    uint32_t n = chain_config.count, k;
    if (n >= CHAIN_ROWS)
        return;
    if (n)
        chain_config.row[n] = chain_config.row[n - 1u];
    else {
        for (k = 0; k < NTRK; k++)
            chain_config.row[0].slot[k] = 0;
        chain_config.row[0].repeat = 1;
    }
    chain_config.count = (uint8_t)(n + 1u);
}
/* SONG's line r (1..): the knob c (0..3 a track's pattern A B C D -, 4 ALGORITHM the repeats: left past 1 ends the song
 * there) turned by s; on the END line any turn to the right adds a section */
static void da_song_turn(uint32_t c, int32_t s)
{
    uint32_t r = da_sg_row;
    da_sg_col = (uint8_t)c;
    if (r == 0u) {                                        /* MODE: right SONG, left PATTERN */
        if (c == 4u)
            duo_song_on = (uint8_t)(s > 0);
    } else if (r > chain_config.count) {                  /* END: a new section */
        if (s > 0)
            da_song_add();
    } else {
        chain_row_t *w = &chain_config.row[r - 1u];
        if (c < 4u)
            w->slot[c] = (uint8_t)clamp((int32_t)w->slot[c] + s, 0, CHAIN_SILENT);
        else if ((int32_t)w->repeat + s < 1) {             /* left past x1: the song ends before this line */
            chain_config.count = (uint8_t)(r - 1u);
            da_sg_row = (uint8_t)r;
        } else
            w->repeat = (uint8_t)clamp((int32_t)w->repeat + s, 1, 16);
    }
    da_song_store();
}
static void da_song_dialog(void)
{
    char b[24];
    uint32_t n = chain_config.count, rows = n < CHAIN_ROWS ? n + 1u : n, top, i, k;
    int live = song.playing && duo_song_live();
    da_frame("SONG");
    da_line(56, "MODE", duo_song_on ? "SONG" : "PATTERN", da_sg_row == 0u);
    da_ltext(26, 78, &AF_X, "#", DA_MU);
    for (k = 0; k < NTRK; k++) {
        str_cpy(b, "T1", 3);
        b[1] = (char)('1' + k);
        da_ctext(74 + (int32_t)k * 30, 78, &AF_X, b, duo_silenced(k) ? DA_RED : DA_MU);
    }
    da_ctext(204, 78, &AF_X, "x", DA_MU);
    top = da_sg_row > 7u ? da_sg_row - 7u : 0u;           /* 7 lines in view, the cursor's among them */
    for (i = 0; i < 7u && top + i < rows; i++) {
        uint32_t r = top + i, y = 92 + i * 14;
        int cur = da_sg_row == r + 1u;
        if (cur)
            cv_rect(16, (int32_t)y - 1, 208, 14, DA_HI);
        if (live && duo_song.row == r)                    /* the section playing */
            cv_rect(18, (int32_t)y + 2, 4, 8, DA_RED);
        if (r >= n) {                                     /* END: where a section is added */
            da_ctext(120, (int32_t)y, &AF_S, cur ? "END   ALGO = ADD" : "END", cur ? DA_OR : DA_MU);
            continue;
        }
        fmt_int(b, (int32_t)r + 1);
        da_ltext(26, (int32_t)y, &AF_S, b, DA_MU);
        for (k = 0; k < NTRK; k++) {
            b[0] = da_pat_ch(chain_config.row[r].slot[k]);
            b[1] = 0;
            da_ctext(74 + (int32_t)k * 30, (int32_t)y, &AF_S, b, cur && da_sg_col == k ? DA_OR : DA_CR);
        }
        fmt_int(b, chain_config.row[r].repeat);
        if (live && duo_song.row == r) {                  /* the repeats left of the playing one */
            str_cpy(b + str_len(b), "/", 2);
            fmt_int(b + str_len(b), duo_song.left);
        }
        da_ctext(204, (int32_t)y, &AF_S, b, cur && da_sg_col == 4u ? DA_OR : DA_CR);
    }
    da_ctext(120, 196, &AF_X, da_sg_row ? "SELECT=LINE  K1-K4=PATTERN  ALGO=x" : "SELECT=LINE  ALGO=PATTERN / SONG", DA_MU);
}

/* the TRACKS overlay, while HOME is held: each track's number, sound and mute; the selected one outlined */
/* (v0.9.7) copy and paste a pattern, in the TRACKS overlay (HOME held): SAVE copies the selected track's pattern (its 16 steps:
 * notes, ties, rests, accents, slides, ratchets, velocities; not LENGTH or SWING, the track's), the keys choose where, SAVE pastes
 * (again: again, anywhere), REC takes the last paste back. HOME let go forgets the copy (the undo stays until the next paste) */
static step_t da_clip[16], da_undo[16];
static uint8_t da_clip_on, da_clip_src, da_undo_at;   /* (track << 2 | pattern; da_undo_at + 1, 0: nothing to undo) */
static char da_cp_msg[28];
static uint32_t da_cp_until;
static void da_cp_say(const char *a, uint32_t at, const char *b, uint32_t at2)
{
    char *o = da_cp_msg;
    str_cpy(o, a, 12);
    while (*o)                                        /* (no C library on the chip: no strlen) */
        o++;
    *o++ = 'T', *o++ = (char)('1' + (at >> 2)), *o++ = (char)('A' + (at & 3u));
    if (b) {
        str_cpy(o, b, 6);
        while (*o)
            o++;
        *o++ = 'T', *o++ = (char)('1' + (at2 >> 2)), *o++ = (char)('A' + (at2 & 3u));
    }
    *o = 0;
    da_cp_until = fm1_ms + 2500u;
}
static void da_copy_paste(void)                       /* SAVE in the overlay */
{
    uint32_t sl = song.sel & 3u, p = duo_pat[sl], at = sl << 2 | p;
    if (p >= 4u)                                      /* (no pattern: "-" in a song) */
        return;
    if (!da_clip_on) {
        memcpy(da_clip, &trk[sl].step[p * 16u], sizeof da_clip);
        da_clip_on = 1;
        da_clip_src = (uint8_t)at;
        da_cp_say("COPIED ", at, 0, 0);
        return;
    }
    memcpy(da_undo, &trk[sl].step[p * 16u], sizeof da_undo);
    da_undo_at = (uint8_t)(at + 1u);
    memcpy(&trk[sl].step[p * 16u], da_clip, sizeof da_clip);
    da_cp_say("PASTED ", da_clip_src, " > ", at);
}
static void da_paste_undo(void)                       /* REC in the overlay */
{
    uint32_t at;
    if (!da_undo_at)
        return;
    at = da_undo_at - 1u;
    memcpy(&trk[at >> 2].step[(at & 3u) * 16u], da_undo, sizeof da_undo);
    da_undo_at = 0;
    da_cp_say("UNDONE ", at, 0, 0);
}

static void da_tracks_draw(void)
{
    uint32_t k, p;
    cv_rect(10, 36, 220, 162, DA_OR);
    cv_rect(12, 38, 216, 158, DA_DLG);
    cv_rect(12, 38, 216, 16, DA_JRED);
    cv_text_on(120 - text_w(&AF_S, "TRACKS") / 2, 40, &AF_S, "TRACKS", DA_OR, DA_JRED);
    da_ctext(154, 58, &AF_X, "PATTERN", DA_MU);
    da_ctext(196, 58, &AF_X, "M", DA_MU);
    da_ctext(211, 58, &AF_X, "S", DA_MU);
    for (k = 0; k < NTRK; k++) {
        int32_t y = 72 + (int32_t)k * 25, x;
        char num[8], nm[16], t[3] = {'T', (char)('1' + k), 0};
        uint8_t keep = song.sel;
        song.sel = (uint8_t)k;                            /* (the label of track k: da_preset_label reads TSEL) */
        da_preset_label(num, nm);
        song.sel = keep;
        if (k == (keep & 3u))
            cv_frame(15, y - 3, 210, 23, DA_OR);
        da_ltext(20, y, &AF_M, t, k == (keep & 3u) ? DA_OR : (duo_silenced(k) ? DA_MU : DA_CR));
        da_ltext(46, y + 4, text_w(&AF_S, nm) <= 72 ? &AF_S : &AF_X, nm, DA_CR);   /* (to 120: the patterns after) */
        for (p = 0; p < 4u; p++) {                        /* A..D: playing filled, asked for outlined */
            char c[2] = {(char)('A' + p), 0};
            int play = duo_pat_play[k] == p, ask = song.playing && duo_pat[k] == p && duo_pat_play[k] != p && !duo_song_live();
            x = 127 + (int32_t)p * 14;
            if (play)
                cv_rect(x, y + 1, 13, 15, duo_silenced(k) ? DA_MU : DA_CR);
            else if (ask)
                cv_frame(x, y + 1, 13, 15, DA_OR);
            da_ctext(x + 6, y + 3, &AF_X, c, play ? DA_DLG : DA_MU);
        }
        if ((duo_mute >> k) & 1u)
            cv_rect(191, y + 3, 11, 11, DA_RED);
        else
            cv_frame(191, y + 3, 11, 11, DA_MU);
        if ((duo_solo >> k) & 1u)
            cv_rect(206, y + 3, 11, 11, DA_OR);
        else
            cv_frame(206, y + 3, 11, 11, DA_MU);
    }
    da_ctext(120, 174, &AF_X, "F-B TRACK  C-F MUTE  G-C SOLO", DA_MU);
    if ((int32_t)(da_cp_until - fm1_ms) > 0)           /* (v0.9.7) the last copy, paste or undo */
        da_ctext(120, 185, &AF_X, da_cp_msg, DA_OR);
    else
        da_ctext(120, 185, &AF_X, da_clip_on ? "D-G PATTERN  SAVE=PASTE" : "D-G PATTERN  SAVE=COPY", DA_MU);
}

/* the keys of the notes that sound (the arpeggio, the sequence, MIDI): lit like the keys held */
static uint32_t da_sound_keys(void)
{
    const track_t *t = TSEL;
    uint32_t m = 0, i, k;
    for (i = 0; i < NVOICE; i++)
        if (t->v[i].active && t->v[i].gate)
            for (k = 0; k < 27u; k++)
                if (kb_map(t, k) == t->v[i].note)
                    m |= 1u << k;
    return m;
}

/* ----------------------------------------------------------- GLO --- */
/* GLO opens the global settings pop-up: MIDI IN (USB / MIDI / ALL), CHANNEL (ALL / 1..16), MIDI CC (every
 * knob, switch and wave box of every screen and the ARP's lines, each with its own CC, 0 = none; a CC sent from the
 * controller while the list is open is taken for the highlighted line), PITCH BEND (the range), SCOPE (the output's
 * oscilloscope, v0.3.5: da_scope) and ABOUT (the splash with the version).
 * SELECT picks a line, ALGORITHM changes it (or opens MIDI CC / ABOUT); GLO goes back, then closes. The settings are
 * kept in the flash settings record (favorites.factory rows 7 and 8: no engine of this firmware uses them). */
#define DUO_VERSION "v0.4.0"                     /* HERA's (the name kept from DUO: the emulator and the installer read it) */
/* the controls a CC can reach: every knob and switch of the pages (a control on two pages once), four of the FX pop-ups'
 * settings, then the ARP pop-up's six lines. Page and place in PNL_PAGE, and the CC each answers to out of the box: the
 * usual ones where there is one (5 glide time, 7 volume, 71 resonance, 72 release, 73 attack, 74 cutoff, 75 decay,
 * 91 / 93 / 94 sends), free ones for the rest */
#define DA_NPG 43u                                        /* the pages' controls */
#define DA_NCC (DA_NPG + DA_AR_N)                         /* .. and the ARP pop-up's six lines */
static const uint8_t DA_CTL[DA_NPG][3] = {                /* {page, place, CC}; a button: on from 64 (VOICES: its thirds) */
    {0, 0, 7}, {0, 1, 5}, {0, 2, 20}, {0, 3, 21}, {0, 4, 22},                       /* CTRL: VOLUME PORTA TUNE VCF BEND, VOICES */
    {1, 0, 23}, {1, 1, 24},                                                         /* LFO: RATE DELAY */
    {2, 0, 25}, {2, 1, 26}, {2, 2, 27}, {2, 3, 28},                                 /* DCO: LFO PWM SUB NOISE */
    {2, 4, 29}, {2, 5, 30}, {2, 6, 31}, {2, 7, 33}, {2, 8, 34}, {2, 9, 35}, {2, 10, 36},   /* 16' 8' 4' PULSE SAW, PWM LFO MAN */
    {3, 0, 37}, {3, 1, 39}, {3, 2, 40}, {3, 3, 41}, {3, 4, 42}, {3, 5, 43},         /* HPF VCA, VCA ENV GATE, CHORUS I II */
    {4, 0, 74}, {4, 1, 71}, {4, 2, 44}, {4, 3, 45}, {4, 4, 46}, {4, 5, 47}, {4, 6, 48},   /* VCF: FREQ RES ENV LFO KYBD, ENV + - */
    {5, 0, 73}, {5, 1, 75}, {5, 2, 49}, {5, 3, 72},                                 /* ENV */
    {6, 0, 91}, {6, 1, 94}, {6, 2, 93}, {6, 3, 61},                                 /* FX: the sends */
    {7, 2, 62}, {8, 2, 63}, {9, 3, 65}, {10, 2, 66},                                /* REVERB DECAY, DELAY TIME, CHORUS RATE, DRIVE TONE */
};
static const uint8_t DA_ARCC[DA_AR_N] = {67, 68, 69, 70, 76, 77};   /* ARP: MODE RATE OCTAVES GATE HOLD TEMPO */
static uint8_t da_gl;                                     /* 0 closed, 1 the list, 2 MIDI CC, 3 ABOUT, 4 SCOPE, 5 SYSTEM */
static uint8_t da_gl_row;                                 /* 0 MIDI IN, 1 CHANNEL, 2 MIDI CC, 3 PITCH BEND, 4 USB AUDIO, 5 SCOPE, 6 SYSTEM,
                                                           * 7 ABOUT */
#define DA_GL_N 8u

/* ------------------------------------------------------- GLO > SYSTEM --- */
/* (v0.8.2) What this FM-1 gives DUO, for testing on a device: which official flash header it boots through (its boot
 * code's CRC-32 against V15's and V16's: V16 sets the CPU to 320 MHz, V15 to 360), the CPU clock that header asks for
 * (its isd_config SYS_CLK), the clock measured at power-on (hal/fm1_time.h fm1_cpu_mhz_measure: a chain of dependent additions timed
 * on the 24 MHz crystal), and the audio's load now, its peak, the blocks that came too late (a crackle each) and the
 * voices shed (audio.c: a voice faded after two halves over 85 %), since power-on or the last ALGORITHM (which resets
 * them). The header is read once, at power-on (da_sys_boot), through st_read: raw SPI reads, nothing written. */
enum { DA_BOOT_NONE, DA_BOOT_V15, DA_BOOT_V16, DA_BOOT_OTHER, DA_BOOT_EMU };
#define DA_UBOOT_V15_CRC 0xDE82F90Au                      /* uboot.boot, 14384 bytes, FM-1_015 (M-VAVE V15) */
#define DA_UBOOT_V15_LEN 14384u
#define DA_UBOOT_V16_CRC 0xA95D4CC2u                      /* uboot.boot, 14488 bytes, FM-1_016 (M-VAVE V16) */
#define DA_UBOOT_V16_LEN 14488u
static struct {
    uint32_t ub_crc, ub_len, set_hz;                     /* the header's boot code (CRC-32, length), its SYS_CLK (0: none) */
    uint16_t mhz;                                        /* measured at power-on (0: not measured) */
    uint8_t boot;                                        /* DA_BOOT_* */
    uint32_t late0, shed0;                               /* the counters as they were at the last reset */
    uint32_t jedec;                                      /* the flash's JEDEC id (0: not read) */
    uint8_t why, at;                                     /* UNREAD: why (DA_HD_*) and at which directory entry */
} da_sys;
/* why the header was not read (shown under UNREAD, with the flash's id, for a report) */
enum { DA_HD_OK, DA_HD_NOFLASH, DA_HD_READ, DA_HD_CRC, DA_HD_NOBOOT, DA_HD_RANGE };

static uint32_t da_crc32_add(uint32_t c, const uint8_t *p, uint32_t n)   /* zlib CRC-32 (from 0xFFFFFFFF, the CRC is ~c) */
{
    static const uint32_t T[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    while (n--) {
        c ^= *p++;
        c = (c >> 4) ^ T[c & 15u];
        c = (c >> 4) ^ T[c & 15u];
    }
    return c;
}
static uint32_t da_crc16(const uint8_t *p, uint32_t n)    /* the JieLi headers' CRC-16 (CCITT, from 0) */
{
    uint32_t c = 0, k;
    while (n--) {
        c ^= (uint32_t)*p++ << 8;
        for (k = 0; k < 8u; k++)
            c = (c & 0x8000u ? (c << 1) ^ 0x1021u : c << 1) & 0xFFFFu;
    }
    return c;
}
/* the flash header's directory (the JieLi JLFS head: 32-byte entries from offset 32, each scrambled from key 0xFFFF, a
 * CRC-16 over bytes 2..31 at 0; offset @4, size @8, last-entry index @14, name @16): uboot.boot's CRC-32 and length, and
 * isd_config.ini's SYS_CLK (a record: value length 4, "SYS_CLK", NUL, the value, little-endian). rd(off, dst, n) reads the
 * flash; 0 = read, -1 = no valid header */
static int da_head_read(int (*rd)(uint32_t off, void *dst, uint32_t n), uint32_t *ub_crc, uint32_t *ub_len, uint32_t *hz)
{
    uint8_t e[32], b[256];
    uint32_t k, i, key, off, size, found = 0;
    *ub_crc = *ub_len = *hz = 0;
    da_sys.why = DA_HD_NOBOOT;
    for (k = 1; k < 32u; k++) {                          /* (to 0x400, as the update loader looks: ldr_core.c) */
        da_sys.at = (uint8_t)k;
        if (rd(32u * k, e, 32))
            return da_sys.why = DA_HD_READ, -1;
        for (key = 0xFFFFu, i = 0; i < 32u; i++) {
            e[i] ^= (uint8_t)key;
            key = ((key << 1) ^ (key & 0x8000u ? 0x1021u : 0u)) & 0xFFFFu;
        }
        if (da_crc16(e + 2, 30) != (uint32_t)(e[0] | e[1] << 8)) {
            if (!found && !*hz)
                da_sys.why = DA_HD_CRC;
            break;
        }
        off = (uint32_t)e[4] | (uint32_t)e[5] << 8 | (uint32_t)e[6] << 16 | (uint32_t)e[7] << 24;
        size = (uint32_t)e[8] | (uint32_t)e[9] << 8 | (uint32_t)e[10] << 16 | (uint32_t)e[11] << 24;
        if (!memcmp(e + 16, "uboot.boot", 11)) {
            uint32_t c = 0xFFFFFFFFu, p, n;
            if (off >= 0x4000u || size > 0x4000u - off) {
                da_sys.why = DA_HD_RANGE;
                continue;
            }
            for (p = 0; p < size; p += n) {
                n = size - p > sizeof b ? (uint32_t)sizeof b : size - p;
                if (rd(off + p, b, n))
                    return da_sys.why = DA_HD_READ, -1;
                c = da_crc32_add(c, b, n);
            }
            *ub_crc = ~c;
            *ub_len = size;
            found = 1;
        } else if (!memcmp(e + 16, "isd_config.ini", 15) && off < 0x4000u && size <= 0x4000u - off) {
            uint32_t p, n, j;
            for (p = 0; p < size && !*hz; p += n - 12u) {   /* (windows overlapping by 12: a record across two is read whole) */
                n = size - p > sizeof b ? (uint32_t)sizeof b : size - p;
                if (rd(off + p, b, n))
                    return da_sys.why = DA_HD_READ, -1;
                for (j = 1; j + 12u <= n; j++)
                    if (b[j - 1] == 4u && !memcmp(b + j, "SYS_CLK", 8)) {
                        *hz = (uint32_t)b[j + 8] | (uint32_t)b[j + 9] << 8 | (uint32_t)b[j + 10] << 16 | (uint32_t)b[j + 11] << 24;
                        break;
                    }
                if (n <= 12u)
                    break;
            }
        }
        if (e[14] | e[15])
            break;
    }
    if (found)
        da_sys.why = DA_HD_OK;
    return found ? 0 : -1;
}
static uint32_t da_boot_of(uint32_t crc, uint32_t len)
{
    if (crc == DA_UBOOT_V15_CRC && len == DA_UBOOT_V15_LEN)
        return DA_BOOT_V15;
    if (crc == DA_UBOOT_V16_CRC && len == DA_UBOOT_V16_LEN)
        return DA_BOOT_V16;
    return DA_BOOT_OTHER;
}
static void da_sys_reset(void)                            /* the counters from now (ALGORITHM on GLO > SYSTEM, power-on) */
{
#if FELUCCA_AUDIO_DBG
    felucca_dbg.max_us = 0;
    da_sys.late0 = felucca_dbg.late;
    da_sys.shed0 = shed_count;
#endif
}
/* at power-on (main.c, after persist_boot; the emulator marks itself instead) */
static void da_sys_boot(void)
{
#if FELUCCA_FLASH
    {
        uint32_t f = irq_save();
        da_sys.jedec = FL_FAR(fl_jedec_ram)();
        irq_restore(f);
    }
    da_sys.why = DA_HD_NOFLASH;
    if (flash_ok && !da_head_read(st_read, &da_sys.ub_crc, &da_sys.ub_len, &da_sys.set_hz))
        da_sys.boot = (uint8_t)da_boot_of(da_sys.ub_crc, da_sys.ub_len);
    else
        da_sys.boot = DA_BOOT_NONE;
#endif
    da_sys_reset();
}
static uint32_t da_sys_load(void) { return song.cpu_q8 * 100u / 256u; }
static uint32_t da_sys_peak(void)                         /* % of an I2S half (HALF_FRAMES at FS) */
{
#if FELUCCA_AUDIO_DBG
    return felucca_dbg.max_us * 100u / (HALF_FRAMES * 1000000u / FS);
#else
    return 0;
#endif
}
static uint32_t da_sys_late(void)
{
#if FELUCCA_AUDIO_DBG
    return felucca_dbg.late - da_sys.late0;
#else
    return 0;
#endif
}
static uint32_t da_sys_shed(void)
{
#if FELUCCA_AUDIO_DBG
    return shed_count - da_sys.shed0;
#else
    return 0;
#endif
}
static void da_mhz_text(char *b, uint32_t mhz)
{
    if (!mhz) {
        str_cpy(b, "-", 2);
        return;
    }
    fmt_int(b, (int32_t)mhz);
    str_cpy(b + str_len(b), " MHz", 5);
}
static void da_sys_page(void)
{
    static const char *const BOOT[5] = {"UNREAD", "V15 (360)", "V16 (320)", "OTHER", "EMULATOR"};
    char b[24];
    da_frame("SYSTEM");
    da_line(54, "BOOT HEADER", BOOT[da_sys.boot < 5u ? da_sys.boot : 3u], 0);
    da_mhz_text(b, (da_sys.set_hz + 500000u) / 1000000u);
    da_line(74, "CLOCK SET", b, 0);
    da_mhz_text(b, da_sys.mhz);
    da_line(94, "CLOCK MEASURED", b, 0);
    fmt_int(b, (int32_t)da_sys_load());
    str_cpy(b + str_len(b), " %", 3);
    da_line(114, "AUDIO LOAD", b, 0);
#if FELUCCA_AUDIO_DBG
    fmt_int(b, (int32_t)da_sys_peak());
    str_cpy(b + str_len(b), " %", 3);
    da_line(134, "PEAK", b, 0);
    fmt_int(b, (int32_t)da_sys_late());
    da_line(154, "LATE BLOCKS", b, 0);
    fmt_int(b, (int32_t)da_sys_shed());
    da_line(174, "VOICES SHED", b, 0);
#endif
    if (da_sys.boot == DA_BOOT_OTHER) {                    /* (to report: the header's boot code) */
        static const char H[16] = "0123456789ABCDEF";
        uint32_t k;
        for (k = 0; k < 8u; k++)
            b[k] = H[da_sys.ub_crc >> (28u - 4u * k) & 15u];
        b[8] = 0;
        da_ctext(120, 189, &AF_X, b, DA_MU);
    } else if (da_sys.boot == DA_BOOT_NONE) {              /* (to report: why, at which entry, the flash's id) */
        static const char H[16] = "0123456789ABCDEF", W[6] = "-FRCNO";
        uint32_t k;
        str_cpy(b, "ID ", 4);
        for (k = 0; k < 6u; k++)
            b[3 + k] = H[da_sys.jedec >> (20u - 4u * k) & 15u];
        b[9] = ' ';
        b[10] = W[da_sys.why < 6u ? da_sys.why : 0u];
        b[11] = H[da_sys.at >> 4 & 15u];
        b[12] = H[da_sys.at & 15u];
        b[13] = 0;
        da_ctext(120, 189, &AF_X, b, DA_MU);
    }
    da_ctext(120, 197, &AF_S, "ALGO=RESET  GLO=BACK", DA_MU);
}
static uint8_t da_cc_i;                                   /* the control highlighted in MIDI CC */
static uint8_t da_cc[DA_NCC];                             /* its CC, 0 = none */
static const char *const DA_SRC[3] = {"USB", "MIDI", "ALL"};       /* fm_midi_src 0, 1, 3 (2 was Bluetooth: gone) */
static const char *const DA_BEND[4] = {"+/-2", "+/-12", "+2/-12", "+2/-24"};
static const char *const DA_PG_TAG[8] = {"CTRL", "LFO", "DCO", "HPF", "VCF", "ENV", "FX", "ARP"};
static uint32_t da_cc0(uint32_t n) { return n < DA_NPG ? DA_CTL[n][2] : DA_ARCC[(n - DA_NPG) % DA_AR_N]; }
static int da_cc_valid(uint32_t cc) { return cc == 0u || ml_free_cc(cc); }

/* the FX pop-ups' other globals (the settings still keep their bytes; a factory patch, a saved one and the autosave set them) */
static const uint8_t DA_GID2[8] = {G_RTYPE, G_RDAMP, G_DTIME, G_DFDBK, G_ENGGO, G_CDEPTH, G_INFO, G_MIDI};
/* the settings' bytes: favorites.factory rows 7..9 (no engine of this firmware uses them), 4 + DA_NCC + 14 of them: the tag,
 * MIDI IN, CHANNEL, the CCs, PITCH BEND, the FX settings (written, not read back), CLOCK (v0.2.0: settings from before it
 * hold 0 there, LFO) */
#define DA_CFG_CLK (4u + DA_NCC + 13u)
#define DA_CFG_KEYS (DA_CFG_CLK + 1u)                     /* SEQ > SETUP > KEYS: 1 PLAY, else TRANSPOSE (v0.3.0; 0 before) */
#define DA_CFG_LATCH (DA_CFG_CLK + 2u)                    /* SEQ > SETUP > TRANSPOSE: 1 HOLD, else LATCH (v0.3.0; 0 before) */
#define DA_CFG_CLKOUT (DA_CFG_CLK + 3u)                   /* ARP > CLK OUT: 1 OFF, else ON (v0.5.0; 0 before: ON) */
#define DA_CFG_USB (DA_CFG_CLK + 4u)                      /* GLO > USB AUDIO: 1 FIXED, else MASTER (v0.8.7; 0 before: MASTER) */
_Static_assert(DA_CFG_USB < 3u * 32u, "the settings fit favorites.factory rows 7..9");
/* GLO > USB AUDIO (Felucca's MENU > USB LEVEL, ui_prefs PREF_USB_FIXED, which ui_input copies to fx_usb_fixed every frame):
 * MASTER, USB audio follows the MASTER knob as the speaker does; FIXED, USB takes the full level and the knob sets only
 * the speaker and the headphones (fx.c usb_fixed_dac): record or mix on a computer with the FM-1 itself turned down */
static void da_usb_fixed(uint32_t on)
{
    ui_prefs = on ? ui_prefs | PREF_USB_FIXED : ui_prefs & ~(uint32_t)PREF_USB_FIXED;
    fx_usb_fixed = (uint8_t)(on != 0u);
}
static const char *const DA_USB[2] = {"MASTER", "FIXED"};
static uint8_t *da_cfg_byte(uint32_t i) { return &favorites.factory[7u + i / 32u][i % 32u]; }
static void da_cfg_load(void)
{
    uint32_t i;
    if (*da_cfg_byte(0) == 0x5Au && *da_cfg_byte(1) == 0x06u) {   /* (HERA's tag: another firmware's bytes, DUO's too, are not read) */
        uint32_t src = *da_cfg_byte(2), ch = *da_cfg_byte(3);
        fm_midi_src = (uint8_t)(src == 0u || src == 1u ? src : 3u);   /* (2 was Bluetooth) */
        fm_midi_ch = (uint8_t)(ch > 16u ? 0u : ch);
        fm_bend_mode = (uint8_t)(*da_cfg_byte(4u + DA_NCC) & 3u);
        da_clk = (uint8_t)(*da_cfg_byte(DA_CFG_CLK) <= DA_CLK_INT ? *da_cfg_byte(DA_CFG_CLK) : DA_CLK_LFO);
        clk_out_on = (uint8_t)(*da_cfg_byte(DA_CFG_CLKOUT) != 1u);
        duo_trn_keys = (uint8_t)(*da_cfg_byte(DA_CFG_KEYS) != 1u);
        duo_trn_latch = (uint8_t)(*da_cfg_byte(DA_CFG_LATCH) != 1u);
        da_usb_fixed(*da_cfg_byte(DA_CFG_USB) == 1u);
        /* (the FX settings are not read back: each factory patch carries its own, a saved one and the autosave theirs) */
        fm_bt = 0;
        for (i = 0; i < DA_NCC; i++) {
            uint32_t c = *da_cfg_byte(4u + i);
            da_cc[i] = (uint8_t)(da_cc_valid(c) ? c : da_cc0(i));
        }
    } else {
        fm_midi_src = 3;
        fm_midi_ch = 0;
        fm_bend_mode = 0;
        fm_bt = 0;
        da_clk = 0;
        clk_out_on = 1;
        duo_trn_keys = 1;
        duo_trn_latch = 1;
        da_usb_fixed(0);
        for (i = 0; i < DA_NCC; i++)
            da_cc[i] = (uint8_t)da_cc0(i);
    }
    da_clk_apply();
}
static void da_cfg_save(void)
{
    uint32_t i;
    if (!da_cfg_dirty && !pnl_gdirty)
        return;
    da_cfg_dirty = 0;
    pnl_gdirty = 0;
    *da_cfg_byte(0) = 0x5A;
    *da_cfg_byte(1) = 0x06;
    *da_cfg_byte(2) = fm_midi_src;
    *da_cfg_byte(3) = fm_midi_ch;
    for (i = 0; i < DA_NCC; i++)
        *da_cfg_byte(4u + i) = da_cc[i];
    *da_cfg_byte(4u + DA_NCC) = fm_bend_mode;
    *da_cfg_byte(DA_CFG_CLK) = da_clk;
    *da_cfg_byte(DA_CFG_KEYS) = (uint8_t)!duo_trn_keys;
    *da_cfg_byte(DA_CFG_LATCH) = (uint8_t)!duo_trn_latch;
    *da_cfg_byte(DA_CFG_CLKOUT) = (uint8_t)!clk_out_on;
    *da_cfg_byte(DA_CFG_USB) = (uint8_t)((ui_prefs & PREF_USB_FIXED) != 0u);
    {
        static const uint8_t GID[4] = {G_RSIZE, G_DRREV, G_CRATE, G_DRLVL};
        for (i = 0; i < 4u; i++)
            *da_cfg_byte(5u + DA_NCC + i) = (uint8_t)song.g[GID[i]];
        for (i = 0; i < 8u; i++)
            *da_cfg_byte(9u + DA_NCC + i) = (uint8_t)song.g[DA_GID2[i]];
    }
    settings_save();                                      /* (deferred while anything plays) */
}
static void da_gl_close(void)
{
    da_gl = 0;
    da_cfg_save();
}
static void da_arp_show(void)
{
    da_sv = 0;
    da_gl_close();
    da_ar = 1;
    da_ar_until = fm1_ms + 4000u;
}

static void da_ctl_loc(uint32_t n, uint32_t *pg, uint32_t *i)
{
    *pg = DA_CTL[n % DA_NPG][0];
    *i = DA_CTL[n % DA_NPG][1];
}
static void da_ctl_name(uint32_t n, const char **tag, char *name)
{
    uint32_t pg, i;
    if (n >= DA_NPG) {
        *tag = DA_PG_TAG[7];
        str_cpy(name, DA_AR_LB[n - DA_NPG], 16);
        return;
    }
    da_ctl_loc(n, &pg, &i);
    *tag = DA_PG_TAG[pg < PNL_FXPG ? pg : 6u];
    str_cpy(name, pnl_field(pg, i)->lb, 16);
    if (pg > PNL_FXPG)                               /* a pop-up's: the effect too */
        str_cpy(name, pnl_pdef(pg)->name, 16), str_cpy(name + str_len(name), " ", 2), str_cpy(name + str_len(name), pnl_field(pg, i)->lb, 8);
}

/* a CC value v (0..127) for control n */
static void da_ctl_apply(uint32_t n, uint32_t v)
{
    uint32_t pg, i;
    const pnlf_t *f;
    track_t *t = TSEL;
    if (n >= DA_NPG) {
        n -= DA_NPG;
        if (n < 5u)
            midi_cc_set(t, DA_AR_ID[n], v);
        else if (da_clk == DA_CLK_LFO)                    /* TEMPO: CLOCK LFO, the LFO's RATE (MIDI: the clock's) */
            midi_cc_set(&trk[0], P_LRATE, v);
        else if (da_clk == DA_CLK_INT)                    /* INT: the BPM, 40 .. 240 over the CC's 0 .. 127 */
            song.g[G_BPM] = (int16_t)(GP[G_BPM].min + ((int32_t)v * (GP[G_BPM].max - GP[G_BPM].min) + 63) / 127);
        return;
    }
    da_ctl_loc(n, &pg, &i);
    f = pnl_field(pg, i);
    switch (f->kind) {
    case FK_PAR:
        midi_cc_set(t, f->a, v);
        break;
    case FK_NAME:
        pnl_write(f->a, v * (pnl_nmax(f) + 1u) / 128u);
        break;
    case FK_BYTE:
        pnl_write(f->a, v);
        break;
    case FK_GLB: {
        const param_desc_t *d = &GP[f->a];
        int32_t m = d->max - d->min + 1;
        song.g[f->a] = (int16_t)(d->min + (d->fmt == F_ENUM ? (int32_t)v * m / 128 : ((int32_t)v * (m - 1) + 63) / 127));
        pnl_gdirty = 1;
        break;
    }
    case FK_RADIO:                                        /* a group's button: on from 64; below it, off where the group may be */
        pnl_turn(pg, i, v >= 64u ? 1 : -1, EN_ALGO);
        break;
    case FK_VOICE: {                                      /* VOICES: MONO, POLY, UNISON over the CC's thirds */
        static const int16_t VM[3] = {V_MONO, V_POLY, V_UNISON};
        if (t->p[P_VOICE] != VM[v * 3u / 128u]) {
            t->p[P_VOICE] = VM[v * 3u / 128u];
            panic_req |= (uint8_t)(1u << trk_index(t));
        }
        break;
    }
    default:                                              /* a switch: on from 64 */
        pnl_turn(pg, i, v >= 64u ? 1 : -1, EN_ALGO);
        break;
    }
}
/* the CCs the ISR has noted: applied here (the main loop), or, in the MIDI CC list, taken for the highlighted line */
static void da_cc_poll(void)
{
    uint32_t w, b, pend[4];
    fm1_irq_off();
    for (w = 0; w < 4u; w++) {
        pend[w] = fm_cc_pend[w];
        fm_cc_pend[w] = 0;
    }
    fm1_irq_on();
    for (w = 0; w < 4u; w++)
        for (b = 0; b < 32u; b++)                         /* (not `pend[w] >> b`: at b = 32 that shift is undefined, and a CC
                                                           * 31 / 63 / 95 / 127 read past fm_cc_rx: DUO has it too) */
            if ((pend[w] >> b) & 1u) {
                uint32_t cc = w * 32u + b, n, v = fm_cc_rx[cc];
                if (da_gl == 2u) {
                    if (ml_free_cc(cc)) {
                        da_cc[da_cc_i] = (uint8_t)cc;
                        da_cfg_dirty = 1;
                    }
                    continue;
                }
                for (n = 0; n < DA_NCC; n++)
                    if (da_cc[n] == cc) {
                        pnl_force_page = (int8_t)da_page;
                        da_ctl_apply(n, v);
                    }
            }
}

/* SCOPE (GLO, v0.3.5): the output's oscilloscope, as Felucca's HOME scope (ui_graph.c graph_scope): the ring fx.c and
 * audio.c fill (scope_buf, every other sample of the left channel, after MASTER), from its first rising zero
 * crossing, auto-scaled (silence a flat line), the trace 2 px. Only for looking: no setting. The frame is drawn with the
 * page (da_scene); the trace alone is redrawn, ~30 times a second (da_draw) */
#define DA_SC_X 16
#define DA_SC_Y 52
#define DA_SC_W 208u
#define DA_SC_H 124u
static uint32_t da_sc_ms;                                 /* when the trace was last drawn */
static void da_scope_frame(void)
{
    da_frame("SCOPE");
    da_ctext(120, 190, &AF_S, "KNOBS ACTIVE   GLO=BACK", DA_MU);
}
static void da_scope_trace(void)
{
    static int16_t snap[SCOPE_N] __attribute__((section(".pool")));
    uint32_t w = scope_w, i, trig = 0;
    int32_t cy = (int32_t)DA_SC_H / 2, py = cy, x, peak = 1500, a = cy - 6;
    for (i = 0; i < SCOPE_N; i++) {
        int32_t v = scope_buf[(w + i) & (SCOPE_N - 1u)];
        snap[i] = (int16_t)v;
        if (v > peak)
            peak = v;
        else if (-v > peak)
            peak = -v;
    }
    for (i = 1; i < SCOPE_N - DA_SC_W; i++)
        if (snap[i - 1] < 0 && snap[i] >= 0) {
            trig = i;
            break;
        }
    cv_begin(DA_SC_W, DA_SC_H, DA_PANEL);
    for (x = 0; x < (int32_t)DA_SC_W; x += 26)            /* the graticule: 8 divisions across, 4 down, dotted */
        for (i = 0; i < DA_SC_H; i += 3u)
            cv_pset(x, (int32_t)i, DA_HI);
    for (i = 0; i < 5u; i++)
        for (x = 0; x < (int32_t)DA_SC_W; x += 3)
            cv_pset(x, (int32_t)(i * (DA_SC_H - 1u) / 4u), DA_HI);
    cv_rect(0, cy, (int32_t)DA_SC_W, 1, DA_MU);           /* 0 */
    for (x = 0; x < (int32_t)DA_SC_W; x++) {
        int32_t y = cy - snap[trig + (uint32_t)x] * a / peak;
        if (x)
            cv_line_t(x - 1, py, x, y, DA_OR, 2);
        py = y;
    }
    cv_blit(DA_SC_X, DA_SC_Y);
    da_sc_ms = fm1_ms;
}

static void da_gl_dialog(void)
{
    char b[24];
    if (da_gl == 1u) {
        da_frame("GLOBAL");
        da_line(52, "MIDI IN", DA_SRC[fm_midi_src == 3u ? 2u : fm_midi_src & 1u], da_gl_row == 0u);   /* (v0.8.7: 18 apart) */
        if (fm_midi_ch)
            fmt_int(b, fm_midi_ch);
        else
            str_cpy(b, "ALL", 4);
        da_line(70, "MIDI CHANNEL", b, da_gl_row == 1u);
        da_line(88, "MIDI CC", ">", da_gl_row == 2u);
        da_line(106, "PITCH BEND", DA_BEND[fm_bend_mode & 3u], da_gl_row == 3u);
        da_line(124, "USB AUDIO", DA_USB[(ui_prefs & PREF_USB_FIXED) != 0u], da_gl_row == 4u);   /* (v0.8.7) */
        da_line(142, "SCOPE", ">", da_gl_row == 5u);
        da_line(160, "SYSTEM", ">", da_gl_row == 6u);   /* (v0.8.2) */
        da_line(178, "ABOUT", ">", da_gl_row == 7u);
        da_ctext(120, 197, &AF_S, "SELECT  ALGO  GLO=BACK", DA_MU);
    } else {                                              /* MIDI CC: a window of six lines on the list */
        uint32_t top = da_cc_i < 3u ? 0u : da_cc_i - 3u, k;
        if (top + 6u > DA_NCC)
            top = DA_NCC - 6u;
        str_cpy(b, "MIDI CC  ", 10);
        fmt_int(b + 9, (int32_t)da_cc_i + 1);
        str_cpy(b + str_len(b), "/", 2);
        fmt_int(b + str_len(b), DA_NCC);
        da_frame(b);
        for (k = 0; k < 6u; k++) {
            uint32_t n = top + k;
            const char *tag;
            char nm[16], cc[8];
            int32_t y = 58 + (int32_t)k * 21;
            int hot = n == da_cc_i;
            da_ctl_name(n, &tag, nm);
            if (da_cc[n])
                fmt_int(cc, da_cc[n]);
            else
                str_cpy(cc, "OFF", 4);
            if (hot)
                cv_rect(16, y - 4, 208, 20, DA_HI);
            da_ltext(20, y + 3, &AF_X, tag, DA_MU);
            da_ltext(54, y, &AF_M, nm, hot ? DA_OR : DA_CR);
            da_rtext(218, y, &AF_M, cc, hot ? DA_OR : DA_CR);
        }
        da_ctext(120, 190, &AF_S, "ALGO = CC   OR SEND A CC", DA_MU);
    }
}

/* the patch shown: a factory one by its number 00..99 and name, or a saved one (U01..) ; the last factory patch loaded
 * stays shown while its sound is edited (SLOT OWN), so there is always a number */
static int16_t da_last_sl = -2;                           /* SLOT as last seen: -1 = not a factory patch (edited / saved one) */
static uint8_t da_primed;                                 /* the first frame has been seen: no pop-up at power-on */
static uint32_t da_pp_until;                              /* the preset pop-up shows until fm1_ms passes this */
static void da_preset_label(char *num, char *name)
{
    if (da_on_user()) {
        up_slot_label(num, (uint32_t)TSEL->user - 1u);
        up_name((uint32_t)TSEL->user - 1u, name);
    } else {                                              /* H1 .. H12, OWN while edited */
        uint32_t k = duo_fac(TSEL->p[P_E7]) >= 0 ? (uint32_t)duo_fac(TSEL->p[P_E7]) : da_dbase % DUO_NFACTORY;
        num[0] = 'H';
        fmt_int(num + 1, (int32_t)k + 1);
        str_cpy(name, TSEL->p[P_E7] == (int16_t)DUO_OWN ? "OWN" : DUO_PRESETS[k].name, 16);
    }
}
static int da_pp_on(void) { return da_pp_until && (int32_t)(fm1_ms - da_pp_until) < 0; }
/* the pop-up of a preset change: number and name large, 1.5 s */
static void da_pp_draw(void)
{
    char num[8], nm[16];
    const aafont_t *f = &AF_L;
    da_preset_label(num, nm);
    if (text_w(&AF_L, nm) > 204)
        f = &AF_M;
    cv_rect(12, 70, 216, 100, DA_OR);
    cv_rect(14, 72, 212, 96, DA_DLG);
    da_ctext(120, 84, &AF_L, num, DA_LED_ON);              /* (the 106's red LED display) */
    da_ctext(120, 126, f, nm, DA_CR);
}
static uint32_t da_track_preset(void)
{
    const track_t *t = TSEL;
    int32_t sl = t->p[P_E7];
    uint32_t u = da_on_user() ? t->user : 0u, ch = 0;
    if (duo_fac(sl) >= 0) {
        if (sl != da_last_sl) {
            da_dbase = (uint8_t)duo_fac(sl);
            da_last_sl = (int16_t)sl;
            if (da_primed) {
                da_pp_until = fm1_ms + 1500u;
                ch = 1;
            }
        }
    } else
        da_last_sl = -1;
    if (u != da_last_user) {
        da_last_user = (uint8_t)u;
        if (u && da_primed) {
            da_pp_until = fm1_ms + 1500u;
            ch = 1;
        }
    }
    return ch;
}

/* The battery, bottom right (1.8.0): a horizontal icon of four bars. The level comes from the ADC thresholds the firmware always had
 * (531 / 561 / 591: ui_draw.c batt_level), so 4 bars from 591, 3 from 561, 2 from 531 and 1 below; that last one is red (DA_BATT_LOW,
 * the stock "empty": calibrate it against song.batt_raw, which the console prints as batt_raw). USB power has no charger line to
 * read (ui_draw.c batt_shown): a host that has configured us and is not suspended counts as charging, and a bolt crosses the icon.
 * Not yet read (raw 0: the emulator, the first blocks): full. Bits 0..2 the bars, bit 3 low, bit 4 charging. */
#define DA_BATT_LOW 531
static uint32_t da_batt(void)
{
    int32_t r = song.batt_raw;
    uint32_t bars = r == 0 || r >= 591 ? 4u : r >= 561 ? 3u : r >= DA_BATT_LOW ? 2u : 1u;
    return bars | (uint32_t)(bars == 1u) << 3 | (uint32_t)(usb.config && !usb.suspended) << 4;
}
/* xr: the right edge of the nub, y: the top of the 10 px body */
static void da_battery(int32_t xr, int32_t y)
{
    uint32_t st = da_batt(), bars = st & 7u, i;
    uint16_t bg = da_bg(y + 4), ink = st & 8u ? DA_RED : DA_SILK, lit = st & 8u ? DA_RED : DA_CR;
    int32_t x = xr - 25;
    cv_rect(x, y, 23, 10, ink);                              /* the outline: a 23 x 10 body and a 2 x 4 nub */
    cv_rect(x + 1, y + 1, 21, 8, bg);
    cv_rect(x + 23, y + 3, 2, 4, ink);
    for (i = 0; i < bars; i++)
        cv_rect(x + 2 + (int32_t)i * 5, y + 2, 4, 6, lit);
    if (st & 16u) {                                          /* the bolt over the bars: rows of {y, x0, x1} in the body, a dark edge, then a white core */
        static const uint8_t R[7][3] = {{1, 12, 13}, {2, 11, 12}, {3, 10, 11}, {4, 9, 12}, {5, 10, 11}, {6, 9, 10}, {7, 8, 9}};
        for (i = 0; i < 7u; i++)
            cv_rect(x + (int32_t)R[i][1] - 1, y + (int32_t)R[i][0], (int32_t)(R[i][2] - R[i][1]) + 3, 1, DA_PANEL);
        for (i = 0; i < 7u; i++)
            cv_rect(x + (int32_t)R[i][1], y + (int32_t)R[i][0], (int32_t)(R[i][2] - R[i][1]) + 1, 1, DA_OR);
    }
}

/* DUO: a switch as the Pro-One draws it: its name above (and, wave >= 0, the waveform it gives), a small upright paddle
 * switch, white up = on, its setting under it */
/* (v0.6.0) the Pro-One's rocker: a white body 11 x 16 at cx, y, its pressed half shaded (the top: on); the cursor a red frame */
static void da_rocker(int32_t cx, int32_t y, int on, int hot)
{
    if (hot) {
        cv_frame(cx - 9, y - 3, 19, 22, DA_RED);
        cv_frame(cx - 8, y - 2, 17, 20, DA_RED);
    }
    cv_rect(cx - 5, y, 11, 16, DA_SILK);
    cv_rect(cx - 4, on ? y + 1 : y + 8, 9, 7, DA_RGB(0x9C, 0x9C, 0x98));
    cv_rect(cx - 5, y + 7, 11, 1, DA_RGB(0x6A, 0x6A, 0x66));
}
static void da_dsw(uint32_t pg, uint32_t i, int32_t cx, int32_t y, int hot, int32_t wave)
{
    const pnlf_t *f = pnl_field(pg, i);
    int on = pnl_sw_on(f);
    if (wave >= 0)
        da_poly(DA_WAVE[wave], DA_WAVE_N[wave], cx - 11, y - 24, 22, 15, on ? DA_SILK : DA_MU);
    da_dlabel(cx, y - 38, f->lb, hot);
    da_rocker(cx, y, on, hot);
    da_ctext(cx, y + 22, &AF_X, on ? "ON" : "OFF", on ? DA_SILK : DA_MU);
}
/* (v0.6.0) a sub-section of the page's box: a grey rule across it at y, its name in a gap (the panel's lines between groups) */
static void da_srule(int32_t y, const char *title) { da_jbar(14, 226, y - 5, title); }   /* (a sub-section: its red bar) */

/* HERA: a fader as the 106's: its name above, a slot with the 0..10 scale at its left (a step a position for a stepped one: the
 * HPF's four), the black cap with its white line, the value under it; the cursor a red frame round it */
#define DA_FY0 52                                         /* the slot's top and bottom */
#define DA_FY1 85
static void da_fader(uint32_t pg, uint32_t i, int32_t cx, int hot)
{
    const pnlf_t *f = pnl_field(pg, i);
    const char *lb, *un;
    char val[16];
    int32_t ratio, k, n = f->kind == FK_NAME ? (int32_t)pnl_nmax(f) + 1 : 11, y;
    uint32_t ic;
    pnl_card_at(pg, i, -1, &lb, val, &un, &ratio, &ic);
    if (ratio < 0)
        ratio = 0;
    for (k = 0; k < n; k++) {                              /* the scale: 0, 5, 10 long */
        int major = f->kind == FK_NAME || k % 5 == 0;
        y = DA_FY1 - (DA_FY1 - DA_FY0) * k / (n - 1);
        cv_rect(cx - (major ? 13 : 11), y, major ? 5 : 3, 1, major ? DA_MU : DA_RGB(0x50, 0x50, 0x4E));
    }
    cv_rect(cx - 1, DA_FY0 - 2, 2, DA_FY1 - DA_FY0 + 5, DA_SLOT);   /* the slot */
    y = DA_FY1 - (DA_FY1 - DA_FY0) * ratio / 1000;
    if (hot) {
        cv_frame(cx - 10, y - 6, 21, 13, DA_JSKY);
        cv_frame(cx - 11, y - 7, 23, 15, DA_JSKY);
    }
    cv_rect(cx - 7, y - 3, 15, 7, DA_RGB(0xEE, 0xEE, 0xEA));   /* the cap: white, as the splash's, its lower edge shaded */
    cv_rect(cx - 7, y + 3, 15, 1, DA_RGB(0x9C, 0x9C, 0x98));
    da_dlabel(cx, 39, f->lb, hot);
    if (f->kind == FK_NAME)
        str_cpy(val, pnl_nname(f, pnl_byte(f->a)), 16);
    else if (!(f->kind == FK_BYTE && (f->a == HR_PWM || f->a == HR_TUNE)))
        da_val(val, ratio, f);
    da_ctext(cx, 92, &AF_X, val, DA_MU);
}
/* VOLUME and PORTA: the 106's two knobs, their name above as a fader's */
static void da_jknob(uint32_t pg, uint32_t i, int32_t cx, int hot)
{
    da_dknob(pg, i, cx, 69, 12, hot, -1, 92);
    da_dlabel(cx, 39, pnl_field(pg, i)->lb, hot);
}
/* a button as the 106's: its red LED over a cap (cream, blue or orange), its name under it (or, with a short name, on the cap);
 * the cursor a red frame. Lit while its control is on (pnl_sw_on) */
static void da_jbtn(uint32_t pg, uint32_t i, int32_t cx, int32_t y, uint16_t cap, const char *name, int hot)
{
    const pnlf_t *f = pnl_field(pg, i);
    int on = pnl_sw_on(f);
    int32_t r;
    for (r = -2; r <= 2; r++)                              /* the LED: a small round lamp */
        cv_rect(cx - (r == -2 || r == 2 ? 1 : 2), y + r, r == -2 || r == 2 ? 3 : 5, 1, on ? DA_LED_ON : DA_LED_OFF);
    if (hot) {
        cv_frame(cx - 13, y + 5, 27, 16, DA_JSKY);
        cv_frame(cx - 14, y + 4, 29, 18, DA_JSKY);
    }
    cv_rect(cx - 10, y + 8, 21, 10, cap);
    cv_rect(cx - 10, y + 17, 21, 1, da_mix(cap, DA_PANEL, 110));   /* (its lower edge, shaded) */
    da_ctext(cx, y + 24, &AF_X, name ? name : f->lb, hot ? DA_OR : DA_CR);
}

/* a two-way name switch (FK_NAME of two values: PWM MODE, ENV POL) as a slide with its two names, the chosen one white;
 * the cursor a red frame */
static void da_nsw(uint32_t pg, uint32_t i, int32_t cx, int32_t y, int hot)
{
    const pnlf_t *f = pnl_field(pg, i);
    uint32_t pos = pnl_byte(f->a) ? 1u : 0u;
    if (hot) {
        cv_frame(cx - 8, y - 3, 17, 30, DA_RED);
        cv_frame(cx - 7, y - 2, 15, 28, DA_RED);
    }
    cv_rect(cx - 5, y, 11, 24, DA_RGB(0x5C, 0x5C, 0x5A));                /* the slot */
    cv_rect(cx - 4, y + 1, 9, 22, DA_RGB(0x1A, 0x1A, 0x1A));
    cv_rect(cx - 4, y + 2 + (int32_t)pos * 12, 9, 8, DA_SILK);            /* the slider: up the first, down the second */
    da_ltext(cx + 10, y + 1, &AF_X, pnl_nname(f, 0), pos ? DA_MU : DA_SILK);
    da_ltext(cx + 10, y + 14, &AF_X, pnl_nname(f, 1), pos ? DA_SILK : DA_MU);
    da_dlabel(cx + 8, y - 14, f->lb, hot);
}

/* what sits under the knobs of page pg (cur: the highlighted control) */
static void da_duo_lower(uint32_t pg, uint32_t cur)
{
    uint32_t i, k = da_kind(pg);
    static const char *const T[7] = {"ASSIGN", "DELAY", "", "", "RESPONSE", "CONTOUR", ""};
    if (k == DAK_DCO) {                                      /* the 106's groups of buttons, each its own bar */
        da_jbar(12, 92, 106, "RANGE");
        da_jbar(96, 166, 106, "WAVEFORM");
        da_jbar(170, 230, 106, "PWM");
    } else if (k == DAK_HPF) {
        da_jbar(14, 119, 106, "VCA MODE");
        da_jbar(121, 226, 106, "CHORUS");
    } else if (k != DAK_FX)
        da_srule(111, T[k]);
    switch (k) {
    case DAK_CTRL:                                           /* VOICES: MONO / POLY (six) / UNISON */
        for (i = 0; i < 3u; i++)
            da_jbtn(pg, 4u + i, 64 + (int32_t)i * 56, 128, DA_JCREAM, 0, cur == 4u + i);
        da_ltext(36, 176, &AF_X, "UNISON: EVERY VOICE ON ONE KEY", DA_MU);
        break;
    case DAK_LFO: {                                          /* the LFO: a triangle, faded in over DELAY */
        uint32_t dl = pnl_byte(HR_LFOD) & 127u;
        int32_t x, px = 18, py = 160, fw = 18 + (int32_t)(dl * dl * 190u / 16129u);   /* the fade's end (DELAY's squared law) */
        cv_rect(18, 160, 206, 1, DA_LINE);
        for (x = 18; x <= 224; x += 2) {
            int32_t ph = (x - 18) * 65536 / 48, tri = (ph & 65535) < 32768 ? (ph & 32767) : 32767 - (ph & 32767);
            int32_t amp = x >= fw ? 4096 : fw > 18 ? (x - 18) * 4096 / (fw - 18) : 4096, y = 160 - ((tri * 2 - 32767) * 22 / 32767) * amp / 4096;
            if (x > 18)
                cv_line_t(px, py, x, y, DA_OR, 2);
            px = x;
            py = y;
        }
        if (dl)
            for (x = 0; x < 50; x += 3)
                cv_pset(fw, 134 + x, DA_MU);
        da_ltext(18, 196, &AF_X, "FADES IN FROM A FIRST KEY", DA_MU);
        break;
    }
    case DAK_DCO: {                                          /* RANGE 16' 8' 4' | PULSE SAW | PWM LFO MAN */
        static const char *const N[7] = {"16'", "8'", "4'", "PULSE", "SAW", "LFO", "MAN"};
        static const int16_t X[7] = {24, 52, 80, 118, 146, 188, 216};
        for (i = 0; i < 7u; i++)
            da_jbtn(pg, 4u + i, X[i], 126, i < 5u ? DA_JORANGE : DA_JCREAM, N[i], cur == 4u + i);
        {   /* the two waves' pictures */
            da_poly(DA_WAVE[2], DA_WAVE_N[2], 108, 166, 20, 11, pnl_byte(HR_PULSE) ? DA_SILK : DA_MU);
            da_poly(DA_WAVE[1], DA_WAVE_N[1], 136, 166, 20, 11, pnl_byte(HR_SAW) ? DA_SILK : DA_MU);
        }
        da_ltext(18, 196, &AF_X, "PWM: LFO SWEEPS IT, MAN SETS IT", DA_MU);
        break;
    }
    case DAK_HPF: {                                          /* VCA ENV GATE | CHORUS I II */
        static const char *const N[4] = {"ENV", "GATE", "I", "II"};
        static const int16_t X[4] = {48, 84, 156, 192};
        static const char *const H[4] = {"HPF 0: BASS BOOST", "HPF 1: FLAT", "HPF 2: LOW CUT", "HPF 3: MORE CUT"};
        for (i = 0; i < 4u; i++)
            da_jbtn(pg, 2u + i, X[i], 126, i < 2u ? DA_JCREAM : DA_JORANGE, N[i], cur == 2u + i);
        da_ctext(174, 166, &AF_X, pnl_byte(HR_CHO) ? "" : "OFF", DA_MU);
        da_ltext(18, 184, &AF_X, H[pnl_byte(HR_HPF) & 3u], cur == 0u ? DA_OR : DA_MU);
        da_ltext(18, 198, &AF_X, "VOICES > VCA > HPF > CHORUS", DA_MU);
        break;
    }
    case DAK_FX:
        for (i = 0; i < 4u; i++)
            da_edit_btn(36 + (int32_t)i * 56, cur == 4u + i);
        break;
    case DAK_FILT:                                           /* the response, ENV + / - in its top right corner */
        da_graph(pg);
        for (i = 0; i < 2u; i++) {
            const pnlf_t *f = pnl_field(pg, 5u + i);
            int on = pnl_sw_on(f), hot = cur == 5u + i, r;
            int32_t x = 190 + (int32_t)i * 22, y = DA_GT + 4;
            for (r = -1; r <= 1; r++)                        /* the LED at the cap's left */
                cv_rect(x - 6, y + 5 + r, 3, 1, on ? DA_LED_ON : DA_LED_OFF);
            if (hot)
                cv_frame(x - 9, y - 1, 21, 14, DA_JSKY);
            cv_rect(x - 1, y + 1, 11, 10, DA_JCREAM);
            da_ctext(x + 4, y + 2, &AF_X, i ? "-" : "+", DA_PANEL);
        }
        break;
    default:                                                 /* ENV */
        da_graph(pg);
        break;
    }
}

static void da_scene(void)
{
    uint32_t pg = da_page, i, cur = pnl_curi(pg);
    char b[24];
    cv_rect(0, 0, 240, 240, da_bg(0));                       /* the panel: black edge to edge (v0.6.0) */
    {   /* (v0.6.0) the header: the panel's sections in a strip, in the panel's order, the page's lit; sized by their names */
        static const char *const DL[7] = {"CTRL", "LFO", "DCO", "HPF", "VCF", "ENV", "FX"};
        const char *const *D = DL;
        int32_t tx = 8, tw[7], sum = 0, extra;
        for (i = 0; i < 7u; i++)
            sum += tw[i] = text_w(&AF_X, DL[i]) + 6;
        extra = 224 - sum;
        for (i = 0; i < 7u; i++) {
            int on = i == pg % 7u;
            int32_t w = tw[i] + extra / 7 + (i < (uint32_t)(extra % 7) ? 1 : 0);
            uint16_t bgc = on ? DA_JRED : DA_RGB(0x1E, 0x1E, 0x1E);   /* (HERA: the page's tab red, as a section's bar) */
            cv_rect(tx, 2, w - 1, 14, bgc);
            cv_text_on(tx + (w - 1) / 2 - text_w(&AF_X, D[i]) / 2, 9 - AF_X_CAP_Y - AF_X_CAP_H / 2, &AF_X, D[i],
                       on ? DA_OR : DA_MU, bgc);
            tx += w;
        }
        cv_rect(8, 17, 224, 2, DA_JSKY);                     /* the blue strip under the tabs (the splash's under the name) */
    }
    if (da_kind(pg) == DAK_HPF) {                            /* two sections side by side, as on the 106: HPF | VCA */
        da_dbox(8, 23, 224, 187, 0);
        da_jbar(8, 119, 23, "HPF");
        da_jbar(121, 232, 23, "VCA");
        cv_rect(120, 35, 1, 66, DA_SILK);
    } else
        da_dbox(8, 23, 224, 187, pnl_pdef(pg)->name);       /* the page's section: its name on the red bar */
    {   /* the faders (VOLUME and PORTA: knobs), spread over the box */
        uint32_t nf = pnl_nfad(pg);
        for (i = 0; i < nf; i++) {
            int32_t cx = 8 + (int32_t)((2u * i + 1u) * 224u / (2u * nf));
            const pnlf_t *f = pnl_field(pg, i);
            if (f->kind == FK_PAR && (f->a == P_LEVEL || f->a == P_GLIDE) && pg < PNL_FXPG)
                da_jknob(pg, i, cx, cur == i);
            else
                da_fader(pg, i, cx, cur == i);
        }
    }
    da_duo_lower(pg, cur);
    {   /* the foot: the track (v0.9.0: a badge, red when its sequence is muted), the patch's number (D1.., or U01.. of a
         * saved one) and name, the battery at the right */
        int32_t w;
        char nm[16], tb[2] = {(char)('1' + (song.sel & 3u)), 0};
        cv_rect(12, 216, 17, 20, duo_silenced(song.sel & 3u) ? DA_RED : DA_CR);   /* (muted, or another soloed) */
        da_ctext(20, 218, &AF_S, tb, DA_PANEL);
        da_preset_label(b, nm);
        {
            const aafont_t *f = &AF_N;                    /* (a name too long for the room left of the battery: smaller) */
            int32_t y = 214;
            if (35 + text_w(&AF_N, b) + 6 + text_w(&AF_N, nm) > 198) {
                f = &AF_M;
                y = 218;
            }
            w = text_w(f, b);
            cv_rect(33, 213, w + 5, 24, DA_RGB(0x24, 0x04, 0x02));   /* (HERA: the number in the 106's red LED display) */
            da_ltext(35, y, f, b, DA_LED_ON);
            da_ltext(35 + w + 9, y, f, nm, DA_CR);
        }
        da_battery(226, 227);
    }
    if (da_gl == 4u)
        da_scope_frame();
    else if (da_gl == 5u)
        da_sys_page();
    else if (da_gl == 1u || da_gl == 2u)
        da_gl_dialog();
    else if (da_sq)
        da_seq_dialog();
    else if (da_ar)
        da_ar_dialog();
    else if (da_sv == 2u)
        da_pj_dialog();
    else if (da_sv)
        da_dialog();
    else if (pnl_fx)
        da_fx_dialog();
    else if (da_eq)
        da_eq_dialog();
    else if (da_mx)
        da_mx_dialog();
    else if (da_msg_on()) {
        int32_t mw = text_w(&AF_M, da_msg) + 20;
        cv_rect(120 - mw / 2, 96, mw, 26, DA_OR);
        cv_rect(120 - mw / 2 + 2, 98, mw - 4, 22, DA_DLG);
        da_ctext(120, 102, &AF_M, da_msg, DA_OR);
    }
    if (da_pp_on())
        da_pp_draw();
    if (da_hm >= 2u)
        da_tracks_draw();                                /* (v0.9.0) HOME held */
}

static uint32_t da_signature(void)
{
    const track_t *t = TSEL;
    uint32_t h = 2166136261u, i;
    h = (h ^ da_page) * 16777619u;
    for (i = 0; i < 16u; i++)
        h = (h ^ pnl_cur[i]) * 16777619u;
    {   /* the engine and the patch it plays */
        const uint8_t *d = duo_cur(song.sel & 3u, t->p[P_E7]);
        h = (h ^ t->eng_req) * 16777619u;
        for (i = 0; i < DP_SIZE; i++)
            h = (h ^ d[i]) * 16777619u;
    }
    for (i = 0; i < P_COUNT; i++)
        h = (h ^ (uint32_t)t->p[i]) * 16777619u;
    h = (h ^ da_dbase ^ (uint32_t)da_pp_on() << 8) * 16777619u;
    h = (h ^ da_gl ^ (uint32_t)da_gl_row << 3 ^ (uint32_t)da_cc_i << 6 ^ (uint32_t)fm_midi_src << 12 ^ (uint32_t)fm_bt << 17 ^ (uint32_t)fm_midi_ch << 14 ^ (uint32_t)fm_bend_mode << 19 ^ (uint32_t)fx_usb_fixed << 22) * 16777619u;
    for (i = 0; i < DA_NCC; i++)
        h = (h ^ da_cc[i]) * 16777619u;
    h = (h ^ da_sv ^ (uint32_t)da_ar << 4 ^ (uint32_t)da_ar_row << 5 ^ (uint32_t)song.g[G_BPM] << 8 ^ (uint32_t)da_clk << 24 ^ (uint32_t)clk_out_on << 27 ^
         (uint32_t)(midi_beat_samples != 0u) << 25) * 16777619u;
    h = (h ^ (uint32_t)song.g[G_RSIZE] ^ (uint32_t)song.g[G_DRREV] << 7 ^ (uint32_t)song.g[G_CRATE] << 14 ^ (uint32_t)song.g[G_DRLVL] << 21) * 16777619u;   /* FX: DECAY TIME RATE TONE */
    for (i = 0; i < 8u; i++)                                 /* the pop-ups' others, and which pop-up is open */
        h = (h ^ (uint32_t)song.g[DA_GID2[i]]) * 16777619u;
    h = (h ^ (uint32_t)song.g[G_SYNC]) * 16777619u;          /* (GATED's KEY) */
    h = (h ^ (uint32_t)da_pj_slot ^ (uint32_t)da_pj_arm << 3 ^ (uint32_t)proj_cur << 8) * 16777619u;   /* (v0.9.8 PROJECTS) */
    h = (h ^ (uint32_t)da_eq ^ (uint32_t)da_eq_row << 1 ^ (uint32_t)da_mx << 2 ^ (uint32_t)da_mx_row << 3 ^
         (uint32_t)duo_mix.mute << 8 ^ (uint32_t)duo_mix.solo << 12) * 16777619u;   /* (v0.9.9 EQ, MIXER) */
    for (i = 0; i < 8u; i++)
        h = (h ^ duo_mix.eq[i]) * 16777619u;
    if (da_mx)
        for (i = 0; i < NTRK; i++)
            h = (h ^ (uint32_t)da_mx_m[i] ^ (uint32_t)(trk[i].p[P_LEVEL] & 127) << 8 ^ (uint32_t)(trk[i].p[P_PAN] & 127) << 16) * 16777619u;
    h = (h ^ (uint32_t)da_clip_on ^ (uint32_t)((int32_t)(da_cp_until - fm1_ms) > 0) << 1) * 16777619u;   /* (v0.9.7: the overlay's copy line) */
    for (i = 0; da_cp_msg[i]; i++)
        h = (h ^ (uint8_t)da_cp_msg[i]) * 16777619u;
    h = (h ^ pnl_fx) * 16777619u;
    h = (h ^ da_sv_slot ^ (uint32_t)da_sv_pos << 8 ^ (uint32_t)t->user << 16 ^ (uint32_t)da_msg_on() << 24) * 16777619u;
    for (i = 0; i < 12u; i++)
        h = (h ^ (uint8_t)da_sv_name[i]) * 16777619u;
    h = (h ^ da_sq ^ (uint32_t)da_sq_rec << 2 ^ (uint32_t)da_sq_cur << 3 ^ (uint32_t)song.playing << 8 ^
         (uint32_t)(song.playing ? t->seq_idx : 0u) << 9 ^ (uint32_t)da_sq_blink() << 16 ^ (uint32_t)da_sq_step << 17 ^
         (uint32_t)da_su_row << 22) * 16777619u;
    for (i = 0; i < NTRK; i++)                              /* (v0.9.0) every track's pattern, the one playing, its transposition */
        h = (h ^ duo_pat[i] ^ (uint32_t)duo_pat_play[i] << 3 ^ (uint32_t)(uint8_t)duo_trn[i] << 6) * 16777619u;
    h = (h ^ (uint32_t)duo_trn_keys << 10 ^ (uint32_t)duo_trn_latch << 11 ^ (uint32_t)song.sel << 12 ^ (uint32_t)duo_mute << 14 ^ (uint32_t)duo_solo << 27 ^
         (uint32_t)duo_song_on << 18 ^ (uint32_t)da_hm << 19 ^ (uint32_t)da_sg_row << 21 ^ (uint32_t)duo_song.row << 26) * 16777619u;
    if (da_sq == 3u || da_hm) {                             /* the SONG page, the TRACKS overlay: the sections and the names */
        h = (h ^ chain_config.count ^ (uint32_t)duo_song.left << 8 ^ (uint32_t)da_sg_col << 16) * 16777619u;
        for (i = 0; i < CHAIN_ROWS; i++)
            h = (h ^ chain_config.row[i].repeat ^ (uint32_t)chain_config.row[i].slot[0] << 5 ^ (uint32_t)chain_config.row[i].slot[1] << 8 ^
                 (uint32_t)chain_config.row[i].slot[2] << 11 ^ (uint32_t)chain_config.row[i].slot[3] << 14) * 16777619u;
        for (i = 0; i < NTRK; i++)
            h = (h ^ (uint32_t)trk[i].p[P_E7] ^ (uint32_t)trk[i].user << 8 ^ (uint32_t)trk[i].p[P_LEVEL] << 16) * 16777619u;
    }
    {
        const step_t *p = da_pat();
        for (i = 0; i < 16u; i++)
            h = (h ^ (uint32_t)p[i].n ^ (uint32_t)p[i].note[0] << 2 ^ (uint32_t)p[i].time << 10 ^ (uint32_t)p[i].flags << 12) *
                16777619u;
    }
    h = (h ^ da_batt()) * 16777619u;                         /* the battery icon */
    if (da_gl == 5u) {                                       /* GLO > SYSTEM: its numbers, twice a second */
        static uint32_t sy_ms, sy;
        if ((uint32_t)(fm1_ms - sy_ms) >= 500u) {
            sy = da_sys_load() ^ da_sys_peak() << 8 ^ da_sys_late() << 16 ^ da_sys_shed() << 26;
            sy_ms = fm1_ms;
        }
        h = (h ^ sy ^ da_sys.boot << 30) * 16777619u;
    }
    if (da_kind(da_page) == DAK_ENV) {                       /* the CONTOUR's playhead, ~30 times a second */
        static uint32_t ph_ms, ph;
        if ((uint32_t)(fm1_ms - ph_ms) >= 33u) {
            int32_t hx = 0, hy = 0;
            ph = da_env_pos(da_page, &hx, &hy) ? 1u | (uint32_t)hx << 1 | (uint32_t)hy << 10 : 0u;
            ph_ms = fm1_ms;
        }
        h = (h ^ ph) * 16777619u;
    }
    return (h ^ t->preset) * 16777619u;
}

static void da_splash(void);
static void da_draw(void)
{
    uint32_t sig = da_signature(), band;
    if (sig == da_sig_prev && !ui.force) {
        if (da_gl == 4u && (uint32_t)(fm1_ms - da_sc_ms) >= 33u)
            da_scope_trace();                             /* SCOPE: the trace alone, ~30 frames a second */
        return;
    }
    da_sig_prev = sig;
    ui.force = 0;
    pnl_force_page = (int8_t)da_page;
    if (da_gl == 3u) {                                    /* ABOUT: the splash, the version bottom right */
        da_splash();
        return;
    }
    for (band = 0; band < 2u; band++) {
        cv_begin(240, 120, DA_PANEL);
        cv_oy = -(int32_t)band * 120;
        cv_cy0 = 0;
        da_scene();
        cv_oy = 0;
        cv_blit(0, band * 120u);
    }
    if (da_gl == 4u)
        da_scope_trace();                                 /* (over the frame da_scene drew) */
}

#include "duo_splash.h"
/* the picture (assets/duo-splash.png, tools/gen_duo_splash.py: run-length coded), the version bottom right: power-on (3 s,
 * main.c) and ABOUT */
static void da_splash(void)
{
    uint32_t band, x, y, r = 0, left = 0;
    uint16_t c = 0;
    for (band = 0; band < 2u; band++) {
        cv_begin(240, 120, 0);
        cv_oy = -(int32_t)band * 120;
        for (y = band * 120u; y < band * 120u + 120u; y++)
            for (x = 0; x < 240u; x++) {
                if (!left && r < sizeof DUO_SPLASH) {     /* (the runs go on across the bands) */
                    c = DUO_SPLASH_PAL[DUO_SPLASH[r] & 15u];
                    left = (uint32_t)(DUO_SPLASH[r++] >> 4) + 1u;
                }
                if (left)
                    left--;
                cv_pset((int32_t)x, (int32_t)y, c);
            }
        cv_text_on(232 - text_w(&AF_S, DUO_VERSION), 220, &AF_S, DUO_VERSION, DA_MU, 0);
        cv_oy = 0;
        cv_blit(0, band * 120u);
    }
}

/* ---------------------------------------------------------- control --- */
static void da_goto(uint32_t pg)
{
    da_page = (uint8_t)(pg % DA_NP);
    da_cfg_save();                                        /* (the FX page's globals) */
}
/* HOME: the first screen, CTRL; the pop-ups close. A preset change does the same (da_input) */
static void da_home(void)
{
    da_sv = 0;
    da_ar = 0;
    da_sq = 0;
    da_sq_rec = 0;
    da_gl_close();
    da_goto(0);
}

/* SELECT: one control on; past a page's last control the next page's first (the other way: the last) */
static uint32_t da_sel_place(uint32_t pg, uint32_t k) { (void)pg; return k; }
static uint32_t da_sel_index(uint32_t pg, uint32_t place) { (void)pg; return place; }
static void da_select(int32_t s)
{
    uint32_t pg = da_page, n = pnl_count(pg);
    int32_t c = (int32_t)da_sel_index(pg, pnl_curi(pg)) + (s > 0 ? 1 : -1);
    if (c < 0) {
        da_page = (uint8_t)((pg + DA_NP - 1u) % DA_NP);
        pnl_cur[da_page] = (uint8_t)da_sel_place(da_page, pnl_count(da_page) - 1u);
    } else if (c >= (int32_t)n) {
        da_page = (uint8_t)((pg + 1u) % DA_NP);
        pnl_cur[da_page] = (uint8_t)da_sel_place(da_page, 0);
    } else {
        pnl_cur[pg] = (uint8_t)da_sel_place(pg, (uint32_t)c);
    }
}

/* factory sound n was just loaded into track t: what its preset_t does not carry (eng_duo.c DUO_ARPX): the arpeggiator
 * (MODE RATE OCT GATE; off for most) and the mode a tap of ARP turns on. Also the Program Change's way in (ui.c midi_pc_load) */
static void da_factory_extras(track_t *t, uint32_t n)
{
    const uint8_t *ax;
    if (n >= DUO_NFACTORY)
        return;
    if (n == 10u && t == TSEL) {                          /* H11 SEQ BASS: its line, into the pattern edited if it is empty */
        static const uint8_t NT[16] = {36, 36, 48, 36, 0, 36, 46, 48, 36, 0, 43, 36, 0, 39, 41, 36};
        static const uint8_t FL[16] = {SF_ACCENT, 0, 0, 0, 0, SF_ACCENT, SF_SLIDE, 0, SF_ACCENT, 0, 0, 1u << SF_RATCH_SH, 0,
                                       SF_ACCENT, SF_SLIDE, 0};
        step_t *p = da_pat();
        uint32_t i, any = 0;
        for (i = 0; i < DUO_PATLEN; i++)
            any |= p[i].n;
        if (!any) {
            for (i = 0; i < DUO_PATLEN; i++) {
                memset(&p[i], 0, sizeof p[i]);
                p[i].note[0] = NT[i] ? NT[i] : (i == 9u ? 36u : 0u);
                p[i].n = (uint8_t)(p[i].note[0] != 0u);
                p[i].time = (uint8_t)(i == 9u ? ST_TIE : NT[i] ? ST_NOTE : ST_REST);
                p[i].flags = FL[i];
                p[i].vel = 100;
            }
            t->p[P_SLEN] = 16;
            t->p[P_SGATE] = 58;
        }
    }
    ax = DUO_ARPX[n];
    t->p[P_AMODE] = ax[0];
    t->p[P_ARATE] = ax[1];
    t->p[P_AOCT] = ax[2];
    t->p[P_AGATE] = ax[3];
    t->p[P_AHOLD] = 0;
    t->p[P_LRATE] = ax[4];                                /* (CLOCK LFO: the arpeggio's tempo too) */
    if (t == TSEL)
        da_ar_last = ax[0] ? ax[0] : 1u;                  /* the mode a tap of ARP turns on: the sound's, else UP */
    if (n == 11u)                                         /* H12 UNISON LEAD: the 106's POLY 1 + 2 */
        t->p[P_VOICE] = V_UNISON;
    t->p[P_LTRIG] = 1;                                    /* (the 106's LFO runs free; its DELAY is the patch's) */
}

/* PRESETS: the previous / next sound of the list (factory D1..D12, then the saved ones), round; in the SAVE dialog the slot */
static void da_preset(int32_t s)
{
    track_t *t = TSEL;
    uint32_t nu = da_nuser(), nf = DUO_NFACTORY, n = nf + nu, cur, nx;
    if (da_sv == 2u) {                                    /* PROJECTS: P1..P4 */
        da_pj_slot = (uint8_t)((da_pj_slot + 4u + (s > 0 ? 1u : 3u)) % 4u);
        da_pj_fill();
        return;
    }
    if (da_sv) {
        da_sv_slot = (uint8_t)((da_sv_slot + UP_SLOTS + (s > 0 ? 1u : UP_SLOTS - 1u)) % UP_SLOTS);
        da_sv_fill();
        return;
    }
    cur = da_on_user() ? nf + da_user_rank((uint32_t)t->user - 1u)
                       : (duo_fac(t->p[P_E7]) >= 0 ? (uint32_t)duo_fac(t->p[P_E7]) : da_dbase % DUO_NFACTORY);   /* (OWN: on from the sound it came from) */
    nx = (cur + (s > 0 ? 1u : n - 1u)) % n;
    if (nx < nf) {
        t->user = 0;
        if (t->eng_req != ENGI_DUO)
            set_engine_of(t, ENGI_DUO);
        apply_preset_to(t, nx);
        t->p[P_E7] = (int16_t)duo_slot_of(nx);
        da_factory_extras(t, nx);                         /* its arpeggiator */
    } else {
        up_load(da_user_nth(nx - nf));
    }
}

/* a page button: the tap opens it */
/* the delay pop-up's TAP TEMPO (the SCL button): the time between two taps is the delay TIME (taps further apart than 1.4 s start again) */
static uint32_t da_tap_t;
static void da_tap(void)
{
    uint32_t now = fm1_ms, dt = now - da_tap_t;
    da_tap_t = now;
    if (dt >= 100u && dt <= 1400u) {
        int32_t v, best = 0, bd = 1 << 30;
        for (v = 0; v < 128; v++) {                       /* the TIME knob value whose milliseconds are the nearest */
            int32_t d = dly_ms(v) - (int32_t)dt;
            d = d < 0 ? -d : d;
            if (d < bd) {
                bd = d;
                best = v;
            }
        }
        song.g[G_DRREV] = (int16_t)best;
        pnl_gdirty = 1;
    }
}

/* (v0.9.0) track k selected: the pages, the knobs, the keys, SAVE and PRESETS on it; its sound shown without the preset
 * pop-up (the overlay says it) */
static void da_trk_select(uint32_t k)
{
    const track_t *t;
    int32_t sl;
    if ((song.sel & 3u) == k)
        return;
    song.sel = (uint8_t)k;
    t = TSEL;
    sl = t->p[P_E7];
    da_last_sl = (int16_t)(duo_fac(sl) >= 0 ? sl : -1);
    if (duo_fac(sl) >= 0)
        da_dbase = (uint8_t)duo_fac(sl);
    da_last_user = (uint8_t)(da_on_user() ? t->user : 0u);
    da_sq_rec = 0;
    da_sq_step = 0;
    da_pp_until = 0;                                      /* (a preset pop-up of the other track's: gone) */
    ui.force = 1;
}
/* the keys pressed while HOME is held: F G A B (keys 0 2 4 6 from the lowest F) select track 1..4, C D E F (7 9 11 12)
 * mute or unmute its sequence (the keys still play it) */
/* (v0.9.1) a pattern asked for live (HOME + D E F G): on the selected track, from its next start (at once when stopped).
 * During a song: PATTERN mode from here, each track going on with the pattern it plays (a section's "-": muted) */
static void da_live_pattern(uint32_t p)
{
    uint32_t j;
    if (duo_song_on) {
        for (j = 0; j < NTRK; j++) {
            if (duo_pat_play[j] < 4u)
                duo_pat[j] = duo_pat_play[j];
            else if (song.playing && duo_song_live())
                duo_mute |= (uint8_t)(1u << j);
        }
        duo_song_on = 0;
    }
    duo_pat[da_k()] = (uint8_t)(p & 3u);
}
/* the keys pressed while HOME is held, four groups of the 16 white keys from the lowest F (v0.9.1): F G A B select track
 * 1..4; C D E F mute or unmute its sequence (the keys still play it); G A B C solo it (any soloed: the others silent);
 * D E F G the selected track's pattern A..D (da_live_pattern) */
static void da_home_keys(uint32_t e)
{
    static const uint8_t WK[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
    uint32_t i, g, n;
    for (i = 0; i < 16u; i++) {
        if (!((e >> WK[i]) & 1u))
            continue;
        g = i >> 2;
        n = i & 3u;
        da_hm = 3;
        if (g == 0u)
            da_trk_select(n);
        else if (g == 3u)
            da_live_pattern(n);
        else {
            uint8_t before = 0;
            uint32_t k;
            for (k = 0; k < NTRK; k++)
                before |= (uint8_t)(duo_silenced(k) << k);
            if (g == 1u)
                duo_mute ^= (uint8_t)(1u << n);
            else
                duo_solo ^= (uint8_t)(1u << n);
            for (k = 0; k < NTRK; k++)                  /* (the notes of a sequence just silenced let go) */
                if (duo_silenced(k) && !((before >> k) & 1u))
                    panic_req |= (uint8_t)(1u << k);
        }
        da_song_store();
    }
}

static void da_buttons(uint32_t pressed)
{
    static const uint8_t PG_BTN[5] = {B_LFO, B_EDIT, B_SCL, B_FX, B_ENV};   /* (GLO: global, ARP, SEQ, REC, PLAY: their own) */
    uint32_t i;
    {   /* HOME (v0.9.0): a tap, the first screen (CTRL), the pop-ups closed, as it is let go; held, the TRACKS overlay, the
         * keys a track's select and mute (da_home_keys) */
        uint32_t down = (fm1_in.buttons >> panel.btn[B_HOME]) & 1u;
        if ((pressed >> panel.btn[B_HOME]) & 1u) {
            da_hm = 1;
            da_hm_t = fm1_ms;
        }
        if (da_hm && down && da_hm == 1u && (uint32_t)(fm1_ms - da_hm_t) >= 250u)
            da_hm = 2;
        if (da_hm && down && (pressed & (1u << panel.btn[B_SAVE] | 1u << panel.btn[B_REC]))) {   /* (v0.9.7) copy, paste, undo */
            if ((pressed >> panel.btn[B_SAVE]) & 1u)
                da_copy_paste();
            else
                da_paste_undo();
            da_hm = 3;
            return;
        }
        if (da_hm && !down) {
            uint32_t tap = da_hm == 1u;
            da_hm = 0;
            da_clip_on = 0;
            if (tap) {                                    /* (v0.9.9) a second tap on CTRL: the MIXER; there, HOME closes it */
                if (da_mx)
                    da_mx = 0;
                else if (da_page == 0u && !da_sv && !da_ar && !da_sq && !da_gl && !pnl_fx && !da_eq) {
                    da_mx = 1;
                    return;
                }
                da_home();
                return;
            }
        }
    }
    if ((pressed >> panel.btn[B_GLO]) & 1u) {             /* GLO: the global pop-up; inside a list, one level back */
        da_sv = 0;
        da_ar = 0;
        da_sq = 0;
        da_sq_rec = 0;
        if (!da_gl)
            da_gl = 1;
        else if (da_gl > 1u)
            da_gl = 1;
        else
            da_gl_close();
        return;
    }
    {   /* ARP: a tap turns the arpeggiator on / off (the button lights); held, HOLD on / off. The pop-up shows it */
        uint32_t down = (fm1_in.buttons >> panel.btn[B_ARP]) & 1u;
        if ((pressed >> panel.btn[B_ARP]) & 1u) {
            da_arp_down = 1;
            da_arp_done = 0;
            da_arp_t0 = fm1_ms;
        }
        if (da_arp_down) {
            if (!down) {
                da_arp_down = 0;
                if (!da_arp_done) {                           /* the tap */
                    track_t *t = TSEL;
                    if (t->p[P_AMODE]) {
                        da_ar_last = (uint8_t)t->p[P_AMODE];
                        t->p[P_AMODE] = 0;
                    } else {
                        t->p[P_AMODE] = da_ar_last ? da_ar_last : 1;
                    }
                    da_arp_show();
                }
            } else if (!da_arp_done && (uint32_t)(fm1_ms - da_arp_t0) >= 450u) {   /* the hold */
                da_arp_done = 1;
                TSEL->p[P_AHOLD] = (int16_t)!TSEL->p[P_AHOLD];
                da_arp_show();
            }
        }
    }
    if ((pressed >> panel.btn[B_REC]) & 1u) {             /* REC: the next notes go into the SEQ slots (it lights) */
        da_sq_rec = (uint8_t)!da_sq_rec;
        if (da_sq_rec) {
            da_sq_cur = 0;
            da_sq_fresh = 1;
            da_sv = 0;
            da_ar = 0;
            da_gl_close();
            da_sq = 1;
        }
    }
    if ((pressed >> panel.btn[B_PLAY]) & 1u)              /* PLAY / STOP the sequence */
        transport_req = (song.playing || transport_req == 1u) ? 2u : 1u;
    if ((pressed >> panel.btn[B_SEQ]) & 1u) {             /* SEQ: the sequencer pop-up */
        da_sv = 0;
        da_ar = 0;
        da_gl_close();
        da_sq = (uint8_t)!da_sq;
        if (!da_sq)
            da_sq_rec = 0;
    }
    if (da_sv && ((pressed >> panel.btn[B_EDIT]) & 1u)) {  /* (v0.9.8) the SAVE dialog: EDIT, PROJECTS; there, EDIT loads */
        if (da_sv == 2u)
            da_pj_load();
        else
            da_pj_open();
        return;
    }
    if ((pressed >> panel.btn[B_SAVE]) & 1u) {            /* SAVE: open the dialog; again: write */
        da_ar = 0;
        da_sq = 0;
        da_sq_rec = 0;
        da_gl_close();
        if (da_sv == 2u)
            da_pj_save();
        else if (da_sv)
            da_sv_do();
        else
            da_sv_open();
        return;
    }
    if (da_sq && ((pressed >> panel.btn[B_EDIT]) & 1u)) {   /* SEQ open: EDIT goes STEPS, SETUP, SONG (v0.9.0), STEPS */
        da_sq = (uint8_t)(da_sq % 3u + 1u);
        da_sq_rec = 0;
        pressed &= ~(1u << panel.btn[B_EDIT]);
    }
    if (pnl_fx == 2u && ((pressed >> panel.btn[B_SCL]) & 1u)) {   /* the delay pop-up: SCL taps the tempo, it does not leave */
        da_tap();
        pressed &= ~(1u << panel.btn[B_SCL]);
    }
    for (i = 0; i < 5u; i++)
        if ((pressed >> panel.btn[PG_BTN[i]]) & 1u) {
            if (PG_BTN[i] == B_FX && da_page == PNL_FXPG) {   /* FX again: round the four pop-ups and the EQ (v0.9.9), then back */
                da_sv = 0;
                da_ar = 0;
                da_sq = 0;
                da_sq_rec = 0;
                da_gl_close();
                if (da_eq)
                    da_eq = 0, pnl_fx = 0;
                else if (pnl_fx == 4u)
                    pnl_fx = 0, da_eq = 1;
                else
                    pnl_fx = (uint8_t)(pnl_fx + 1u);
                if (!pnl_fx && !da_eq)
                    da_cfg_save();
                continue;
            }
            pnl_fx = 0;
            da_eq = 0;                                    /* (v0.9.9) */
            da_mx = 0;
            da_sv = 0;                                    /* a page button cancels the dialog */
            da_ar = 0;
            da_sq = 0;
            da_sq_rec = 0;
            da_gl_close();
            {                                             /* LFO: CTRL / LFO, SCL: DCO / HPF, EDIT: VCF, ENV: ENV, FX */
                uint32_t pk = da_kind(da_page), to;
                switch (PG_BTN[i]) {
                case B_LFO: to = pk == DAK_CTRL ? DAK_LFO : DAK_CTRL; break;
                case B_EDIT: to = DAK_FILT; break;
                case B_SCL: to = pk == DAK_DCO ? DAK_HPF : DAK_DCO; break;
                case B_FX: to = PNL_FXPG; break;
                default: to = DAK_ENV; break;
                }
                da_goto(to);
            }
        }
    if ((pressed >> panel.btn[B_OCTDN]) & 1u)
        song.octave = song.octave > -3 ? song.octave - 1 : song.octave;
    if ((pressed >> panel.btn[B_OCTUP]) & 1u)
        song.octave = song.octave < 3 ? song.octave + 1 : song.octave;
}

/* the instrument is MONO, like the one it follows (one voice: a new key retriggers the envelopes and glides by GLIDE,
 * the lowest key wins), or POLY (CTRL's VOICES: 2 voices, v0.5.2; 12 before); it is part of the preset (P_VOICE is in its record).
 * Whatever else a patch or a record says (LEGATO, UNISON, a factory patch's own) plays MONO */
static void da_mono(void)
{
    uint32_t i;
    for (i = 0; i < NTRK; i++) {
        if (trk[i].p[P_VOICE] != V_POLY && trk[i].p[P_VOICE] != V_UNISON)   /* (HERA: UNISON too, the 106's POLY 1 + 2) */
            trk[i].p[P_VOICE] = V_MONO;
        trk[i].p[P_PRIO] = 1;
    }
}

static void da_input(void)
{
    uint32_t pressed = fm1_input_edges(0), k, ne;
    int32_t s;
    ne = fm1_input_note_edges();
    kb_mask = 1u << panel.btn[B_HOME];                      /* (v0.9.0) HOME held: the keys are its (seq.c: none sounds) */
    midi_take();                                            /* MIDI IN notes */
    midi_pc_poll();                                         /* Program Change: a patch */
    settings_later_poll();
    if (TSEL->eng_req != ENGI_DUO) {                        /* (another engine's autosave): the instrument is DUO, D1 */
        set_engine_of(TSEL, ENGI_DUO);
        apply_preset_to(TSEL, 0);
        da_factory_extras(TSEL, 0);
    }
    song.sel &= 3u;                                         /* (v0.9.0: any of the four; before, always track 1) */
    da_clk_apply();                                         /* (a load may have brought another G_CLOCK) */
    da_mono();
    pnl_force_page = (int8_t)da_page;
    da_buttons(pressed);
    if (da_hm && ne)
        da_home_keys(ne);
    if ((s = panel_enc(EN_PRESET)) != 0 && !da_gl)
        da_preset(s);
    if (da_track_preset())                                  /* a new preset (the knob, a Program Change, a saved one): HOME */
        da_home();
    da_cc_poll();                                         /* the CCs the MIDI inputs brought */
    duo_eq_update();                                      /* (v0.9.9) the EQ's knobs into its coefficients (fx.c) */
    if (da_gl || da_sq || da_ar || da_sv || da_page != PNL_FXPG)
        pnl_fx = da_eq = 0;                               /* the FX pop-up lives on the FX page alone, under no other dialog */
    if (da_gl || da_sq || da_ar || da_sv || da_page != 0u)
        da_mx = 0;                                        /* the MIXER: on CTRL, under no other dialog */
    if (da_eq) {                                          /* (v0.9.9) the EQ: K1..K4 the row SELECT picks */
        if ((s = panel_enc(EN_SELECT)) != 0)
            da_eq_row ^= 1u;
        (void)panel_enc(EN_ALGO);
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0) {
                uint8_t *v = &duo_mix.eq[da_eq_row * 4u + k];
                *v = (uint8_t)clamp((int32_t)*v + s, 0, 127);
            }
        return;
    }
    if (da_mx) {                                          /* (v0.9.9) the MIXER: K1..K4 tracks 1..4, on the row SELECT picks */
        da_mx_meters();
        if ((s = panel_enc(EN_SELECT)) != 0)
            da_mx_row = (uint8_t)((da_mx_row + (s > 0 ? 1u : 3u)) & 3u);
        (void)panel_enc(EN_ALGO);
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0) {
                track_t *t = &trk[k];
                uint8_t bit = (uint8_t)(1u << k);
                if (da_mx_row == 0u)
                    t->p[P_LEVEL] = (int16_t)clamp(t->p[P_LEVEL] + s, 0, 127);
                else if (da_mx_row == 1u)
                    t->p[P_PAN] = (int16_t)clamp(t->p[P_PAN] + s, -64, 63);
                else {
                    uint8_t *m = da_mx_row == 2u ? &duo_mix.mute : &duo_mix.solo;
                    *m = (uint8_t)(s > 0 ? *m | bit : *m & ~bit);
                }
            }                                             /* (kept by the autosave: project.c hashes them) */
        return;
    }
    if (pnl_fx) {                                         /* an FX pop-up: K1..K4 its four knobs, SELECT / ALGO as on a page */
        uint32_t pg = PNL_FXPG + pnl_fx;
        pnl_force_page = (int8_t)pg;
        uint32_t nf = da_fx_n();
        pnl_cur[pg] = (uint8_t)(pnl_cur[pg] % nf);     /* (KEY gone with GATED: back to the knobs) */
        if ((s = panel_enc(EN_SELECT)) != 0)
            pnl_cur[pg] = (uint8_t)((pnl_cur[pg] + nf + (s > 0 ? 1u : nf - 1u)) % nf);
        if ((s = panel_enc(EN_ALGO)) != 0)
            pnl_turn(pg, pnl_cur[pg] % nf, s, EN_ALGO);
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0) {
                pnl_turn(pg, k, s, EN_K1 + k);
                pnl_cur[pg] = (uint8_t)k;
            }
        return;
    }
    if (da_gl) {                                          /* the GLO pop-up (the page's knobs wait; under SCOPE they turn
                                                           * the page's four, to watch what they do) */
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0 && da_gl == 4u) {
                pnl_force_page = (int8_t)da_page;
                pnl_knob(k, s);
                pnl_cur[da_page] = (uint8_t)k;
            }
        (void)panel_enc(EN_PRESET);
        if (da_gl == 1u) {
            if ((s = panel_enc(EN_SELECT)) != 0)
                da_gl_row = (uint8_t)((da_gl_row + DA_GL_N + (s > 0 ? 1u : DA_GL_N - 1u)) % DA_GL_N);
            if ((s = panel_enc(EN_ALGO)) != 0) {
                if (da_gl_row == 0u) {
                    static const uint8_t SRC[3] = {0, 1, 3};
                    int32_t d = (fm_midi_src == 3u ? 2 : (int32_t)(fm_midi_src & 1u)) + (s > 0 ? 1 : -1);
                    fm_midi_src = SRC[clamp(d, 0, 2)];
                    panic_req |= 1u;                       /* a note of the source left must not hang */
                    da_cfg_dirty = 1;
                } else if (da_gl_row == 1u) {
                    fm_midi_ch = (uint8_t)clamp((int32_t)fm_midi_ch + (s > 0 ? 1 : -1), 0, 16);
                    panic_req |= 1u;
                    da_cfg_dirty = 1;
                } else if (da_gl_row == 3u) {
                    uint32_t ch;
                    fm_bend_mode = (uint8_t)clamp((int32_t)fm_bend_mode + (s > 0 ? 1 : -1), 0, 3);
                    for (ch = 0; ch < 16u; ch++)           /* the bend held now follows the new range */
                        midi_expression_channel(ch);
                    da_cfg_dirty = 1;
                } else if (da_gl_row == 4u) {
                    da_usb_fixed(s > 0);
                    da_cfg_dirty = 1;
                } else
                    da_gl = da_gl_row == 2u ? 2u : da_gl_row == 5u ? 4u : da_gl_row == 6u ? 5u : 3u;
            }
        } else if (da_gl == 2u) {
            if ((s = panel_enc(EN_SELECT)) != 0)
                da_cc_i = (uint8_t)((da_cc_i + DA_NCC + (s > 0 ? 1u : DA_NCC - 1u)) % DA_NCC);
            if ((s = panel_enc(EN_ALGO)) != 0) {
                int32_t c = da_cc[da_cc_i], n;
                for (n = 0; n < 121; n++) {                /* the next valid CC, round through 0 = none */
                    c = (c + 121 + (s > 0 ? 1 : 120)) % 121;
                    if (da_cc_valid((uint32_t)c))
                        break;
                }
                da_cc[da_cc_i] = (uint8_t)c;
                da_cfg_dirty = 1;
            }
        } else if (da_gl == 5u) {                           /* SYSTEM: ALGORITHM resets the counters, SELECT goes back */
            if (panel_enc(EN_ALGO) != 0)
                da_sys_reset();
            if (panel_enc(EN_SELECT) != 0)
                da_gl = 1;
        } else {                                            /* ABOUT, SCOPE: either encoder goes back */
            if (panel_enc(EN_SELECT) != 0 || panel_enc(EN_ALGO) != 0)
                da_gl = 1;
        }
        return;
    }
    if (da_sq == 3u) {                                    /* SEQ > SONG: SELECT a line, KNOB 1..4 the patterns, ALGORITHM x */
        uint32_t rows = chain_config.count < CHAIN_ROWS ? chain_config.count + 1u : chain_config.count;
        if ((s = panel_enc(EN_SELECT)) != 0)
            da_sg_row = (uint8_t)clamp((int32_t)da_sg_row + (s > 0 ? 1 : -1), 0, (int32_t)rows);
        if ((s = panel_enc(EN_ALGO)) != 0)
            da_song_turn(4, s);
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0 && da_sg_row)
                da_song_turn(k, s);
        return;
    }
    if (da_sq == 2u) {                                    /* SEQ > SETUP: SELECT a line, ALGORITHM its value */
        if ((s = panel_enc(EN_SELECT)) != 0)
            da_su_row = (uint8_t)((da_su_row + DA_SU_N + (s > 0 ? 1u : DA_SU_N - 1u)) % DA_SU_N);
        if ((s = panel_enc(EN_ALGO)) != 0)
            da_su_turn(da_su_row, s);
        for (k = 0; k < 4u; k++)
            (void)panel_enc(EN_K1 + k);
        return;
    }
    if (da_sq) {                                          /* SEQ > STEPS: SELECT the step, KNOB 1..4 and ALGORITHM edit it */
        if ((s = panel_enc(EN_SELECT)) != 0)
            da_sq_step = (uint8_t)(((int32_t)da_sq_step + 16 * 4 + clamp(s, -16, 16)) % 16);
        if ((s = panel_enc(EN_ALGO)) != 0)
            da_step_turn(4, s);
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0)
                da_step_turn(k, s);
        return;
    }
    if (da_ar) {                                          /* the ARP pop-up */
        if (da_ar_until && (int32_t)(fm1_ms - da_ar_until) >= 0 && !da_arp_down)
            da_ar = 0;                                    /* a few seconds without a touch: it closes */
        if ((s = panel_enc(EN_SELECT)) != 0) {
            da_ar_until = fm1_ms + 4000u;
        }
        if (!da_ar)
            return;
        if (s)
            da_ar_row = (uint8_t)((da_ar_row + DA_AR_ROWS + (s > 0 ? 1u : DA_AR_ROWS - 1u)) % DA_AR_ROWS);
        if ((s = panel_enc(EN_ALGO)) != 0) {
            da_ar_turn(da_ar_row, s);
            da_ar_until = fm1_ms + 4000u;
        }
        for (k = 0; k < 4u; k++)
            if ((s = panel_enc(EN_K1 + k)) != 0) {
                da_ar_until = fm1_ms + 4000u;
                da_ar_turn(k, s);
                da_ar_row = (uint8_t)k;
            }
        return;
    }
    if (da_sv) {                                          /* the SAVE dialog: name editing; the knobs wait */
        if ((s = panel_enc(EN_SELECT)) != 0)
            da_sv_pos = (uint8_t)((da_sv_pos + 12u + (s > 0 ? 1u : 11u)) % 12u);
        if ((s = panel_enc(EN_ALGO)) != 0) {
            char *c = &da_sv_name[da_sv_pos];
            uint32_t i, n = (uint32_t)sizeof DA_CH - 1u, at = 0;
            for (i = 0; i < da_sv_pos; i++)               /* a short name: pad with blanks up to the cursor */
                if (!da_sv_name[i])
                    da_sv_name[i] = ' ';
            if (!*c)
                *c = ' ';
            for (i = 0; i < n; i++)
                if (DA_CH[i] == *c)
                    at = i;
            *c = DA_CH[(at + n + (s > 0 ? 1u : n - 1u)) % n];
            if (!da_sv_name[da_sv_pos + 1u] && da_sv_pos < 11u)
                da_sv_name[da_sv_pos + 1u] = 0;
        }
        for (k = 0; k < 4u; k++)
            (void)panel_enc(EN_K1 + k);
        return;
    }
    if ((s = panel_enc(EN_SELECT)) != 0)
        da_select(s);
    pnl_force_page = (int8_t)da_page;
    if ((s = panel_enc(EN_ALGO)) != 0)
        pnl_algo(s);
    for (k = 0; k < 4u; k++)
        if ((s = panel_enc(EN_K1 + k)) != 0) {
            pnl_force_page = (int8_t)da_page;
            pnl_knob(k, s);
            pnl_cur[da_page] = (uint8_t)k;                  /* the highlight follows the knob last turned */
        }
}

static void da_leds(void)
{
    uint8_t nl[FM1_NCOL] = {0}, nd[FM1_NCOL] = {0}, nb[FM1_NCOL] = {0}, nm[FM1_NCOL] = {0};
    uint32_t k, c;
    static uint8_t ready;
    if (idle_leds() || fm1_led_anim_on())
        return;
    if (!ready) {
        led_pos_init();
        ready = 1;
    }
    for (k = 0; k < NB; k++)
        led_put(nd, panel.btn[k], 1);                       /* every button's glow */
    {
        static const uint8_t PG_LED[7] = {B_LFO, B_LFO, B_SCL, B_SCL, B_EDIT, B_ENV, B_FX};
        led_put(nl, panel.btn[PG_LED[da_page % 7u]], 1);    /* the page's button */
        led_put(nl, panel.btn[B_HOME], da_page == 0u);        /* CTRL is HOME's: both light */
    }
    led_put(nl, panel.btn[B_ARP], TSEL->p[P_AMODE] != 0);
    led_put(nl, panel.btn[B_SEQ], da_sq != 0u);
    led_put(nl, panel.btn[B_REC], da_sq_rec != 0u);
    led_put(nl, panel.btn[B_PLAY], song.playing != 0u);
    led_put(nl, panel.btn[B_SAVE], da_sv || (da_hm >= 2u && da_clip_on));   /* (the overlay: a pattern copied) */
    led_put(nl, panel.btn[B_GLO], da_gl != 0u);
    led_put(nl, panel.btn[B_OCTDN], song.octave < 0);
    led_put(nl, panel.btn[B_OCTUP], song.octave > 0);
    if (da_hm >= 2u) {                                      /* (v0.9.6) the TRACKS overlay up: its 16 keys alone (da_home_keys) */
        static const uint8_t WK[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
        uint32_t sl = song.sel & 3u, pp = duo_pat_play[sl], pq = duo_pat[sl];
        for (k = 0; k < 16u; k++) {
            uint32_t i = k & 3u, key = 14u + WK[k];
            int on = k < 4u ? i == sl && ((fm1_ms >> 8) & 1u) /* TRACK: the selected one flashes (~2 Hz) */
                   : k < 8u ? (int)((duo_mute >> i) & 1u)       /* MUTE, SOLO: lit while on */
                   : k < 12u ? (int)((duo_solo >> i) & 1u)
                   : (int)(i == pp);                            /* PATTERN: the selected track's, playing */
            int ask = k >= 12u && song.playing && i == pq && pq != pp && !duo_song_live();   /* (asked for: it breathes) */
            led_put(ask ? nb : on ? nl : nd, key, 1);          /* (the others glow: they do something) */
        }
    } else {
        c = fm1_in.notes | da_sound_keys();                 /* the keys held, and the notes sounding: arpeggio, sequence, MIDI */
        for (k = 0; k < 27u; k++)
            led_put(nl, 14u + k, (int)((c >> k) & 1u));
    }
    for (k = 0; k < FM1_NCOL; k++) {
        fm1_led_dim[k] = nd[k];
        fm1_led_breath[k] = nb[k];
        fm1_led_mid[k] = nm[k];
        fm1_led[k] = nl[k];
    }
}

/* power-on: four DUO tracks (v0.9.0), each its autosaved sound, or D1; track 1 selected. Before v0.9.0 tracks 2..4 were
 * reset to D1 and muted at every power-on (P_MUTE); now P_MUTE is never set (a sequence's mute is duo_mute: the keys still
 * play a muted track), so an autosave from then plays those three as it saved them: D1, its patterns empty */
static void da_init(void)
{
    uint32_t i;
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        if (t->eng_req != ENGI_DUO) {                     /* each keeps its autosaved DUO sound; another engine's: D1 */
            uint8_t keep = song.sel;
            set_engine_of(t, ENGI_DUO);
            t->eng_req = ENGI_DUO;
            t->engine = t->eng_req;
            t->user = 0;
            apply_preset_to(t, 0);
            t->p[P_E7] = 0;
            song.sel = (uint8_t)i;                        /* (da_factory_extras: the track's own pattern) */
            da_factory_extras(t, 0);
            song.sel = keep;
        }
        t->p[P_MUTE] = 0;
        da_dbase_t[i] = (uint8_t)(duo_fac(t->p[P_E7]) >= 0 ? duo_fac(t->p[P_E7]) : 0);
    }
    da_song_restore();
    song.sel = 0;
    da_cfg_load();
    da_primed = 0;
    da_last_sl = -2;
    da_last_user = 0;
    da_pp_until = 0;
    da_mono();
    da_page = 0;
    da_track_preset();                                      /* the sound loaded at power-on: shown, no pop-up */
    da_primed = 1;
    ui.force = 1;
}
#endif /* FELUCCA_DUO_ONLY */
