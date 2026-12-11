/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * HERA's panel (after DUO's): the pages of controls the app (duo_app.c) draws and Felucca's own UI shows (the EDIT family, a
 * HERA track only: its seven pages). Eleven pages: CTRL, LFO, DCO, HPF / VCA / CHORUS, VCF, ENV and FX, then the four FX
 * pop-ups (REVERB DELAY CHORUS DRIVE).
 * Each page has four knobs (KNOB 1..4 edit them directly) and, on some, extra controls (switches) that no knob reaches.
 * SELECT moves a cursor over every control of the page (the four knobs, then the extras; a knob picked lights its card),
 * ALGORITHM changes the control under the cursor (a switch: up = on, down = off).
 * Most controls are bytes of the track's HERA patch (eng_hera.c: SX_*): pnl_write writes them, the track's own patch from
 * then on (SLOT OWN), one undo per gesture. The rest are the track's parameters: GLIDE, LEVEL, the LFO RATE, the voices,
 * the FX sends; and the FX pop-ups' globals. Included by ui_graph.c after ui_fm6op.c. */
#ifndef FELUCCA_DUO_ONLY
#define FELUCCA_DUO_ONLY 0                    /* (the host tests of Felucca's whole UI) */
#endif
static void ml_knob(const track_t *t, uint32_t id);              /* (midi_learn.c) */
static uint8_t pnl_gdirty;                                        /* a global (FK_GLB) changed: duo_app.c saves it */
static uint8_t pnl_cur[16];                                       /* the cursor of each page: 0..3 the knobs, 4.. extras */

enum { FK_BYTE, FK_PAR, FK_SW, FK_NAME, FK_GLB, FK_VOICE, FK_EDIT, FK_RADIO };
/* FK_EDIT: a button that opens an FX pop-up (a = 0..3: REVERB DELAY CHORUS DRIVE); FK_VOICE: one of the VOICES buttons, b the
 * mode (0 MONO, 1 POLY, 2 UNISON); FK_RADIO: a button of a group, lit while byte a holds b & 127 (RANGE 16' 8' 4', CHORUS I II,
 * PWM LFO MAN, ...): pressed, it sets it; b & PNL_OFF: pressed again (ALGORITHM left), the group is off (0: CHORUS) */
#define PNL_OFF 0x80u
typedef struct {
    const char *lb;                                               /* card label (<= 9) */
    uint8_t kind, a, b;                                           /* a: byte index or param id; b: switch bit / names */
    uint8_t icon;
} pnlf_t;
enum { FN_HPF, FN_DRV };                                          /* FK_NAME's names: the HPF's four places; the DRIVE's TYPE */
#define PNL_NF 12u
static uint8_t pnl_fx;                                            /* the FX pop-up open (1..4: REVERB DELAY CHORUS DRIVE), 0 = none */
#define PNL_NPG 11u                                               /* the seven pages, then the four FX pop-ups' (PNL_FXPG + pnl_fx) */
#define PNL_FXPG 6u                                               /* the FX page */
typedef struct { const char *name; uint8_t n; pnlf_t f[PNL_NF]; } pnlp_t;
/* HERA's panel, after the 106's, left to right: CTRL (VOLUME and PORTA, the two knobs; TUNE and the bender's VCF depth; the
 * voices), LFO, DCO, HPF / VCA / CHORUS, VCF, ENV; then FX. Every other variable control is a fader, every switch a button with
 * its LED (duo_app.c draws them). The 106's controls are bytes of the patch (eng_hera.c HR_*), the rest the track's parameters.
 * A page's faders (and knobs) come first: KNOB 1..4 turn the first four */
