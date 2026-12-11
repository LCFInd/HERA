/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* A song uses the sequences of four saved projects, with the current sounds.
 * Sources are copied in the main loop before PLAY. The ISR changes only their
 * index and five timing parameters; the editable steps stay untouched.
 *
 * Lanes (1.2): a section (a row) names the slot each track plays (core.h chain_row_t). Each track reads its steps (with
 * CHANCE, RATCH, NUDGE), its automation and locks, LEN / DIV / SWING / GATE and QUANTIZE from its own slot's copy for
 * that track only; all four slots in use are copied before PLAY (chain_prepare: the four sources were there already
 * for whole rows, so lanes cost no more RAM). Sections keep one boundary for all four tracks: a section lasts `repeat`
 * loops of its clock track (chain_clock): the first track that is not silent there (track 1 when it plays: every song
 * before lanes counts as it did), or, every track silent, a 4/4 bar (CHAIN_SIL_*). At each section all four tracks
 * start together from their step 1, as rows always did.
 * A silent track ("-", CHAIN_SILENT) plays nothing in that section: at its start the track's sequenced notes are
 * released (seq_release, as at every section) and its automation goes back to the sound's own values (motion_restore);
 * no step, automation or lock of any slot plays there. Live keys and the arp still play it (the sound stays). */
typedef struct {
    step_t step[NTRK][NSTEP];
    int16_t timing[NTRK][4];
    uint8_t qnt[NTRK];                       /* each track's QUANTIZE (P_SQNT) as saved */
    motion_store_t motion;
} chain_pattern_t;
static chain_config_t chain_config;
static struct {
    chain_pattern_t source[4];
    chain_config_t config;
    int16_t timing[NTRK][4];                 /* the editable LEN DIV SWING GATE and QUANTIZE, back on STOP */
    uint8_t qnt[NTRK];
    volatile uint8_t armed, running, row, remaining;
    uint8_t lane[NTRK];                      /* the slot each track plays in this section, CHAIN_SILENT none */
    uint8_t clk;                             /* the track whose loop counts the section (chain_clock) */
    uint8_t rec;
    uint32_t carry;
} chain;
/* a silent lane: its steps (empty: nothing plays) and its timing (a 4/4 bar of 1/16: the section's length when every
 * track is silent) */
static const step_t chain_silent[NSTEP] = {{{0}}};
#define CHAIN_SIL_LEN 16
#define CHAIN_SIL_DIV 2                      /* 1/16 */

static void seq_release(track_t *t);
static void seq_stop(void);
static uint32_t div_samples(uint32_t div);
static uint32_t step_samples(const track_t *t, uint32_t period, uint32_t idx);

static chain_row_t chain_row_of(uint32_t slot, uint32_t repeat)   /* a section with all four tracks on one slot */
{
    chain_row_t r;
    memset(r.slot, (int)slot, sizeof r.slot);
    r.repeat = (uint8_t)repeat;
    return r;
}
static void chain_defaults(chain_config_t *c)
{
    uint32_t i;
    memset(c, 0, sizeof *c);
    for (i = 0; i < CHAIN_ROWS; i++)
        c->row[i].repeat = 1;
}
static int chain_valid(const chain_config_t *c)
{
    uint32_t i, k;
    if (c->count > CHAIN_ROWS)
        return 0;
    for (i = 0; i < c->count; i++) {
        for (k = 0; k < NTRK; k++)
            if (c->row[i].slot[k] > CHAIN_SILENT)
                return 0;
        if (!c->row[i].repeat || c->row[i].repeat > 16u)
            return 0;
    }
    return 1;
}
/* the chain of FUN6..FUN9 (rows {slot, repeat}) -> today's: each row a section with the four tracks on its slot. 0: not
 * a valid one (as chain_valid then) */
