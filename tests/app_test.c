/* SPDX-License-Identifier: GPL-3.0-only
 * The DUO app (duo_app.c, ui_panel.c) with the real drawing code, the parts every page shares (first written as
 * FMini-1's app test, ported to DUO):   build/host/app_test OUT   ->  OUT/da_<n>.ppm and checks:
 * the splash and ABOUT; SAVE (a factory sound, an edited one, POLY, the arpeggiator, tempo, octave and FX settings kept);
 * PRESETS over D1..D10 and the saved ones; each factory sound's arpeggiator, by PRESETS and by Program Change; a new
 * preset goes HOME; power-on in DUO; an edit makes the sound OWN and PRESETS goes on from where it came; GLO (every
 * control answers to its CC, learning one, the MIDI filters, pitch bend, the mod wheel); the buttons (ARP tap / hold,
 * SEQ + REC + PLAY, the lit keys, the FX pop-ups, TAP TEMPO, the page buttons); the battery. */
#define UI_TEST_NO_MAIN 1
#define FELUCCA_DUO_ONLY 1
#include "ui_test.c"
#include "../firmware/src/duo_app.c"
#include <stdio.h>
#include <math.h>

static void dump(const char *dir, int n)
{
    char p[256];
    uint32_t i;
    FILE *f;
    snprintf(p, sizeof p, "%s/da_%d.ppm", dir, n);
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
/* the app's frame: da_input is its input (ui_input is Felucca's) */
static void fframe(void) { host_ticks += 16000u; fm1_ms += 16u; da_input(); }
static void fframes(uint32_t ms) { uint32_t i; for (i = 0; i < ms / 16u; i++) fframe(); }
static void fpress(uint32_t label)
{
    fm1_in.buttons |= 1u << panel.btn[label];
    host_pressed |= 1u << panel.btn[label];
    fframe();
    fm1_in.buttons &= ~(1u << panel.btn[label]);
    fframe();
}
static void fhold(uint32_t label)
{
    uint32_t k;
    fm1_in.buttons |= 1u << panel.btn[label];
    host_pressed |= 1u << panel.btn[label];
    for (k = 0; k < 52u; k++)
        fframe();
    fm1_in.buttons &= ~(1u << panel.btn[label]);
    fframe();
}
static void fturn(uint32_t role, int32_t d)
{
    host_enc[panel.enc[role]] += d * panel.dir[role];
    fframe();
    host_ticks += 200000u;
}
/* factory sound n on track 1, as the PRESETS knob loads it */
static void dload(uint32_t n)
{
    TSEL->user = 0;
    apply_preset_to(TSEL, n);
    TSEL->p[P_E7] = (int16_t)duo_slot_of(n);
    da_factory_extras(TSEL, n);
}
/* the sound as it plays: the patch bytes, the track's parameters and the globals */
static uint32_t state_hash(void)
{
    uint32_t h = 2166136261u, i;
    const uint8_t *d = duo_cur(0, TSEL->p[P_E7]);
    for (i = 0; i < DP_SIZE; i++)
        h = (h ^ d[i]) * 16777619u;
    for (i = 0; i < P_COUNT; i++)
        h = (h ^ (uint32_t)(uint16_t)TSEL->p[i]) * 16777619u;
    for (i = 0; i < G_COUNT; i++)
        h = (h ^ (uint32_t)(uint16_t)song.g[i]) * 16777619u;
    return h;
}

int main(int argc, char **argv)
{
    int pg;
    const char *dir = argc > 1 ? argv[1] : ".";
    { uint32_t gi; for (gi = 0; gi < G_COUNT; gi++) song.g[gi] = GP[gi].def; }   /* main.c's power-on globals */
    panel_init();
    da_init();
    if (TSEL->eng_req != ENGI_DUO || TSEL->p[P_E7] != 0) { printf("power-on: not DUO's D1\n"); return 1; }
    for (pg = 0; pg < (int)DA_NP; pg++) {
        da_page = (uint8_t)pg;
        pnl_cur[pg] = 1;
        ui.force = 1;
        da_draw();
        dump(dir, pg);
    }
    da_splash();
    dump(dir, 9);
    {   /* the power-on splash: DUO's picture with the version, bottom right; ABOUT shows the same */
        uint32_t i, diff = 0, same = 1, r = 0, left = 0;
        uint16_t c = 0;
        static uint16_t sp[240u * 240u];
        for (i = 0; i < 240u * 240u; i++) sp[i] = host_screen[i];
        for (i = 0; i < 240u * 240u; i++) {               /* the picture, decoded here, everywhere but the version */
            uint32_t x = i % 240u, y = i / 240u;
            if (!left) { c = DUO_SPLASH_PAL[DUO_SPLASH[r] & 15u]; left = (uint32_t)(DUO_SPLASH[r++] >> 4) + 1u; }
            left--;
            if (y >= 218u && y < 232u && x >= 232u - text_w(&AF_S, DUO_VERSION) && x < 232u) {
                if (sp[i] != swap16(c)) diff++;
            } else if (sp[i] != swap16(c) && !(y >= 214u && x >= 228u - text_w(&AF_S, DUO_VERSION) && x < 236u))
                same = 0;                                 /* (around the version: its anti-aliased edge) */
        }
        if (r != sizeof DUO_SPLASH) { printf("splash: the runs do not fill the screen (%u of %u)\n", r, (unsigned)sizeof DUO_SPLASH); return 1; }
        if (!same) { printf("splash: not DUO's picture\n"); return 1; }
        if (!diff) { printf("splash: no version text\n"); return 1; }
        da_gl = 3; da_sig_prev = 0; ui.force = 1; da_draw(); da_gl = 0;   /* ABOUT */
        for (i = 0; i < 240u * 240u; i++)
            if (host_screen[i] != sp[i]) { printf("ABOUT is not the power-on splash\n"); return 1; }
    }
    {   /* (v0.8.2) GLO > SYSTEM: the seventh line (v0.8.7; the sixth before USB AUDIO) opens it, ALGORITHM resets its
         * counters (and stays), SELECT goes back; the eighth line is ABOUT */
        uint32_t k, lit = 0;
        da_gl = 0; da_gl_row = 0;
        fpress(B_GLO);
        for (k = 0; k < 6u; k++)
            fturn(EN_SELECT, 1);
        fturn(EN_ALGO, 1);
        if (da_gl != 5u) { printf("GLO: the seventh line does not open SYSTEM (da_gl %u)\n", da_gl); return 1; }
        ui.force = 1; da_sig_prev = 0; da_draw();
        for (k = 60u * 240u; k < 190u * 240u; k++)
            lit += host_screen[k] != host_screen[200u * 240u + 4u];
        if (lit < 2000u) { printf("GLO > SYSTEM: the page is empty (%u pixels)\n", lit); return 1; }
        dump(dir, 62);
        fturn(EN_ALGO, 1);
        if (da_gl != 5u) { printf("GLO > SYSTEM: ALGORITHM left the page\n"); return 1; }
        fturn(EN_SELECT, 1);
        if (da_gl != 1u) { printf("GLO > SYSTEM: SELECT does not go back to the list\n"); return 1; }
        fturn(EN_SELECT, 1);
        fturn(EN_ALGO, 1);
        if (da_gl != 3u) { printf("GLO: the eighth line does not open ABOUT (da_gl %u)\n", da_gl); return 1; }
        da_gl_close();
        printf("app: GLO > SYSTEM opens from the seventh line, ALGO resets, SELECT back; ABOUT eighth ok\n");
    }
    {   /* (v0.8.7) GLO > USB AUDIO, the fifth line: ALGORITHM right FIXED, left MASTER (Felucca's PREF_USB_FIXED, which
         * ui_input copies to fx_usb_fixed), shown at once, kept in DUO's settings bytes and read back */
        uint32_t sig;
        da_gl = 1; da_gl_row = 4; da_usb_fixed(0);
        ui.force = 1; da_sig_prev = 0; da_draw();
        sig = da_signature();
        fturn(EN_ALGO, 1);
        if (!(ui_prefs & PREF_USB_FIXED) || !fx_usb_fixed || da_gl != 1u) { printf("USB AUDIO: ALGO right is not FIXED\n"); return 1; }
        if (da_signature() == sig) { printf("USB AUDIO: no redraw\n"); return 1; }
        ui.force = 1; da_draw(); dump(dir, 63);
        da_cfg_dirty = 1; da_cfg_save();
        if (*da_cfg_byte(DA_CFG_USB) != 1u) { printf("USB AUDIO: not saved\n"); return 1; }
        da_usb_fixed(0); da_cfg_load();
        if (!fx_usb_fixed) { printf("USB AUDIO: FIXED not read back\n"); return 1; }
        fturn(EN_ALGO, -1);
        if ((ui_prefs & PREF_USB_FIXED) || fx_usb_fixed) { printf("USB AUDIO: ALGO left is not MASTER\n"); return 1; }
        da_cfg_dirty = 1; da_cfg_save(); da_cfg_load();
        if (fx_usb_fixed || *da_cfg_byte(DA_CFG_USB) != 0u) { printf("USB AUDIO: MASTER not kept\n"); return 1; }
        da_gl_close();
        printf("app: GLO > USB AUDIO, MASTER / FIXED, saved and read back ok\n");
    }
    da_page = 3;                                          /* D10 and the SAVE dialog */
    dload(9);
    ui.force = 1;
    da_draw();
    dump(dir, 10);
    da_sv_open();
    da_sv_name[0] = 'M';
    ui.force = 1;
    da_draw();
    dump(dir, 11);
    da_sv = 0;
    {   /* SAVE: a user preset in the first free slot, found again by PRESETS after D10, then round to D1 */
        char nm[16];
        uint32_t before = da_nuser(), k;
        dload(5);
        da_sv_open();
        if (!da_sv || da_sv_slot != 0 || before != 0) { printf("save: open\n"); return 1; }
        str_cpy(da_sv_name, "MY PATCH", 13);
        da_sv_do();
        if (da_sv || da_nuser() != 1 || !da_on_user() || TSEL->user != 1) { printf("save: not stored\n"); return 1; }
        up_name(0, nm);
        if (!str_eq(nm, "MY PATCH")) { printf("save: name %s\n", nm); return 1; }
        dload(0);
        for (k = 1; k < DUO_NFACTORY; k++)
            da_preset(1);                                 /* D2 .. D12 */
        if (TSEL->eng_req != ENGI_DUO || TSEL->p[P_E7] != (int16_t)duo_slot_of(DUO_NFACTORY - 1u)) { printf("PRESETS: not D12\n"); return 1; }
        da_preset(1);                                     /* D12 -> the saved one */
        if (!da_on_user() || TSEL->user != 1) { printf("save: PRESETS does not reach it\n"); return 1; }
        da_preset(1);                                     /* ... and round to D1 */
        if (da_on_user() || TSEL->p[P_E7] != 0) { printf("save: no wrap\n"); return 1; }
        da_preset(-1);                                    /* back: the saved one, then D12 */
        da_preset(-1);
        if (da_on_user() || TSEL->p[P_E7] != (int16_t)duo_slot_of(DUO_NFACTORY - 1u)) { printf("PRESETS back: not D12\n"); return 1; }
        TSEL->p[P_VOICE] = V_LEGATO;
        da_mono();
        if (TSEL->p[P_VOICE] != V_MONO) { printf("not mono\n"); return 1; }
        TSEL->p[P_VOICE] = V_POLY;
        da_mono();
        if (TSEL->p[P_VOICE] != V_POLY) { printf("POLY is not kept\n"); return 1; }
        TSEL->p[P_VOICE] = V_MONO;
    }
    {   /* SAVE keeps an edited sound: the edit's bytes come back with the preset (SLOT OWN plays them) */
        uint8_t want[DP_SIZE];
        dload(2);                                         /* H3 SUB BASS */
        da_page = 2;                                      /* DCO: SAW on */
        pnl_force_page = 2;
        pnl_cur[2] = 8;
        pnl_algo(1);
        if (TSEL->p[P_E7] != (int16_t)DUO_OWN || !duo_cur(0, TSEL->p[P_E7])[HR_SAW]) { printf("edit: not OWN\n"); return 1; }
        memcpy(want, duo_cur(0, TSEL->p[P_E7]), DP_SIZE);
        da_sv_open();
        da_sv_slot = 3;
        str_cpy(da_sv_name, "MY EDIT", 13);
        da_sv_do();
        dload(0);                                         /* another sound in between */
        pnl_force_page = 1;
        pnl_turn(1, 1, 20, EN_K2);                        /* (and another edit: LFO DELAY) */
        up_load(3);
        if (TSEL->eng_req != ENGI_DUO || TSEL->p[P_E7] != (int16_t)DUO_OWN || memcmp(duo_cur(0, TSEL->p[P_E7]), want, DP_SIZE)) {
            printf("save: the edited sound does not come back\n"); return 1;
        }
        dload(0);
    }
    {   /* CTRL's VOICES (the buttons MONO POLY UNISON, places 4..6): ALGORITHM on one picks it, SAVE keeps it, H3 SUB BASS is MONO, six
         * voices play (HERA) */
        uint32_t k, n = 0;
        da_page = 0;
        pnl_force_page = 0;
        pnl_cur[0] = 5;
        dload(2);
        da_mono();
        if (TSEL->p[P_VOICE] != V_MONO) { printf("voices: H3 (a bass) is not MONO\n"); return 1; }
        pnl_algo(1);
        if (TSEL->p[P_VOICE] != V_POLY) { printf("voices: ALGORITHM does not set POLY\n"); return 1; }
        da_sv_open();
        da_sv_slot = 2;
        str_cpy(da_sv_name, "POLY PATCH", 13);
        da_sv_do();
        dload(2);
        da_mono();
        if (TSEL->p[P_VOICE] != V_MONO) { printf("voices: H3 again is not MONO\n"); return 1; }
        up_load(2);
        da_mono();
        if (TSEL->p[P_VOICE] != V_POLY) { printf("voices: the preset does not keep POLY\n"); return 1; }
        TSEL->p[P_MUTE] = 0;
        for (k = 0; k < 8u; k++)                          /* eight keys: the last six sound */
            trk_note_on(TSEL, (uint8_t)(48u + 3u * k), 100);
        for (k = 0; k < NVOICE; k++)
            n += TSEL->v[k].active && TSEL->v[k].gate;
        if (n != 6u) { printf("voices: %u voices sound, POLY is 6\n", n); return 1; }
        for (k = 0; k < NVOICE; k++) TSEL->v[k].active = TSEL->v[k].gate = 0;
        pnl_cur[0] = 6;
        pnl_algo(1);
        if (TSEL->p[P_VOICE] != V_UNISON) { printf("voices: ALGORITHM does not set UNISON\n"); return 1; }
        pnl_cur[0] = 4;
        pnl_algo(1);
        if (TSEL->p[P_VOICE] != V_MONO) { printf("voices: ALGORITHM does not set MONO\n"); return 1; }
        pnl_cur[0] = 0;
        dload(0);
        da_mono();
    }
    {   /* the ARP settings, the tempo, the octave and the FX settings are part of a saved preset; a factory sound brings its
         * own arpeggiator and leaves the tempo */
        int16_t bpm0 = song.g[G_BPM];
        dload(2);
        TSEL->p[P_AMODE] = 3; TSEL->p[P_ARATE] = 4; TSEL->p[P_AOCT] = 3; TSEL->p[P_AGATE] = 90; TSEL->p[P_AHOLD] = 1;
        song.g[G_BPM] = 93;
        song.octave = -2;
        song.g[G_RSIZE] = 11; song.g[G_DRREV] = 0; song.g[G_CRATE] = 100; song.g[G_DRLVL] = 127;
        da_sv_open();
        da_sv_slot = 1;
        str_cpy(da_sv_name, "ARP PATCH", 13);
        da_sv_do();
        dload(4);
        song.g[G_BPM] = 150;
        song.octave = 3;
        song.g[G_RSIZE] = 50; song.g[G_DRREV] = 50; song.g[G_CRATE] = 50; song.g[G_DRLVL] = 50;
        if (TSEL->p[P_AMODE] != 0 || TSEL->p[P_AHOLD] != 0) { printf("arp: a factory sound leaves the ARP on\n"); return 1; }
        up_load(1);
        if (song.octave != -2) { printf("octave: preset load -> %d\n", song.octave); return 1; }
        if (song.g[G_RSIZE] != 11 || song.g[G_DRREV] != 0 || song.g[G_CRATE] != 100 || song.g[G_DRLVL] != 127) {
            printf("fx: preset load: %d %d %d %d\n", song.g[G_RSIZE], song.g[G_DRREV], song.g[G_CRATE], song.g[G_DRLVL]);
            return 1;
        }
        if (TSEL->p[P_AMODE] != 3 || TSEL->p[P_ARATE] != 4 || TSEL->p[P_AOCT] != 3 || TSEL->p[P_AGATE] != 90 || TSEL->p[P_AHOLD] != 1 ||
            song.g[G_BPM] != 93) {
            printf("arp: preset load: mode %d rate %d oct %d gate %d hold %d bpm %d\n", TSEL->p[P_AMODE], TSEL->p[P_ARATE],
                   TSEL->p[P_AOCT], TSEL->p[P_AGATE], TSEL->p[P_AHOLD], song.g[G_BPM]);
            return 1;
        }
        TSEL->p[P_AMODE] = 0; TSEL->p[P_AHOLD] = 0; TSEL->p[P_ARATE] = TP[P_ARATE].def; TSEL->p[P_AOCT] = 1; TSEL->p[P_AGATE] = TP[P_AGATE].def;
        song.g[G_BPM] = bpm0;
        song.octave = 0;
        dload(0);
    }
    {   /* every factory sound brings its own arpeggiator (DUO_ARPX) by PRESETS and by Program Change; the tempo stays */
        uint32_t k, bad = 0;
        int16_t bpm0 = song.g[G_BPM];
        song.g[G_BPM] = 117;
        dload(0);
        for (k = 0; k < DUO_NFACTORY; k++) {
            if (k)
                da_preset(1);
            if (TSEL->p[P_E7] != (int16_t)duo_slot_of(k) || da_on_user()) { printf("sound %u: PRESETS -> %d\n", k, TSEL->p[P_E7]); return 1; }
            if (TSEL->p[P_AMODE] != DUO_ARPX[k][0] || TSEL->p[P_ARATE] != DUO_ARPX[k][1] || TSEL->p[P_AOCT] != DUO_ARPX[k][2] ||
                TSEL->p[P_AGATE] != DUO_ARPX[k][3] || TSEL->p[P_AHOLD] != 0) {
                printf("sound %u: arp %d %d %d %d\n", k, TSEL->p[P_AMODE], TSEL->p[P_ARATE], TSEL->p[P_AOCT], TSEL->p[P_AGATE]); bad++;
            }
            if (strlen(DUO_PRESETS[k].name) > 12u) { printf("sound %u: name too long\n", k); bad++; }
        }
        if (song.g[G_BPM] != 117) { printf("a factory sound changed the tempo (%d)\n", song.g[G_BPM]); bad++; }
        if (bad) return 1;
        song.g[G_BPM] = bpm0;
        dload(0);
        ui.mpc[0] = (uint8_t)(0x80u | 8u);                /* Program Change 8: D9 FP ARP, its arpeggiator on */
        midi_pc_poll();
        if (TSEL->p[P_E7] != 8 || TSEL->p[P_AMODE] != DUO_ARPX[8][0]) { printf("Program Change 8: slot %d arp %d\n", TSEL->p[P_E7], TSEL->p[P_AMODE]); return 1; }
        ui.mpc[0] = (uint8_t)(0x80u | 3u);                /* 3: D4 CROSS MOD, the arpeggiator off */
        midi_pc_poll();
        if (TSEL->p[P_E7] != 3 || TSEL->p[P_AMODE] != 0) { printf("Program Change 3: slot %d arp %d\n", TSEL->p[P_E7], TSEL->p[P_AMODE]); return 1; }
        dload(0);
    }
    {   /* a new preset always goes HOME (CTRL), from any page, with the pop-ups closed: PRESETS, a Program Change */
        uint32_t pgi;
        panel_init();
        da_init();
        da_gl = 0; da_ar = 0; da_sv = 0; da_sq = 0;
        fframes(160);
        for (pgi = 1; pgi < DA_NP; pgi++) {
            da_page = (uint8_t)pgi;
            pnl_force_page = (int8_t)pgi;
            da_ar = pgi == 3u;                            /* (the ARP pop-up open on one of them) */
            fturn(EN_PRESET, 1);
            if (da_page != 0 || da_ar) { printf("HOME: PRESETS on page %u -> page %d, arp pop-up %d\n", pgi, da_page, da_ar); return 1; }
        }
        da_page = 4;
        pnl_force_page = 4;
        ui.mpc[0] = (uint8_t)(0x80u | 2u);
        fframes(48);
        if (TSEL->p[P_E7] != 2 || da_page != 0) { printf("HOME: Program Change -> slot %d page %d\n", TSEL->p[P_E7], da_page); return 1; }
        da_page = 2;
        pnl_force_page = 2;
        fframes(48);
        if (da_page != 2) { printf("HOME: no preset change, but the page moved (%d)\n", da_page); return 1; }
        da_page = 0;
        pnl_force_page = 0;
    }
    {   /* power-on: another engine's autosave gives D1, an autosaved DUO sound stays */
        panel_init();
        TSEL->user = 0;
        set_engine_of(TSEL, ENGI_FM6);
        TSEL->eng_req = ENGI_FM6;
        da_init();
        if (TSEL->eng_req != ENGI_DUO || TSEL->p[P_E7] != 0) { printf("power-on: FM6 -> engine %u slot %d, not D1\n", (unsigned)TSEL->eng_req, TSEL->p[P_E7]); return 1; }
        dload(6);
        da_init();
        if (TSEL->eng_req != ENGI_DUO || TSEL->p[P_E7] != 6) { printf("power-on: D7 -> slot %d\n", TSEL->p[P_E7]); return 1; }
        dload(0);
    }
    {   /* a patch knob edits the sound (SLOT becomes OWN): PRESETS still goes on from the sound it came from (D4 -> D5, then D5 -> D4) */
        static const uint8_t CASE[4][2] = {{0, 2}, {1, 1}, {2, 1}, {3, 1}};     /* TUNE; LFO DELAY; DCO PWM; VCA */
        uint32_t c;
        panel_init();
        da_init();
        da_gl = 0; da_ar = 0; da_sv = 0; da_sq = 0;
        for (c = 0; c < 4u; c++) {
            dload(3);
            da_page = CASE[c][0];
            pnl_force_page = (int8_t)da_page;
            fframes(48);
            fturn(EN_K1 + CASE[c][1], 3);
            fframes(48);
            if (TSEL->p[P_E7] != (int16_t)DUO_OWN) { printf("edit %u: the slot is %d, not OWN\n", c, TSEL->p[P_E7]); return 1; }
            fturn(EN_PRESET, 1);
            fframes(48);
            if (TSEL->p[P_E7] != 4 || da_page != 0) { printf("edit %u: PRESETS from D4 -> %d (page %d), not D5\n", c, TSEL->p[P_E7], da_page); return 1; }
            da_page = CASE[c][0];
            pnl_force_page = (int8_t)da_page;
            fturn(EN_K1 + CASE[c][1], 3);
            fframes(48);
            fturn(EN_PRESET, -1);
            fframes(48);
            if (TSEL->p[P_E7] != 3) { printf("edit %u: PRESETS from D5 -> %d, not D4\n", c, TSEL->p[P_E7]); return 1; }
        }
        da_page = 0;
        pnl_force_page = 0;
        dload(0);
    }
    {   /* GLIDE: the knob makes the track glide; the ARP pop-up changes the arp; HOME */
        int i;
        da_page = 0;
        pnl_force_page = 0;
        TSEL->p[P_GLIDE] = 0;
        for (i = 0; i < 10; i++)
            pnl_knob(1, 2);
        if (TSEL->p[P_GLIDE] <= 0) { printf("glide knob does not glide (%d)\n", TSEL->p[P_GLIDE]); return 1; }
        da_ar = 1;
        da_ar_turn(0, 1);                                 /* MODE: OFF -> UP */
        da_ar_turn(1, 1);
        da_ar_turn(4, 1);                                 /* HOLD on */
        if (!TSEL->p[P_AHOLD]) { printf("arp hold\n"); return 1; }
        da_ar_turn(5, 5);
        if (TSEL->p[P_AMODE] != 1) { printf("arp mode\n"); return 1; }
        ui.force = 1;
        da_draw();
        dump(dir, 12);
        da_ar = 0;
        TSEL->p[P_AMODE] = 0; TSEL->p[P_AHOLD] = 0;
        da_page = 5;
        da_goto(0);
        if (da_page != 0) { printf("home\n"); return 1; }
    }
    {   /* GLO: every control answers to its own CC (defaults valid, none twice), learning, the MIDI filters, the pop-ups */
        uint32_t n, m, bad = 0;
        da_cfg_load();
        for (n = 0; n < DA_NCC; n++) {
            if (!da_cc[n] || !da_cc_valid(da_cc[n])) { printf("cc default %u\n", n); return 1; }
            for (m = n + 1u; m < DA_NCC; m++)
                if (da_cc[n] == da_cc[m]) { printf("cc %u twice (%u, %u)\n", da_cc[n], n, m); return 1; }
        }
        for (n = 0; n < DA_NPG; n++) {                    /* (no control twice in the list) */
            for (m = n + 1u; m < DA_NPG; m++) {
                const pnlf_t *a = pnl_field(DA_CTL[n][0], DA_CTL[n][1]), *b = pnl_field(DA_CTL[m][0], DA_CTL[m][1]);
                if (DA_CTL[n][0] == 7u && DA_CTL[n][1] >= 4u && DA_CTL[m][0] == 7u && DA_CTL[m][1] >= 4u) {
                    /* (v0.6.0) MOD's switches: the DIRECT row's CC and the WHEEL row's, one switch, two positions */
                    if (DA_CTL[n][1] == DA_CTL[m][1]) { printf("control %u = %u (MOD)\n", n, m); return 1; }
                    continue;
                }
                if (a->kind == b->kind && a->a == b->a && a->b == b->b) { printf("control %u = %u (%s)\n", n, m, a->lb); return 1; }
            }
        }
        dload(0);
        for (n = 0; n < DA_NCC; n++) {                    /* a CC of each control moves it */
            uint32_t h0, h1;
            if (n < DA_NPG) {                             /* (a button of a group that is never off: another of it on first) */
                const pnlf_t *f = pnl_field(DA_CTL[n][0], DA_CTL[n][1]);
                if (f->kind == FK_RADIO && !(f->b & PNL_OFF))
                    pnl_write(f->a, (f->b & 127u) ? 0u : 1u);
            }
            da_ctl_apply(n, 0);
            h0 = state_hash();
            da_ctl_apply(n, 127);
            h1 = state_hash();
            if (h0 == h1) { const char *tg; char nm[16]; da_ctl_name(n, &tg, nm); printf("control %u (%s %s) ignores its CC\n", n, tg, nm); bad++; }
        }
        if (bad) return 1;
        dload(0);
        /* via the ISR's notes: CC74 -> VCF FREQ, CC31 -> the DCO's PULSE */
        da_cc_i = 0;
        da_gl = 0;
        fm_cc_rx[74] = 100;
        fm_cc_pend[74 >> 5] |= 1u << (74 & 31);
        da_cc_poll();
        if (duo_cur(0, TSEL->p[P_E7])[HR_FREQ] != 100) { printf("CC74 did not reach the VCF FREQ\n"); return 1; }
        dload(0);                                         /* H1 BRASS: no PULSE */
        fm_cc_rx[33] = 127;
        fm_cc_pend[33 >> 5] |= 1u << (33 & 31);
        da_cc_poll();
        if (!duo_cur(0, TSEL->p[P_E7])[HR_PULSE]) { printf("CC33 did not switch PULSE on\n"); return 1; }
        fm_cc_rx[31] = 127;                               /* 4': RANGE's third button */
        fm_cc_pend[31 >> 5] |= 1u << (31 & 31);
        da_cc_poll();
        if (duo_cur(0, TSEL->p[P_E7])[HR_RANGE] != 2u) { printf("CC31 did not set RANGE 4'\n"); return 1; }
        fm_cc_rx[43] = 127;                               /* CHORUS II on, then off below 64 */
        fm_cc_pend[43 >> 5] |= 1u << (43 & 31);
        da_cc_poll();
        if (duo_cur(0, TSEL->p[P_E7])[HR_CHO] != 2u) { printf("CC43 did not set CHORUS II\n"); return 1; }
        fm_cc_rx[43] = 0;
        fm_cc_pend[43 >> 5] |= 1u << (43 & 31);
        da_cc_poll();
        if (duo_cur(0, TSEL->p[P_E7])[HR_CHO] != 0u) { printf("CC43 at 0 did not turn the chorus off\n"); return 1; }
        fm_cc_rx[22] = 127;                               /* VOICES: the top third UNISON */
        fm_cc_pend[22 >> 5] |= 1u << (22 & 31);
        da_cc_poll();
        if (TSEL->p[P_VOICE] != V_UNISON) { printf("CC22 did not set UNISON\n"); return 1; }
        TSEL->p[P_VOICE] = V_MONO;
        /* learn: in the MIDI CC list the next CC is taken for the highlighted line */
        da_gl = 2;
        da_cc_i = 3;
        fm_cc_pend[0] = fm_cc_pend[1] = fm_cc_pend[2] = fm_cc_pend[3] = 0;
        fm_cc_pend[80 >> 5] |= 1u << (80 & 31);
        da_cc_poll();
        if (da_cc[3] != 80) { printf("learn: %u\n", da_cc[3]); return 1; }
        /* the filter: USB 1, MIDI 2, BT 3 */
        fm_midi_src = 0; fm_midi_ch = 0;
        fm_bt = 1;
        if (!fm_midi_ok(1, 5) || fm_midi_ok(2, 5) || fm_midi_ok(3, 5)) { printf("src USB\n"); return 1; }
        fm_midi_src = 1;
        if (fm_midi_ok(1, 5) || !fm_midi_ok(2, 5)) { printf("src MIDI\n"); return 1; }
        fm_midi_src = 3;
        if (!fm_midi_ok(1, 0) || !fm_midi_ok(2, 0) || !fm_midi_ok(3, 0)) { printf("src ALL\n"); return 1; }
        fm_midi_ch = 3;
        if (!fm_midi_ok(1, 2) || fm_midi_ok(1, 3) || fm_midi_ok(1, 0)) { printf("channel 3\n"); return 1; }
        fm_midi_ch = 0;
        /* the pop-ups */
        da_page = 1;
        da_gl = 1; da_gl_row = 0; fm_midi_src = 3; ui.force = 1; da_draw(); dump(dir, 13);
        da_gl = 2; da_cc_i = 20; ui.force = 1; da_draw(); dump(dir, 14);
        da_gl = 3; ui.force = 1; da_draw(); dump(dir, 15);
        da_gl = 0; fm_midi_src = 3;
        da_ar = 1; ui.force = 1; da_draw(); dump(dir, 16);
        da_ar = 0;
        da_cfg_load();
    }
    {   /* the preset's number and pop-up, an edited one, pitch bend ranges, the mod wheel */
        char num[8], nm[16];
        uint32_t k;
        da_init();
        da_gl = 0; da_ar = 0; da_sv = 0;
        dload(4);
        da_track_preset();
        da_preset_label(num, nm);
        if (strcmp(num, "H5") || strcmp(nm, "ORGAN") || !da_pp_on()) { printf("label %s %s pop %d\n", num, nm, da_pp_on()); return 1; }
        ui.force = 1; da_draw(); dump(dir, 17);
        fm1_ms += 1600;
        if (da_pp_on()) { printf("pop-up stays\n"); return 1; }
        pnl_write(HR_TUNE, 70);                           /* edited: SLOT OWN, the number stays, the name says OWN */
        da_track_preset();
        da_preset_label(num, nm);
        if (strcmp(num, "H5") || da_pp_on() || strcmp(nm, "OWN")) { printf("edited label %s %s\n", num, nm); return 1; }
        for (k = 0; k < DUO_NFACTORY; k++) {              /* every number H1..H12 */
            char want[4] = {'H', 0, 0, 0};
            fmt_int(want + 1, (int32_t)k + 1);
            dload(k);
            da_track_preset();
            da_preset_label(num, nm);
            if (strcmp(num, want) || strcmp(nm, DUO_PRESETS[k].name)) { printf("label %u: %s %s\n", k, num, nm); return 1; }
        }
        for (k = 0; k < 4; k++) {                         /* GLO > PITCH BEND */
            static const int UP[4] = {2, 12, 2, 2}, DN[4] = {2, 12, 12, 24};
            fm_bend_mode = (uint8_t)k;
            midi_event(0xE0u, 0, 127, 127);
            if (midi_bend_target[0] != UP[k] * 256) { printf("bend up mode %u: %d\n", k, midi_bend_target[0]); return 1; }
            midi_event(0xE0u, 0, 0, 0);
            if (midi_bend_target[0] != -DN[k] * 256) { printf("bend down mode %u: %d\n", k, midi_bend_target[0]); return 1; }
            midi_event(0xE0u, 0, 0, 64);
            if (midi_bend_target[0] != 0) { printf("bend centre\n"); return 1; }
        }
        fm_bend_mode = 0;
        midi_event(0xB0u, 0, 1, 127);                     /* the mod wheel (CC1) reaches the track */
        if (trk[0].mw != 127) { printf("mod wheel not stored (%d)\n", trk[0].mw); return 1; }
        midi_event(0xB0u, 0, 1, 0);
        if (trk[0].mw != 0) { printf("mod wheel back\n"); return 1; }
    }
    {   /* buttons: ARP tap / hold, SEQ + REC + PLAY, the lit keys, GLO */
        uint32_t sig, k, i;
        panel_init();
        da_init();
        dload(0);                                         /* D1: a tap of ARP turns on UP */
        trk[0].p[P_AMODE] = 0; trk[0].p[P_AHOLD] = 0; da_ar = 0;
        fpress(B_ARP);
        if (trk[0].p[P_AMODE] != 1 || !da_ar) { printf("arp tap on (%d)\n", trk[0].p[P_AMODE]); return 1; }
        fpress(B_ARP);
        if (trk[0].p[P_AMODE] != 0) { printf("arp tap off\n"); return 1; }
        fpress(B_ARP);
        fhold(B_ARP);
        if (!trk[0].p[P_AHOLD] || trk[0].p[P_AMODE] != 1) { printf("arp hold: hold %d mode %d\n", trk[0].p[P_AHOLD], trk[0].p[P_AMODE]); return 1; }
        fhold(B_ARP);
        if (trk[0].p[P_AHOLD]) { printf("arp hold off\n"); return 1; }
        fframes(4500);
        if (da_ar) { printf("arp pop-up stays\n"); return 1; }
        trk[0].p[P_AMODE] = 0;
        /* the sequencer */
        fpress(B_SEQ);
        if (!da_sq) { printf("seq pop-up\n"); return 1; }
        fpress(B_REC);
        if (!da_sq_rec) { printf("rec\n"); return 1; }
        input_on(&trk[0], 60, 100); input_on(&trk[0], 64, 100); input_on(&trk[0], 67, 100);
        trk_all_off(&trk[0]);
        if (da_sq_cur != 3 || trk[0].step[0].note[0] != 60 || trk[0].step[2].note[0] != 67 || trk[0].p[P_SLEN] != 3) { printf("seq record %d\n", da_sq_cur); return 1; }
        fpress(B_REC);
        if (da_sq_rec) { printf("rec off\n"); return 1; }
        trk[0].p[P_LRATE] = 110;                          /* CLOCK LFO (the default): a fast LFO, a fast 1/16 (20 Hz) */
        fpress(B_PLAY);
        if (transport_req != 1) { printf("play request\n"); return 1; }
        for (i = 0; i < 400; i++) { events_block(CTL); mix_block((int32_t[2 * CTL]){0}, CTL); }
        if (!song.playing) { printf("not playing\n"); return 1; }
        {
            uint32_t seen = 0, lit = 0;
            for (i = 0; i < 1200; i++) {
                int32_t o[2 * CTL];
                mix_block(o, CTL);
                seen |= 1u << (trk[0].seq_idx % 3u);
                lit |= da_sound_keys();
            }
            if (seen != 7u) { printf("seq steps seen %u\n", seen); return 1; }
            if (!lit) { printf("no key lit while playing\n"); return 1; }
        }
        ui.force = 1; da_draw(); dump(dir, 18);
        fpress(B_PLAY);
        events_block(CTL);
        if (song.playing) { printf("stop\n"); return 1; }
        fpress(B_REC);                                    /* a take of 16 ends by itself */
        for (k = 0; k < 20u; k++) input_on(&trk[0], 50u + k, 100);
        trk_all_off(&trk[0]);
        if (da_sq_rec || trk[0].p[P_SLEN] != 16 || trk[0].step[15].note[0] != 65) { printf("take of 16 (%d)\n", trk[0].p[P_SLEN]); return 1; }
        ui.force = 1; da_draw(); dump(dir, 19);
        fpress(B_SEQ);
        if (da_sq) { printf("seq close\n"); return 1; }
        /* the keys of a sounding note light */
        trk_note_on(&trk[0], kb_map(&trk[0], 5), 100);
        if (!((da_sound_keys() >> 5) & 1u)) { printf("key led\n"); return 1; }
        trk_all_off(&trk[0]);
        da_gl = 1; da_gl_row = 0; fm_midi_src = 3;
        fturn(EN_ALGO, 1);
        if (fm_midi_src != 3) { printf("src max\n"); return 1; }
        fturn(EN_ALGO, -1); fturn(EN_ALGO, -1); fturn(EN_ALGO, -1);
        if (fm_midi_src != 0) { printf("src min\n"); return 1; }
        fturn(EN_SELECT, -1);
        if (da_gl_row != 7) { printf("rows wrap\n"); return 1; }   /* (v0.8.7: eight lines, ABOUT the last) */
        da_gl = 1; da_gl_row = 3; fm_bend_mode = 0;       /* PITCH BEND draws at once */
        sig = da_signature();
        fturn(EN_ALGO, 1);
        if (fm_bend_mode != 1 || da_signature() == sig) { printf("bend redraw\n"); return 1; }
        da_gl = 1; da_gl_row = 1; fturn(EN_SELECT, 1);    /* GLO order: MIDI IN, CHANNEL, MIDI CC, PITCH BEND, USB AUDIO, SCOPE, SYSTEM, ABOUT */
        if (da_gl_row != 2) { printf("MIDI CC is row 2\n"); return 1; }
        ui.force = 1; da_draw(); dump(dir, 40);
        fturn(EN_ALGO, 1);
        if (da_gl != 2) { printf("MIDI CC opens\n"); return 1; }
        da_gl = 1; da_gl_row = 7; fturn(EN_ALGO, 1);
        if (da_gl != 3) { printf("ABOUT opens\n"); return 1; }
        {   /* SCOPE (v0.3.5): opens from row 4; a sine in the scope's ring draws inside the box, triggered on its rising
             * zero crossing and redrawn with time alone (no signature change); the page's knobs still turn; either encoder
             * goes back */
            uint32_t n, lit = 0, top = 240, bot = 0, x, y;
            int32_t before;
            da_page = 0;
            da_gl = 1; da_gl_row = 5; fturn(EN_ALGO, 1);
            if (da_gl != 4) { printf("SCOPE opens\n"); return 1; }
            for (n = 0; n < SCOPE_N; n++)                  /* 3 cycles over the ring, full scale */
                scope_buf[(scope_w + n) & (SCOPE_N - 1u)] = (int16_t)(30000.0 * sin(6.2831853 * 3.0 * (n + 40u) / SCOPE_N));
            ui.force = 1; da_draw(); dump(dir, 41);
            for (y = DA_SC_Y; y < DA_SC_Y + DA_SC_H; y++)
                for (x = DA_SC_X; x < DA_SC_X + DA_SC_W; x++)
                    if (host_screen[y * 240u + x] == swap16(DA_OR)) {
                        lit++;
                        if (y < top) top = y;
                        if (y > bot) bot = y;
                    }
            if (lit < DA_SC_W || bot - top < DA_SC_H - 20u) { printf("SCOPE: no full-height trace (%u px, %u..%u)\n", lit, top, bot); return 1; }
            {   /* the first column at the zero line, going up: the trigger */
                uint32_t cy = DA_SC_Y + DA_SC_H / 2u, hit = 0;
                for (y = cy - 4u; y <= cy + 4u; y++)
                    hit |= host_screen[y * 240u + DA_SC_X] == swap16(DA_OR);
                if (!hit) { printf("SCOPE: not triggered at 0\n"); return 1; }
            }
            for (n = 0; n < SCOPE_N; n++)
                scope_buf[n] = 0;
            fm1_ms += 40u; da_draw();                      /* silence: a flat line, with time alone */
            lit = 0;
            for (y = DA_SC_Y; y < DA_SC_Y + DA_SC_H; y++)
                for (x = DA_SC_X; x < DA_SC_X + DA_SC_W; x++)
                    lit += host_screen[y * 240u + x] == swap16(DA_OR) && (y < DA_SC_Y + DA_SC_H / 2u - 2u || y > DA_SC_Y + DA_SC_H / 2u + 3u);
            if (lit) { printf("SCOPE: not redrawn (%u px off the line)\n", lit); return 1; }
            before = TSEL->p[P_GLIDE];
            fturn(EN_K1 + 1u, 3);                          /* CTRL's second knob, GLIDE */
            if (TSEL->p[P_GLIDE] == before || da_gl != 4) { printf("SCOPE: the knobs do not turn (%d)\n", TSEL->p[P_GLIDE]); return 1; }
            fturn(EN_SELECT, 1);
            if (da_gl != 1) { printf("scope SELECT\n"); return 1; }
            da_gl = 4; fturn(EN_ALGO, -1);
            if (da_gl != 1) { printf("scope ALGO\n"); return 1; }
        }
        da_gl = 3; fturn(EN_ALGO, 1);
        if (da_gl != 1) { printf("about ALGO\n"); return 1; }
        da_gl = 3; fturn(EN_SELECT, 1);
        if (da_gl != 1) { printf("about SELECT\n"); return 1; }
        da_gl = 0;
        fm_bend_mode = 0;
        {   /* FX: the cursor walks onto the four EDIT buttons; ALGORITHM opens each pop-up, K1..K4 edit its four values */
            static const uint8_t PMAP[4][4] = {{P_REV, G_RTYPE, G_RSIZE, G_RDAMP}, {P_DLY, G_DTIME, G_DRREV, G_DFDBK},
                                               {P_CHOR, G_ENGGO, G_CDEPTH, G_CRATE}, {P_DIST, DP_DTYPE, DP_DTONE, DP_DOUT}};   /* (v0.9.5: DRIVE's
                                                                                                            * TYPE TONE OUTPUT the sound's bytes) */
#define FXV(q, k) ((k) == 0u ? TSEL->p[PMAP[q][0]] : (q) == 3u ? (int32_t)pnl_byte(PMAP[q][k]) : song.g[PMAP[q][k]])
            uint32_t q;
            da_ar = 0; da_page = PNL_FXPG; pnl_cur[PNL_FXPG] = 3; pnl_fx = 0;
            for (q = 0; q < 4u; q++) {
                fturn(EN_SELECT, 1); fframes(64);
                if (pnl_cur[PNL_FXPG] != 4u + q) { printf("FX cursor %u -> %u\n", q, pnl_cur[PNL_FXPG]); return 1; }
                fturn(EN_ALGO, 1); fframes(64);
                if (pnl_fx != q + 1u) { printf("EDIT %u opens pop-up %u\n", q, pnl_fx); return 1; }
                for (k = 0; k < 4u; k++) {
                    int32_t b4;
                    uint32_t g0;
                    if (k == 0u) TSEL->p[PMAP[q][0]] = 30; else if (q == 3u) pnl_write(PMAP[q][k], k == 1u ? 0u : 64u); else song.g[PMAP[q][k]] = GP[PMAP[q][k]].def;
                    b4 = FXV(q, k);
                    g0 = da_signature();
                    fturn(EN_K1 + k, 1); fframes(64);
                    fturn(EN_K1 + k, 1); fframes(64);
                    if (FXV(q, k) == b4) { printf("FX pop-up %u knob %u does not move (%d)\n", q, k, (int)b4); return 1; }
                    if (da_signature() == g0) { printf("FX pop-up %u knob %u: no redraw\n", q, k); return 1; }
                }
                ui.force = 1; da_draw(); dump(dir, 20 + (int)q);
                fpress(B_FX);                             /* FX again: the next pop-up (after the last, the page) */
                if (pnl_fx != (q < 3u ? q + 2u : 0u)) { printf("FX cycles %u -> %u\n", q, pnl_fx); return 1; }
#if FELUCCA_DUO_ONLY
                if (q == 3u) {                            /* (v0.9.9) after the last pop-up, the master EQ; FX again: the page */
                    if (!da_eq) { printf("FX after DRIVE: no EQ\n"); return 1; }
                    fpress(B_FX);
                    if (da_eq || pnl_fx) { printf("FX after the EQ: %u %u\n", da_eq, pnl_fx); return 1; }
                }
#endif
                pnl_fx = 0; pnl_cur[PNL_FXPG] = (uint8_t)(4u + q);
            }
            {   /* (v0.9.5) REVERB's KEY: SELECT reaches it only while TYPE is GATED; ALGORITHM sets it; drawn */
                uint32_t sel, seen = 0;
                da_page = PNL_FXPG; pnl_fx = 1; pnl_cur[PNL_FXPG + 1] = 0;
                song.g[G_RTYPE] = 1; song.g[G_SYNC] = 0;
                for (sel = 0; sel < 6u; sel++) { fturn(EN_SELECT, 1); fframes(32); seen |= 1u << pnl_cur[PNL_FXPG + 1]; }
                if (seen != 15u) { printf("REVERB HALL: SELECT reached %x\n", seen); return 1; }
                song.g[G_RTYPE] = 5; seen = 0;
                for (sel = 0; sel < 5u; sel++) { fturn(EN_SELECT, 1); fframes(32); seen |= 1u << pnl_cur[PNL_FXPG + 1]; if (pnl_cur[PNL_FXPG + 1] == 4u) break; }
                if (pnl_cur[PNL_FXPG + 1] != 4u) { printf("REVERB GATED: SELECT never on KEY (%x)\n", seen); return 1; }
                fturn(EN_ALGO, 1); fframes(64); fturn(EN_ALGO, 1); fframes(64);
                if (song.g[G_SYNC] != 2) { printf("KEY: ALGO -> %d\n", song.g[G_SYNC]); return 1; }
                ui.force = 1; da_draw(); dump(dir, 24);
                song.g[G_RTYPE] = 1; fframes(32);
                if (pnl_cur[PNL_FXPG + 1] > 3u) { printf("KEY left with GATED: cursor %u\n", pnl_cur[PNL_FXPG + 1]); return 1; }
                song.g[G_SYNC] = 0; pnl_fx = 0;
                printf("app: REVERB KEY: SELECT reaches it with GATED only, ALGO sets TRACK 2, drawn ok\n");
            }
            {   /* a type's names: the five reverbs, seven delays, three choruses, three drives */
                char v[16]; uint32_t n;
                static const struct { uint8_t id; uint8_t n; const char *last; } TY[4] = {{G_RTYPE, 6, "GATED"}, {G_DTIME, 7, "REVERSE"}, {G_ENGGO, 3, "MULTI"}, {G_SYNC, 5, "TRACK 4"}};
                for (n = 0; n < 4u; n++) {
                    str_cpy(v, GP[TY[n].id].names[GP[TY[n].id].max], 16);
                    if (GP[TY[n].id].max + 1 != TY[n].n || strcmp(v, TY[n].last)) { printf("type list %u: %d '%s'\n", n, GP[TY[n].id].max + 1, v); return 1; }
                }
            }
            {   /* TAP TEMPO (SCL in the delay pop-up): two taps 500 ms apart set the delay TIME to ~500 ms and do not leave the page */
                int32_t ms;
                pnl_fx = 2; da_page = PNL_FXPG;
                fm1_ms += 3000u; fpress(B_SCL);
                fm1_ms += 500u - 32u; fpress(B_SCL);
                ms = dly_ms(song.g[G_DRREV]);
                if (da_page != PNL_FXPG || ms < 480 || ms > 520) { printf("tap tempo: page %d, %d ms\n", da_page, (int)ms); return 1; }
                pnl_fx = 0;
            }
        }
        da_page = 0;
        fpress(B_SCL);                                    /* SCL: DCO, HPF, then DCO again */
        if (da_page != 2) { printf("SCL -> DCO (%d)\n", da_page); return 1; }
        fpress(B_SCL);
        if (da_page != 3) { printf("SCL -> HPF (%d)\n", da_page); return 1; }
        fpress(B_SCL);
        if (da_page != 2) { printf("SCL -> DCO again (%d)\n", da_page); return 1; }
        fpress(B_EDIT);                                   /* EDIT: VCF */
        if (da_page != 4) { printf("EDIT -> VCF (%d)\n", da_page); return 1; }
        fpress(B_ENV);                                    /* ENV: ENV */
        if (da_page != 5) { printf("ENV -> ENV (%d)\n", da_page); return 1; }
        fpress(B_LFO);                                    /* LFO and HOME: CTRL, both lit */
        da_leds();
        if (da_page != 0) { printf("LFO -> CTRL (%d)\n", da_page); return 1; }
        fpress(B_LFO);
        if (da_page != 1) { printf("LFO again -> LFO (%d)\n", da_page); return 1; }
        fpress(B_HOME);
        if (da_page != 0) { printf("HOME -> CTRL (%d)\n", da_page); return 1; }
    }
    {   /* the battery icon bottom right: four bars, red on the last one, a bolt on USB power */
        static const struct { int32_t raw, usb, bars, red, bolt; } B[6] = {
            {0, 0, 4, 0, 0}, {600, 0, 4, 0, 0}, {570, 0, 3, 0, 0}, {540, 0, 2, 0, 0}, {500, 0, 1, 1, 0}, {500, 1, 1, 1, 1}};
        uint32_t k, bad = 0;
        for (k = 0; k < 6u; k++) {
            uint32_t b, red = 0, bolt = 0, lit = 0, i;
            song.batt_raw = B[k].raw;
            usb.config = (uint8_t)B[k].usb;
            usb.suspended = 0;
            da_page = 3;
            ui.force = 1;
            da_draw();
            for (b = 0; b < 4u; b++) {                    /* the bar's centre pixel: 4 bars of 4 x 6 px from x 203, y 229..234 */
                uint16_t c = swap16(host_screen[231u * 240u + 203u + 5u * b + 1u]);
                lit += c != swap16(DA_PANEL) && (c >> 11) > 12u;
            }
            for (i = 0; i < 25u * 10u; i++) {
                uint16_t c = host_screen[(227u + i / 25u) * 240u + 201u + i % 25u];
                red += c == swap16(DA_RED);
                bolt += c == swap16(DA_OR);
            }
            if ((int32_t)lit != B[k].bars && !B[k].bolt) { printf("battery raw %d: %u bars lit, wanted %d\n", B[k].raw, lit, B[k].bars); bad++; }
            if ((red > 0u) != (B[k].red != 0)) { printf("battery raw %d: red %u, wanted %d\n", B[k].raw, red, B[k].red); bad++; }
            if (B[k].bolt && !bolt) { printf("battery raw %d usb %d: no bolt\n", B[k].raw, B[k].usb); bad++; }
        }
        usb.config = 0;
        song.batt_raw = 0;
        if (bad) return 1;
    }
    printf("app_test: ok\n");
    return 0;
}