static const pnlp_t PNL_PAGE[PNL_NPG] = {
    {"CONTROLLERS", 7, {{"VOLUME", FK_PAR, P_LEVEL, 0, ICON_LEVEL}, {"PORTA", FK_PAR, P_GLIDE, 0, ICON_GLIDE},
                        {"TUNE", FK_BYTE, HR_TUNE, 0, ICON_TUNE}, {"VCF BEND", FK_BYTE, HR_FBEND, 0, ICON_CUTOFF},
                        {"MONO", FK_VOICE, P_VOICE, 0, ICON_LEVEL}, {"POLY", FK_VOICE, P_VOICE, 1, ICON_LEVEL},
                        {"UNISON", FK_VOICE, P_VOICE, 2, ICON_LEVEL}}},
    {"LFO", 2, {{"RATE", FK_PAR, P_LRATE, 0, ICON_RATE}, {"DELAY", FK_BYTE, HR_LFOD, 0, ICON_ATTACK}}},
    {"DCO", 11, {{"LFO", FK_BYTE, HR_DLFO, 0, ICON_MOD}, {"PWM", FK_BYTE, HR_PWM, 0, ICON_WAVE},
                 {"SUB", FK_BYTE, HR_SUB, 0, ICON_LEVEL}, {"NOISE", FK_BYTE, HR_NOISE, 0, ICON_NOISE},
                 {"16'", FK_RADIO, HR_RANGE, 0, ICON_OCTAVE}, {"8'", FK_RADIO, HR_RANGE, 1, ICON_OCTAVE},
                 {"4'", FK_RADIO, HR_RANGE, 2, ICON_OCTAVE}, {"PULSE", FK_SW, HR_PULSE, 1, ICON_WAVE},
                 {"SAW", FK_SW, HR_SAW, 1, ICON_WAVE}, {"PWM LFO", FK_RADIO, HR_PWMM, 0, ICON_MOD},
                 {"PWM MAN", FK_RADIO, HR_PWMM, 1, ICON_MOD}}},
    {"HPF  VCA  CHORUS", 6, {{"HPF", FK_NAME, HR_HPF, FN_HPF, ICON_CUTOFF}, {"VCA", FK_BYTE, HR_VCA, 0, ICON_LEVEL},
                             {"VCA ENV", FK_RADIO, HR_VCAM, 0, ICON_LEVEL}, {"VCA GATE", FK_RADIO, HR_VCAM, 1, ICON_LEVEL},
                             {"CHORUS I", FK_RADIO, HR_CHO, 1 | PNL_OFF, ICON_CHORUS},
                             {"CHORUS II", FK_RADIO, HR_CHO, 2 | PNL_OFF, ICON_CHORUS}}},
    {"VCF", 7, {{"FREQ", FK_BYTE, HR_FREQ, 0, ICON_CUTOFF}, {"RES", FK_BYTE, HR_RES, 0, ICON_RESO},
                {"ENV", FK_BYTE, HR_ENV, 0, ICON_SWEEP}, {"LFO", FK_BYTE, HR_FLFO, 0, ICON_MOD},
                {"KYBD", FK_BYTE, HR_KYBD, 0, ICON_KEYTRACK}, {"ENV +", FK_RADIO, HR_ENVP, 0, ICON_SWEEP},
                {"ENV -", FK_RADIO, HR_ENVP, 1, ICON_SWEEP}}},
    {"ENVELOPE", 4, {{"A", FK_BYTE, HR_A, 0, ICON_ATTACK}, {"D", FK_BYTE, HR_D, 0, ICON_DECAY},
                     {"S", FK_BYTE, HR_S, 0, ICON_SUSTAIN}, {"R", FK_BYTE, HR_R, 0, ICON_RELEASE}}},
    {"EFFECTS", 8, {{"REVERB", FK_PAR, P_REV, 0, ICON_REVERB}, {"DELAY", FK_PAR, P_DLY, 0, ICON_DELAY},
                    {"CHORUS", FK_PAR, P_CHOR, 0, ICON_CHORUS}, {"DRIVE", FK_PAR, P_DIST, 0, ICON_DRIVE},
                    {"EDIT", FK_EDIT, 0, 0, ICON_REVERB}, {"EDIT", FK_EDIT, 1, 0, ICON_DELAY},
                    {"EDIT", FK_EDIT, 2, 0, ICON_CHORUS}, {"EDIT", FK_EDIT, 3, 0, ICON_DRIVE}}},
    /* the FX pop-ups: four knobs each (K1..K4); (DUO v0.9.5) REVERB's fifth, KEY: GATED's (duo_app.c da_fx_n) */
    {"REVERB", 5, {{"MIX", FK_PAR, P_REV, 0, ICON_REVERB}, {"TYPE", FK_GLB, G_RTYPE, 0, ICON_REVERB},
                   {"DECAY", FK_GLB, G_RSIZE, 0, ICON_REVERB}, {"TONE", FK_GLB, G_RDAMP, 0, ICON_REVERB},
                   {"KEY", FK_GLB, G_SYNC, 0, ICON_REVERB}}},
    {"DELAY", 4, {{"MIX", FK_PAR, P_DLY, 0, ICON_DELAY}, {"TYPE", FK_GLB, G_DTIME, 0, ICON_DELAY},
                  {"TIME", FK_GLB, G_DRREV, 0, ICON_DELAY}, {"FEEDBK", FK_GLB, G_DFDBK, 0, ICON_DELAY}}},
    /* (the send chorus of the FX buses; the 106's own CHORUS is the HPF page's) */
    {"CHORUS FX", 4, {{"MIX", FK_PAR, P_CHOR, 0, ICON_CHORUS}, {"TYPE", FK_GLB, G_ENGGO, 0, ICON_CHORUS},
                      {"DEPTH", FK_GLB, G_CDEPTH, 0, ICON_CHORUS}, {"RATE", FK_GLB, G_CRATE, 0, ICON_CHORUS}}},
    {"DRIVE", 4, {{"GAIN", FK_PAR, P_DIST, 0, ICON_DRIVE}, {"TYPE", FK_NAME, DP_DTYPE, FN_DRV, ICON_DRIVE},
                  {"TONE", FK_BYTE, DP_DTONE, 0, ICON_DRIVE}, {"OUTPUT", FK_BYTE, DP_DOUT, 0, ICON_DRIVE}}},
};