static int chain_from_v9(chain_config_t *c, const chain_v9_t *o)
{
    uint32_t i;
    chain_defaults(c);
    if (o->count > CHAIN_ROWS)
        return 0;
    for (i = 0; i < o->count; i++) {
        if (o->row[i].slot >= 4u || !o->row[i].repeat || o->row[i].repeat > 16u)
            return 0;
        c->row[i] = chain_row_of(o->row[i].slot, o->row[i].repeat);
    }
    c->count = o->count;
    return 1;
}
/* the track whose loops count section r's length: the first one not silent; every track silent: track 1 (a bar) */
static uint32_t chain_clock(const chain_row_t *r)
{
    uint32_t k;
    for (k = 0; k < NTRK; k++)
        if (r->slot[k] < CHAIN_SILENT)
            return k;
    return 0;
}
/* a track parameter a playing song sets from its slots (the editor and the pages leave it alone meanwhile) */
static int chain_owns(uint32_t id) { return (id >= P_SLEN && id <= P_SGATE) || id == P_SQNT; }
#if FELUCCA_DUO_ONLY
/* DUO's sequencer (duo_app.c, the SEQ pop-up). v0.9.0: four DUO tracks, each its own sound and four patterns of 16 steps
 * in its 64 (A steps 1..16, B 17..32, C 33..48, D 49..64; v0.4..v0.8 track 1 alone, A and B). duo_pat[k] is the pattern the
 * SEQ pop-up edits and asks for on track k (the main loop writes it), duo_pat_play[k] the one the sequencer reads: it
 * follows duo_pat at once when stopped, else as the pattern starts again (seq.c seq_tick, duo_seq_step); 4 (CHAIN_SILENT):
 * a SONG section's "-", the track plays nothing. duo_mute: bit k, track k's sequence is silent (HOME held + key: the keys
 * still play it). duo_trn[k]: the keyboard's transposition of track k's steps (seq.c key_on, seq_step), in semitones, the
 * key's note (OCT included) from middle C, up to 3 octaves either way; duo_trn_keys: the keys transpose while it plays
 * (SETUP > KEYS), duo_trn_latch: a transposition stays when the key is let go (SETUP > TRANSPOSE); duo_trn_held: the keys
 * holding one (bit k: key k).
 * SONG (v0.9.0, the SEQ pop-up's SONG page): with duo_song_on and sections, PLAY plays chain_config's sections in turn,
 * then from the first again. Felucca's chain (its rows: the PROJECT slot each track plays) is reused as it is stored, a
 * slot read as the track's pattern (0..3 A..D, CHAIN_SILENT "-"): Felucca's own chain never runs in DUO (nothing arms
 * it). A section lasts its repeats of its clock track's pattern (chain_clock: the first not silent); on that track's last
 * step of the last repeat the next section's patterns are asked for (duo_song.req), and every track takes them as its
 * own pattern starts again, so the four change together (patterns of one LENGTH: on the same step) */
static volatile uint8_t duo_pat[NTRK], duo_pat_play[NTRK];
static volatile uint8_t duo_mute, duo_solo;          /* bit k: track k's sequence muted / soloed (v0.9.1: any solo: the
                                                        * tracks not soloed are silent) */
