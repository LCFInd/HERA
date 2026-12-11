/* SPDX-License-Identifier: GPL-3.0-only */
/* Editor protocol: DUO's patch (EDITOR_PROTOCOL.md "DUO patches", cmds 82..84; the numbers FMini-1 used for its FMINI patch,
 * kept free for this). A patch travels as its DP_SIZE (32) bytes, each 7-bit (eng_duo.c DP_*), the same bytes a user
 * preset and a project keep. Targets: 0 a track's patch (index 0..3: the patch it plays, its own or the factory one its SLOT
 * names), 1 a factory sound (0..DUO_NFACTORY-1, read only), 2 a user preset's patch (0..UP_SLOTS-1, read only: UP_STORE
 * writes one from a track).
 *   82 DUO_GET   target, index           -> target, index, rc, [32 bytes]
 *   83 DUO_PUT   0, track, 32 bytes      -> 0, track, rc, [the 32 bytes as the device keeps them (each into its range)]
 *   84 DUO_LIST  -                       -> DP_SIZE, factory count, per factory sound: its name
 * rc: 0 done, 1 bad arguments, 2 none there (not a DUO track, an empty or non-DUO slot). A PUT makes the bytes the track's
 * own patch (SLOT OWN), heard at once, as a knob turned on the device does (ui_panel.c pnl_write).
 * While the editor watches (WATCH), a change of the selected track's patch on the device (a knob, a switch, a sound
 * loaded) is pushed as an unrequested DUO_GET reply (0, track, 0, 32 bytes), at most once per 20 ms. */
enum { ED_DUO_GET = 82, ED_DUO_PUT, ED_DUO_LIST };
enum { ED_DUO_TRACK, ED_DUO_FACTORY, ED_DUO_USER };

static struct {
    uint8_t p[DP_SIZE];                                    /* what the editor was last told (or sent) */
    uint8_t sel;
    uint16_t t;
} ed_duo_w;

static const uint8_t *ed_duo_track(uint32_t tr) { return duo_cur(tr % NTRK, trk[tr % NTRK].p[P_E7]); }

static void ed_duo_shadow(void)
{
    memcpy(ed_duo_w.p, ed_duo_track(song.sel), DP_SIZE);
    ed_duo_w.sel = song.sel;
}

static void ed_duo_bytes(const uint8_t *p)
{
    uint32_t i;
    for (i = 0; i < DP_SIZE; i++)
        ed_b(p[i]);
}

/* (ed_sync) the selected track's patch changed on the device: push it; 1 = a frame went out */
static int ed_duo_push(uint32_t now)
{
    const uint8_t *p;
    if (trk[song.sel % NTRK].eng_req != ENGI_DUO)
        return 0;
    p = ed_duo_track(song.sel);
    if (ed_duo_w.sel == song.sel && !memcmp(p, ed_duo_w.p, DP_SIZE))
        return 0;
    if ((uint16_t)(now - ed_duo_w.t) < 20u || !ed_room())
        return 0;                                          /* (coalesced: a knob's turn goes out as its latest value) */
    ed_duo_shadow();
    ed_duo_w.t = (uint16_t)now;
    ed_begin(ED_DUO_GET);
    ed_b(ED_DUO_TRACK);
    ed_b(song.sel);
    ed_b(0);
    ed_duo_bytes(ed_duo_w.p);
    ed_send();
    return 1;
}

static int ed_duo_handle(uint32_t cmd, const uint8_t *a, uint32_t n)
{
    uint8_t pk[FM6_PACKED];
    const uint8_t *p = 0;
    uint32_t i, rc;
    switch (cmd) {
    case ED_DUO_GET:
        rc = n != 2u ? 1u : 0u;
        if (!rc && a[0] == ED_DUO_TRACK && a[1] < NTRK)
            p = trk[a[1]].eng_req == ENGI_DUO ? ed_duo_track(a[1]) : 0, rc = p ? 0u : 2u;
        else if (!rc && a[0] == ED_DUO_FACTORY && a[1] < DUO_NFACTORY)
            p = DUO_FACTORY[a[1]];
        else if (!rc && a[0] == ED_DUO_USER && a[1] < UP_SLOTS)
            rc = up_used(a[1]) && up_rec(a[1])->engine == ENGI_DUO && !upf_get(a[1], pk) ? (p = pk, 0u) : 2u;
        else
            rc = 1;
        ed_b(n ? a[0] : 127u); ed_b(n > 1u ? a[1] : 127u); ed_b(rc);
        if (!rc)
            ed_duo_bytes(p);
        return 1;
    case ED_DUO_PUT:
        rc = n != 2u + DP_SIZE || a[0] != ED_DUO_TRACK || a[1] >= NTRK ? 1u : trk[a[1]].eng_req != ENGI_DUO ? 2u : 0u;
        ed_b(n ? a[0] : 127u); ed_b(n > 1u ? a[1] : 127u); ed_b(rc);
        if (rc)
            return 1;
        duo_set_patch(a[1], a + 2);                        /* (sanitized: every byte into its range, the format current) */
        trk[a[1]].p[P_E7] = DUO_OWN;
        ed_known(a[1], P_E7);                              /* (no CHANGED echo of the SLOT the editor's write set) */
        if (a[1] == song.sel) {
            ed_duo_shadow();                               /* (no push echo) */
            ed_duo_w.t = (uint16_t)fm1_ms;
        }
        ui.force = 1;
        ed_duo_bytes(duo_patch[a[1]]);
        return 1;
    case ED_DUO_LIST:
        if (n)
            return 0;
        ed_b(DP_SIZE);
        ed_b(DUO_NFACTORY);
        for (i = 0; i < DUO_NFACTORY; i++)
            ed_str(DUO_PRESETS[i].name, 16);
        return 1;
    }
    return 0;
}