static int pnl_page(uint32_t g) { return g >= GR_PNL0 && g <= GR_PNL6; }
static int pnl_ok(void) { return TSEL->eng_req % NENGINES == ENGI_DUO; }
static const pnlp_t *pnl_pdef(uint32_t pg) { return &PNL_PAGE[pg % PNL_NPG]; }
static int8_t pnl_force_page = -1;                               /* FELUCCA_DUO_ONLY: duo_app.c's page */
static uint32_t pnl_pg(void) { return pnl_force_page >= 0 ? (uint32_t)pnl_force_page % PNL_NPG : (cur_page()->graph - GR_PNL0) % 7u; }
static uint32_t pnl_count(uint32_t pg) { return pnl_pdef(pg)->n; }
static const pnlf_t *pnl_field(uint32_t pg, uint32_t i) { return &pnl_pdef(pg)->f[i % PNL_NF]; }
static uint32_t pnl_nmax(const pnlf_t *f) { return f->b == FN_HPF ? 3u : 2u; }   /* an FK_NAME's last value */
static const char *pnl_nname(const pnlf_t *f, uint32_t v)
{
    static const char *const N[2][4] = {{"0", "1", "2", "3"}, {"SOFT", "TUBE", "DIST", ""}};   /* (the DRIVE's: params.c N_DRVTYPE) */
    v = v > pnl_nmax(f) ? pnl_nmax(f) : v;
    return N[f->b == FN_HPF ? 0 : 1][v];
}
/* a button (FK_SW, FK_RADIO, FK_VOICE, FK_EDIT), or a fader / knob (the rest) */
static int pnl_is_btn(const pnlf_t *f) { return f->kind == FK_SW || f->kind == FK_RADIO || f->kind == FK_VOICE || f->kind == FK_EDIT; }
/* the control under the page's cursor */
static uint32_t pnl_curi(uint32_t pg) { return pnl_cur[pg % PNL_NPG] % pnl_count(pg); }

/* byte b of the selected track's patch = v: from the patch it plays, then the track's own (SLOT OWN), one undo per gesture */
static void pnl_write(uint32_t b, uint32_t v)
{
    uint32_t tr = song.sel % NTRK;
    track_t *t = TSEL;
    uint8_t p[DP_SIZE];
    const uint8_t *c = duo_cur(tr, t->p[P_E7]);
    if (b >= DP_NUM || c[b] == v)
        return;
    edit_undo_take(t, 0x2000u | b, UNDO_SOUND);
    memcpy(p, c, DP_SIZE);
    p[b] = (uint8_t)v;
    duo_set_patch(tr, p);
    t->p[P_E7] = DUO_OWN;
    motion_undo_done(t);
}
static uint32_t pnl_byte(uint32_t b) { return duo_cur(song.sel, TSEL->p[P_E7])[b % DP_SIZE]; }
/* VOICES: 0 MONO, 1 POLY (six), 2 UNISON (the 106's POLY 1 + 2: every voice on one key) */
static uint32_t pnl_voices(void) { return TSEL->p[P_VOICE] == V_POLY ? 1u : TSEL->p[P_VOICE] == V_UNISON ? 2u : 0u; }
static int pnl_sw_on(const pnlf_t *f)
{
    if (f->kind == FK_VOICE)
        return pnl_voices() == f->b;
    if (f->kind == FK_RADIO)
        return pnl_byte(f->a) == (f->b & 127u);
    return (pnl_byte(f->a) & f->b) != 0u;
}