static int duo_silenced(uint32_t k) { return ((duo_mute >> k) & 1u) || (duo_solo && !((duo_solo >> k) & 1u)); }
static volatile int8_t duo_trn[NTRK];
static volatile uint8_t duo_trn_keys = 1, duo_trn_latch = 1;
static uint32_t duo_trn_held;
static volatile uint8_t duo_song_on;
static struct { uint8_t row, left, clk, req[NTRK]; } duo_song;   /* the ISR's: the section playing, its repeats left */
#define DUO_PATLEN 16u
static int duo_song_live(void) { return duo_song_on && chain_config.count && chain_valid(&chain_config); }
/* section r: what each track asks for, and the track that counts it */
static void duo_song_section(uint32_t r)
{
    const chain_row_t *w = &chain_config.row[r % CHAIN_ROWS];
    uint32_t k;
    duo_song.row = (uint8_t)r;
    duo_song.left = (uint8_t)(w->repeat ? w->repeat : 1u);
    duo_song.clk = (uint8_t)chain_clock(w);
    for (k = 0; k < NTRK; k++)
        duo_song.req[k] = w->slot[k];
}
/* PLAY (seq_start), and stopped: the song from its first section */
static void duo_song_start(void)
{
    uint32_t k;
    duo_song_section(0);
    for (k = 0; k < NTRK; k++)
        duo_pat_play[k] = duo_song.req[k];
}
/* track k's step changed (seq_tick: seq_idx is the step it enters; top: PLAY's first) */
static void duo_seq_step(track_t *t, uint32_t k, uint32_t len, uint32_t top)
{
    if (!duo_song_live()) {
        if (!t->seq_idx)
            duo_pat_play[k] = duo_pat[k];                 /* the pattern asked for, from its first step */
        return;
    }
    if (!t->seq_idx)
        duo_pat_play[k] = duo_song.req[k];                /* the section's (asked for a step ago) */
    if (k != duo_song.clk)
        return;
    if (!t->seq_idx && !top) {                            /* the clock track's pattern again: a repeat gone */
        if (duo_song.left > 1u)
            duo_song.left--;
        else
            duo_song_section((duo_song.row + 1u) % chain_config.count);   /* the next (asked for a step ago: the same) */
    }
    if (t->seq_idx == len - 1u && duo_song.left == 1u) { /* the last step of the last repeat: the next section asked for */
        const chain_row_t *w = &chain_config.row[(duo_song.row + 1u) % chain_config.count];
        uint32_t j;
        for (j = 0; j < NTRK; j++)
            duo_song.req[j] = w->slot[j];
    }
}
#endif
static const step_t *seq_steps(const track_t *t)
{
    uint32_t k = (uint32_t)(t - trk), s;
#if FELUCCA_DUO_ONLY
    s = duo_pat_play[k & 3u];
    return s >= 4u || duo_silenced(k & 3u) ? chain_silent : t->step + DUO_PATLEN * s;
#endif
    if (!chain.running)
        return t->step;
    s = chain.lane[k];
    return s < 4u ? chain.source[s].step[k] : chain_silent;
}
static void motion_restore(track_t *t);
/* a section starts (chain_start, chain_tick: once a section, not per block; not inlined: off the audio ISR's loop) */
static __attribute__((noinline)) void chain_apply(void)
{
    uint32_t i;
    const chain_row_t *r = &chain.config.row[chain.row];
    chain.clk = (uint8_t)chain_clock(r);
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        uint32_t s = r->slot[i];
        chain.lane[i] = (uint8_t)(s < 4u ? s : CHAIN_SILENT);
        seq_release(t);
        motion_restore(t);
        if (s < 4u) {
            memcpy(&t->p[P_SLEN], chain.source[s].timing[i], sizeof chain.timing[i]);
            t->p[P_SQNT] = chain.source[s].qnt[i];
        } else {
            t->p[P_SLEN] = CHAIN_SIL_LEN;
            t->p[P_SDIV] = CHAIN_SIL_DIV;
            t->p[P_SSWING] = 0;
            t->p[P_SQNT] = 1;
        }
        t->seq_idx = (uint16_t)(t->p[P_SLEN] - 1);
        t->seq_pos = 0x7FFFFFFFu;
        t->rh_n = t->rskip_n = 0;
    }
}
static void chain_start(void)
{
    uint32_t i;
    if (!chain.armed)
        return;
    chain.rec = song.rec;
    song.rec = 0;
    for (i = 0; i < NTRK; i++) {
        memcpy(chain.timing[i], &trk[i].p[P_SLEN], sizeof chain.timing[i]);
        chain.qnt[i] = (uint8_t)trk[i].p[P_SQNT];
    }
    chain.row = 0;
    chain.remaining = chain.config.row[0].repeat;
    chain.carry = 0;
    chain.running = 1;
    chain.armed = 0;
    chain_apply();
}
static void chain_stop(void)
{
    uint32_t i;
    chain.armed = 0;
    if (!chain.running)
        return;
    for (i = 0; i < NTRK; i++) {
        memcpy(&trk[i].p[P_SLEN], chain.timing[i], sizeof chain.timing[i]);
        trk[i].p[P_SQNT] = chain.qnt[i];
    }
    song.rec = chain.rec;
    chain.running = 0;
}
static void chain_tick(uint32_t n)
{
    const track_t *t = &trk[chain.clk % NTRK];
    uint32_t length;
    if (!chain.running || t->seq_pos >= 0x7FFFFFFFu || t->seq_idx + 1u != (uint32_t)t->p[P_SLEN])
        return;
    length = step_samples(t, div_samples((uint32_t)t->p[P_SDIV]), t->seq_idx);
    if (t->seq_pos + n < length)
        return;
    if (chain.remaining > 1u) {
        chain.remaining--;
        return;
    }
    if (chain.row + 1u >= chain.config.count) {
        seq_stop();
        return;
    }
    chain.carry = t->seq_pos + n - length;
    chain.row++;
    chain.remaining = chain.config.row[chain.row].repeat;
    chain_apply();
}
