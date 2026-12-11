/* SPDX-License-Identifier: GPL-3.0-only
 * HERA's pages as drawn (duo_app.c, ui_panel.c), each a PNM in DIR: build/host/hera_screens DIR
 *   hera_page_N.ppm: page N (CTRL LFO DCO HPF VCF ENV FX) with a sound loaded and a chord held (the ENV playhead);
 * a quick look at the screens: the full UI checks are app_test.c's. */
#define UI_TEST_NO_MAIN 1
#define FELUCCA_DUO_ONLY 1
#include "ui_test.c"
#include "../firmware/src/duo_app.c"
#include <stdio.h>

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

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    uint32_t pg, i, cur[7] = {5, 1, 4, 4, 5, 0, 2};
    static int32_t b[CTL];
    char nm[32];
    for (i = 0; i < G_COUNT; i++)
        song.g[i] = GP[i].def;                              /* main.c's power-on globals */
    for (pg = 0; pg < NTRK; pg++)                           /* (felucca_init's track defaults) */
        for (i = 0; i < P_E0; i++)
            trk[pg].p[i] = TP[i].def;
    panel_init();
    da_init();
    TSEL->user = 0;
    apply_preset_to(TSEL, 1);                               /* H2 STRINGS */
    TSEL->p[P_E7] = (int16_t)duo_slot_of(1);
    da_factory_extras(TSEL, 1);
    TSEL->p[P_MUTE] = 0;
    trk_note_on(TSEL, 60, 100);
    trk_note_on(TSEL, 64, 100);
    for (i = 0; i < 300u; i++)                              /* (0.2 s: the attack under way) */
        track_render(TSEL, b, CTL);
    for (pg = 0; pg < 7u; pg++) {
        da_page = (uint8_t)pg;
        pnl_force_page = (int8_t)pg;
        pnl_cur[pg] = (uint8_t)cur[pg];
        ui.force = 1;
        da_draw();
        snprintf(nm, sizeof nm, "hera_page_%u", pg);
        dump(dir, nm);
    }
    printf("hera_screens: %s/hera_page_0..6.ppm (LEVEL %d)\n", dir, TSEL->p[P_LEVEL]);
    return 0;
}