/* the app's own screen: speed-dependent steps. A slow turn is 2 values a detent (a 0..127 knob crosses its range in
 * ~64 detents), a faster one 3, 5, 8, 12, 18 by the time per detent, always in the turn's direction; a reversal or a
 * pause starts again slow. Names and switches are one step a detent. */
static uint32_t pnl_tl[16];
static int32_t pnl_acc(uint32_t role, int32_t s, int32_t range)
{
    uint32_t now = fm1_ms, dt, a = (uint32_t)(s < 0 ? -s : s), last = pnl_tl[role & 15u];
    int32_t m = 2;
    if (pnl_force_page < 0 || range <= 32 || !s)
        return s;
    dt = (now - (last & 0x7FFFFFFFu)) & 0x7FFFFFFFu;
    pnl_tl[role & 15u] = (now & 0x7FFFFFFFu) | (s > 0 ? 0x80000000u : 0u);
    if (!last || ((last >> 31) != (s > 0 ? 1u : 0u)) || dt > 150u)
        return s * 2;
    dt /= a;
    m = dt >= 80u ? 2 : dt >= 50u ? 3 : dt >= 30u ? 5 : dt >= 18u ? 8 : dt >= 9u ? 12 : 18;
    return s * m;
}

/* control i of page pg moved s steps (a knob of the page, or ALGORITHM on the cursor's control) */
static void pnl_turn(uint32_t pg, uint32_t i, int32_t s, uint32_t role)
{
    const pnlf_t *f = pnl_field(pg, i);
    track_t *t = TSEL;
    if (!pnl_ok() || !s)
        return;
    switch (f->kind) {
    case FK_SW: {
        uint32_t v = pnl_byte(f->a);
        pnl_write(f->a, s > 0 ? v | f->b : v & ~(uint32_t)f->b);
        break;
    }
    case FK_GLB: {                                    /* a global (reverb decay, delay time, chorus rate, drive tone) */
        const param_desc_t *d = &GP[f->a];
        song.g[f->a] = (int16_t)param_turn(d, song.g[f->a], pnl_acc(role, s, d->fmt == F_ENUM ? 0 : d->max - d->min));
        pnl_gdirty = 1;
        break;
    }
    case FK_EDIT:                                     /* EDIT opens the FX pop-up */
        pnl_fx = (uint8_t)(f->a + 1u);
        break;
    case FK_VOICE: {                                  /* VOICES: this button's mode (MONO, POLY: six voices, UNISON), kept in the preset */
        static const int16_t VM[3] = {V_MONO, V_POLY, V_UNISON};
        if (s > 0 && t->p[P_VOICE] != VM[f->b % 3u]) {
            t->p[P_VOICE] = VM[f->b % 3u];
            t->p[P_PRIO] = 1;
            panic_req |= (uint8_t)(1u << trk_index(t));   /* what sounds is released: the mode changes */
            motion_capture(t, P_VOICE, t->p[P_VOICE]);
        }
        break;
    }
    case FK_RADIO:                                    /* a group's button: on sets its value; off (a group that may be off) 0 */
        if (s > 0)
            pnl_write(f->a, f->b & 127u);
        else if ((f->b & PNL_OFF) && pnl_sw_on(f))
            pnl_write(f->a, 0);
        break;
    case FK_NAME:
        pnl_write(f->a, (uint32_t)clamp((int32_t)pnl_byte(f->a) + s, 0, (int32_t)pnl_nmax(f)));   /* a detent each */
        break;
    case FK_PAR: {
        const param_desc_t *d = track_desc(TSEL, f->a);
        int16_t *vp = &t->p[f->a];
        *vp = (int16_t)param_turn(d, *vp, pnl_acc(role, s, d->fmt == F_ENUM ? 0 : d->max - d->min));
        motion_capture(t, f->a, *vp);
        ml_knob(t, f->a);
        break;
    }
    default:                                                      /* FK_BYTE */
        pnl_write(f->a, (uint32_t)clamp((int32_t)pnl_byte(f->a) + pnl_acc(role, s, 127), 0, 127));
        break;
    }
}
/* the page's faders and knobs: its first controls up to the first button */
static uint32_t pnl_nfad(uint32_t pg)
{
    uint32_t n = 0;
    while (n < pnl_count(pg) && !pnl_is_btn(pnl_field(pg, n)))
        n++;
    return n;
}
/* KNOB slot (0..3) turned s steps on a panel page: its fader (none past the page's faders) */
static void pnl_knob(uint32_t slot, int32_t s)
{
    if ((slot & 3u) < pnl_nfad(pnl_pg()) || pnl_pg() > PNL_FXPG)
        pnl_turn(pnl_pg(), slot & 3u, s, EN_K1 + slot);
}
/* SELECT: the cursor goes s steps round the page's controls; ALGORITHM: the control under it */
static void pnl_select(int32_t s)
{
    uint32_t pg = pnl_pg(), n = pnl_count(pg);
    int32_t c = (int32_t)pnl_curi(pg) + (s > 0 ? 1 : -1);
    pnl_cur[pg] = (uint8_t)(c < 0 ? n - 1u : c >= (int32_t)n ? 0u : (uint32_t)c);
    if (pnl_cur[pg] < 4u) {                                       /* a knob: its card lights */
        ui.hot_col = pnl_cur[pg];
        ui.hot_t = 40;
    }
}
static void pnl_algo(int32_t s)
{
    uint32_t pg = pnl_pg(), c = pnl_curi(pg);
    pnl_turn(pg, c, s, EN_ALGO);
    if (c < 4u) {
        ui.hot_col = (uint8_t)c;
        ui.hot_t = 40;
    }
}

/* control (pg, i)'s range */
static void pnl_range(uint32_t pg, uint32_t i, int32_t *lo, int32_t *hi)
{
    const pnlf_t *f = pnl_field(pg, i);
    *lo = 0;
    *hi = pnl_is_btn(f) ? 1 : f->kind == FK_NAME ? (int32_t)pnl_nmax(f) : 127;
    if (f->kind == FK_GLB) {
        *lo = GP[f->a].min;
        *hi = GP[f->a].max;
    }
    if (f->kind == FK_PAR) {
        *lo = track_desc(TSEL, f->a)->min;
        *hi = track_desc(TSEL, f->a)->max;
    }
}

/* control (pg, i) as a card: label, value (12), unit, gauge 0..1000 / -1, icon; vo >= 0: as if its byte held vo
 * (MENU > LARGE's widest value, ui_draw.c span_pnl) */
static void pnl_card_at(uint32_t pg, uint32_t i, int32_t vo, const char **label, char *val, const char **unit, int32_t *ratio,
                        uint32_t *icon)
{
    const pnlf_t *f = pnl_field(pg, i);
    const track_t *t = TSEL;
    int32_t v;
    if (i >= pnl_count(pg)) {                                     /* (a page with fewer than four: LFO's two) */
        *label = "";
        *unit = "";
        val[0] = 0;
        *ratio = -1;
        *icon = f->icon;
        return;
    }
    *label = f->lb;
    *unit = "";
    *ratio = -1;
    *icon = f->icon;
    switch (f->kind) {
    case FK_PAR: {
        const param_desc_t *d = track_desc(TSEL, f->a);
        v = vo >= 0 ? vo : t->p[f->a];
        param_format(d, v, val, unit);
        *ratio = RATIO(d, v);
        return;
    }
    case FK_GLB: {
        const param_desc_t *d = &GP[f->a];
        v = vo >= 0 ? vo : song.g[f->a];
        if (f->a == G_DRREV) {                        /* the delay time in ms */
            fmt_int(val, dly_ms(v));
            str_cpy(val + str_len(val), "ms", 4);
            *ratio = RATIO(d, v);
            return;
        }
        if (d->fmt == F_ENUM) {                        /* a TYPE: its whole name (param_format cuts at 5) */
            str_cpy(val, d->names[v < d->min ? d->min : v > d->max ? d->max : v], 12);
            *ratio = RATIO(d, v);
            return;
        }
        param_format(d, v, val, unit);
        *ratio = RATIO(d, v);
        return;
    }
    case FK_EDIT:
        str_cpy(val, "EDIT", 12);
        return;
    case FK_VOICE:
    case FK_RADIO:
    case FK_SW:
        v = vo >= 0 ? vo : (int32_t)pnl_sw_on(f);   /* (and the buttons of a group: ON lit) */
        str_cpy(val, v ? "ON" : "OFF", 12);
        return;
    case FK_NAME:
        v = clamp(vo >= 0 ? vo : (int32_t)pnl_byte(f->a), 0, (int32_t)pnl_nmax(f));
        str_cpy(val, pnl_nname(f, (uint32_t)v), 12);
        *ratio = v * 1000 / (int32_t)pnl_nmax(f);
        return;
    default:
        break;
    }
    v = vo >= 0 ? vo : (int32_t)pnl_byte(f->a);
    *ratio = v * 1000 / 127;
    if (f->a == HR_PWM) {                                         /* the pulse's width: 50 % .. 2 % (MANUAL), else a depth */
        if (pnl_byte(HR_PWMM)) {
            fmt_int(val, 50 - (v * 48 + 63) / 127);
            str_cpy(val + str_len(val), "%", 2);
        } else {
            fmt_int(val, v);
        }
    } else if (f->a == HR_TUNE) {                                 /* cents */
        int32_t x = (v - 64) * 100 / 64;
        val[0] = x > 0 ? '+' : 0;
        fmt_int(val + (x > 0), x);
        str_cpy(val + str_len(val), "C", 2);
    } else {
        fmt_int(val, v);
    }
}
/* a label as Felucca's own UI shows it (its cards' six letters, its rockers' narrow cells) */
static const char *pnl_short(const char *lb)
{
    static const char *const SHORT[][2] = {{"VCF BEND", "BEND"}, {"VCA ENV", "ENV"}, {"VCA GATE", "GATE"}, {"PWM LFO", "LFO"},
                                           {"PWM MAN", "MAN"}, {"CHORUS I", "I"}, {"CHORUS II", "II"}, {"PULSE", "PLS"},
                                           {"UNISON", "UNI"}};
    uint32_t k;
    for (k = 0; k < NELEM(SHORT); k++)
        if (str_eq(lb, SHORT[k][0]))
            return SHORT[k][1];
    return lb;
}
/* the knob's card in Felucca's own UI (ui_draw.c) */
static void pnl_card(uint32_t slot, const char **label, char *val, const char **unit, int32_t *ratio, uint32_t *icon)
{
    pnl_card_at(pnl_pg(), slot & 3u, -1, label, val, unit, ratio, icon);
    *label = pnl_short(*label);
}

/* ------------------------------------------------------------- drawing --- */
/* Felucca's own UI (FELUCCA_DUO_ONLY=0): the page as a panel in the theme's colours, the four knobs as dials, the extras
 * as rockers, the patch's place and name, "n/7" */
#define PNL_PLAIN (ux.mono || ux.bw)
#define PNL_LINE (PNL_PLAIN ? T_LINE : (uint16_t)0x9CF3)
#define PNL_BLUE (PNL_PLAIN ? T_THEME : (uint16_t)0x2BFC)

/* a dial: centre cx, cy; pos 0..1000 the pointer's place along its 270 degrees */
static void pnl_dial(int32_t cx, int32_t cy, int32_t r, int32_t pos, int hot)
{
    int32_t a = (pos * 270 / 1000 + 225) % 360, i = a * 1024 / 360, px, py;
    int32_t sn = SINE[i & 1023], cs = SINE[(i + 256) & 1023];
    if (hot)
        cv_rrect(cx - r - 3, cy - r - 3, 2 * r + 7, 2 * r + 7, r + 3, T_ACCENT, T_SURF);
    cv_rrect(cx - r - 1, cy - r - 1, 2 * r + 3, 2 * r + 3, r + 1, PNL_LINE, T_SURF);        /* the rim */
    cv_rrect(cx - r, cy - r, 2 * r + 1, 2 * r + 1, r, T_BG, PNL_LINE);                        /* the black cap */
    px = cx + (sn * (r - 2)) / 32768;
    py = cy - (cs * (r - 2)) / 32768;
    cv_line_t(cx, cy, px, py, T_TEXT, 2);                                                     /* its white line */
}
/* a horizontal rocker: w x 14 at x, y; colour hue always (on or off), the lever to the right when on */
static void pnl_rocker(int32_t x, int32_t y, int32_t w, uint16_t hue, int on, int hot)
{
    if (hot)
        cv_rrect(x - 3, y - 3, w + 6, 20, 5, T_ACCENT, T_SURF);
    cv_rrect(x, y, w, 14, 3, hue, hot ? T_ACCENT : T_SURF);
    cv_rrect(on ? x + w - 17 : x + 3, y + 2, 14, 10, 2, on ? T_TEXT : T_BG, hue);              /* the lever */
    cv_rect(on ? x + w - 12 : x + 8, y + 4, 4, 6, on ? hue : T_DIM);
}
/* a text centred in [x, x + w), in the small font when the normal one does not fit */
static void pnl_ctext(int32_t x, int32_t w, int32_t y, const char *s, uint16_t c)
{
    const aafont_t *f = text_w(&AF_S, s) <= w ? &AF_S : &AF_X;
    int32_t tw = text_w(f, s);
    cv_text(x + (w - tw) / 2, y + (f == &AF_X ? 2 : 0), f, s, c);
}

static void graph_panel(const track_t *t, uint16_t c)
{
    uint32_t pg = pnl_pg(), n = pnl_count(pg), cur = pnl_curi(pg), i, nf = pnl_nfad(pg), nk = nf < 4u ? nf : 4u, ex = n - nf;
    int32_t x, w;
    char val[16], pn[20];
    const char *lb, *un;
    int32_t ratio;
    uint32_t ic;
    (void)c;
    cv_oy = 0;
    pnl_ctext(14, 212, 1, pnl_pdef(pg)->name, T_MID);
    for (i = 0; i < nk; i++) {                                       /* the faders, as dials (at most four) */
        x = 14 + (int32_t)i * 53 + 26;
        pnl_card_at(pg, i, -1, &lb, val, &un, &ratio, &ic);
        pnl_dial(x, 31, 13, ratio < 0 ? 0 : ratio, cur == i);
        pnl_ctext(x - 26, 53, 46, lb, cur == i ? T_ACCENT : T_TEXT);
        pnl_ctext(x - 26, 53, 58, val, T_MID);
    }
    if (ex) {                                                        /* the buttons: rockers */
        w = ex > 4u ? 36 * 4 / (int32_t)(ex < 6u ? ex : 6u) : 44;
        if (ex > 6u)
            w = 24;
        for (i = 0; i < ex; i++) {
            const pnlf_t *f = pnl_field(pg, nf + i);
            x = 14 + (int32_t)i * (212 / (int32_t)ex) + (212 / (int32_t)ex - w) / 2;
            pnl_rocker(x, 76, w, PNL_BLUE, pnl_sw_on(f), cur == nf + i);
            pnl_ctext(x - 2, w + 4, 91, pnl_short(f->lb), cur == nf + i ? T_ACCENT : T_MID);
        }
    }
    {   /* the foot: the patch's place and name bottom left, the page "n/7" small bottom right */
        int32_t sl = t->p[P_E7];
        if (duo_fac(sl) >= 0) {
            pn[0] = 'H';
            fmt_int(pn + 1, duo_fac(sl) + 1);
            str_cpy(pn + str_len(pn), " ", 2);
            str_cpy(pn + str_len(pn), DUO_PRESETS[duo_fac(sl)].name, 12);
        } else {
            str_cpy(pn, "OWN", 4);
        }
        cv_text(16, 106, &AF_S, pn, T_TEXT);
        pn[0] = (char)('1' + pg % 7u);
        pn[1] = '/';
        pn[2] = '7';
        pn[3] = 0;
        cv_text_r(224, 106, &AF_S, pn, T_DIM, T_SURF);
    }
}
