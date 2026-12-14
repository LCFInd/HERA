/* SPDX-License-Identifier: GPL-3.0-only
 * HERA (firmware/src/eng_hera.c) on the host through hostsim.c, against tools/hera_model.py's numbers.
 *   build/host/hera_test [WAVDIR]
 * 1. every factory patch plays a phrase of chords: audible, bounded, every voice free after its release; WAVDIR a render each.
 * 2. the DCO: pitch, RANGE (16' 8' 4'), the sub an octave down, the pulse's width (MANUAL 50.84 % .. 2.84 %, LFO moving
 *    it), the measured shapes (each wave's shelf), levels (the mix, the fall up the keyboard), the saw band-limited (little energy off the harmonic grid at a high note).
 * 3. the VCF: the response on noise against the model (-12 dB at the cutoff, 24 dB an octave above), FREQ's law, KYBD
 *    tracking 1:1, self-oscillation at RESONANCE 127 on the cutoff's pitch, none at 90.
 * 4. the envelope: the attack's and the release's times at 0 / 64 / 127 against the model; GATE mode.
 * 5. six voices at once (a seventh steals), the LFO DELAY's fade.
 * 6. the HPF's four positions and the chorus (I and II: stereo, their LFO rates).
 * 7. stress: random patches, keys and bends stay bounded and end silent (run it under ASan / UBSan too). */
#define HERA_SPREAD 0
#include <stdint.h>
/* the DCO before the VCF (eng_hera.c's tap): one voice's mixer, while dco_on */
#define DCO_MAX 132300u
static double dco_tap[DCO_MAX];
static uint32_t dco_n;
static int dco_on;
#define HERA_DCO_TAP(b, n) do { uint32_t i_; for (i_ = 0; dco_on && i_ < (n) && dco_n < DCO_MAX; i_++) dco_tap[dco_n++] = (b)[i_]; } while (0)
#define main hostsim_main
#include "hostsim.c"
#undef main
#include <ctype.h>
#include <complex.h>

static int bad;
static void check(const char *what, int ok)
{
    printf("hera: %-100s %s\n", what, ok ? "ok" : "FAIL");
    bad += !ok;
}

static void reset_all(void)
{
    memset(trk, 0, sizeof trk);
    memset(eng_mem, 0, sizeof eng_mem);
    memset(duo_eff, 0, sizeof duo_eff);
    memset(hera_sm, 0, sizeof hera_sm);
    memset(hera_cho, 0, sizeof hera_cho);
    memset(hera_cho_buf, 0, sizeof hera_cho_buf);
    hera_sm_ok = 0;
    host_tracks_init();
}

static void quiet_fx(track_t *t)
{
    t->p[P_CHOR] = t->p[P_DLY] = t->p[P_REV] = t->p[P_DIST] = 0;
}

static void render(double *y, uint32_t n)
{
    static int32_t b[CTL];
    uint32_t i, k;
    for (i = 0; i < n; i += CTL) {
        memset(b, 0, sizeof b);
        track_render(&trk[0], b, CTL);
#if FELUCCA_CPU2
        track_lfo_end(&trk[0]);
#endif
        for (k = 0; k < CTL && i + k < n; k++)
            y[i + k] = b[k];
    }
}
/* the track's stereo after hera_post (HPF, chorus): l, r */
static void render_post(double *l, double *r, uint32_t n)
{
    static int32_t b[CTL], sd[CTL];
    uint32_t i, k;
    for (i = 0; i < n; i += CTL) {
        int st;
        memset(b, 0, sizeof b);
        track_render(&trk[0], b, CTL);
#if FELUCCA_CPU2
        track_lfo_end(&trk[0]);
#endif
        st = hera_post(&trk[0], b, sd, CTL);
        for (k = 0; k < CTL && i + k < n; k++) {
            l[i + k] = b[k] + (st ? sd[k] : 0);
            r[i + k] = b[k] - (st ? sd[k] : 0);
        }
    }
}

static void wav_write2(const char *path, const double *l, const double *r, uint32_t n)
{
    FILE *f = fopen(path, "wb");
    double pk = 1;
    uint32_t i;
    if (!f)
        return;
    for (i = 0; i < n; i++)
        pk = fmax(pk, fmax(fabs(l[i]), fabs(r[i])));
    wav_hdr(f, n);
    for (i = 0; i < n; i++)
        wav_put(f, (int32_t)lrint(l[i] / pk * 29000.0), (int32_t)lrint(r[i] / pk * 29000.0));
    fclose(f);
}

/* ---------------------------------------------------------------- spectrum --- */
#define NF 16384
static double ps[NF / 2];
static void spectrum(const double *y, uint32_t n)
{
    static double re[NF], im[NF];
    uint32_t i, j, len, a, k;
    for (k = 0; k < NF / 2; k++)
        ps[k] = 0;
    for (a = 0; a + NF <= n; a += NF / 2) {
        for (i = 0; i < NF; i++) {
            double w = 0.35875 - 0.48829 * cos(2 * M_PI * i / NF) + 0.14128 * cos(4 * M_PI * i / NF) - 0.01168 * cos(6 * M_PI * i / NF);
            re[i] = y[a + i] * w;
            im[i] = 0;
        }
        for (i = 1, j = 0; i < NF; i++) {
            uint32_t bit = NF >> 1;
            for (; j & bit; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j) {
                double t = re[i]; re[i] = re[j]; re[j] = t;
                t = im[i]; im[i] = im[j]; im[j] = t;
            }
        }
        for (len = 2; len <= NF; len <<= 1) {
            double ang = -2 * M_PI / len;
            for (i = 0; i < NF; i += len)
                for (j = 0; j < len / 2; j++) {
                    double wr = cos(ang * j), wi = sin(ang * j);
                    double xr = re[i + j + len / 2] * wr - im[i + j + len / 2] * wi;
                    double xi = re[i + j + len / 2] * wi + im[i + j + len / 2] * wr;
                    re[i + j + len / 2] = re[i + j] - xr;
                    im[i + j + len / 2] = im[i + j] - xi;
                    re[i + j] += xr;
                    im[i + j] += xi;
                }
        }
        for (k = 0; k < NF / 2; k++)
            ps[k] += re[k] * re[k] + im[k] * im[k];
    }
}
/* the power around f (a third of an octave), dB */
static double band_db(double f)
{
    double bin = (double)FS / NF, e = 0;
    uint32_t k, a = (uint32_t)(f * 0.891 / bin), b = (uint32_t)(f * 1.122 / bin) + 1;
    for (k = a; k <= b && k < NF / 2; k++)
        e += ps[k];
    return 10 * log10(e + 1e-30);
}
static double off_grid_db(double f0, double top)
{
    double on = 0, off = 0, bin = (double)FS / NF;
    uint32_t k;
    for (k = 2; k < NF / 2 && k * bin < top; k++) {
        double h = k * bin / f0, dist = fabs(h - floor(h + 0.5)) * f0 / bin;
        if (dist <= 6)
            on += ps[k];
        else
            off += ps[k];
    }
    return 10 * log10(off / (on + off) + 1e-30);
}
static double peak_hz(double lo, double hi)
{
    double bin = (double)FS / NF, best = 0;
    uint32_t k, bk = 0;
    for (k = (uint32_t)(lo / bin); k < NF / 2 && k * bin < hi; k++)
        if (ps[k] > best) {
            best = ps[k];
            bk = k;
        }
    if (bk > 0 && bk + 1 < NF / 2) {                     /* (parabolic: between the bins) */
        double a = log(ps[bk - 1] + 1e-30), b = log(ps[bk] + 1e-30), c = log(ps[bk + 1] + 1e-30);
        return (bk + 0.5 * (a - c) / (a - 2 * b + c)) * bin;
    }
    return bk * bin;
}
static double rms_of(const double *y, uint32_t a, uint32_t b)
{
    double e = 0, m = 0;
    uint32_t i;
    for (i = a; i < b; i++)
        m += y[i];
    m /= b - a;
    for (i = a; i < b; i++)
        e += (y[i] - m) * (y[i] - m);
    return sqrt(e / (b - a));
}
static double pitch_of(const double *y, uint32_t a, uint32_t b)
{
    uint32_t i, nz = 0;
    double mean = 0, first = 0, last = 0;
    for (i = a; i < b; i++)
        mean += y[i];
    mean /= b - a;
    for (i = a + 1; i < b; i++) {
        double p = y[i - 1] - mean, q = y[i] - mean;
        if (p < 0 && q >= 0) {
            double pos = (double)i - 1 + (-p) / (q - p);
            if (!nz++)
                first = pos;
            last = pos;
        }
    }
    return nz > 2 ? (double)FS * (nz - 1) / (last - first) : 0;
}
static double hz_of(int note) { return 440.0 * pow(2, (note - 69) / 12.0); }
static double cut_of(int v) { return 440.0 * pow(2, (HERA_CUT[v] / 16.0 - 69) / 12.0); }   /* FREQ's cutoff (the table's law) */

/* track 0 = HERA playing patch pv as its own; base: SAW, 8', the VCF open and flat, ENV held, VCA at 0 dB, no chorus */
static uint8_t pv[DP_SIZE];
static void setup_own(uint32_t mode)
{
    reset_all();
    host_preset(&trk[0], ENGI_HERA, 0);
    trk[0].p[P_E7] = DUO_OWN;
    trk[0].p[P_VOICE] = (int16_t)mode;
    quiet_fx(&trk[0]);
    duo_set_patch(0, pv);
}
static void base_patch(void)
{
    memset(pv, 0, sizeof pv);
    pv[HR_FREQ] = 127;
    pv[HR_VCA] = 106;                                   /* 0 dB */
    pv[HR_S] = 127;
    pv[HR_RANGE] = 1;
    pv[HR_SAW] = 1;
    pv[HR_HPF] = 1;
    pv[HR_TUNE] = 64;
    pv[DP_DTONE] = pv[DP_DOUT] = 64;
}

#define SEC(x) ((uint32_t)((x) * FS) / CTL * CTL)   /* (whole blocks: a render never drops the rest of one) */
static double ybuf[SEC(14)], ybr[SEC(14)];

/* the time the level y (its rms over 2 ms windows) takes to first reach `frac` of `ref` from sample a */
static double t_reach(const double *y, uint32_t a, uint32_t b, double ref, double frac, int down)
{
    uint32_t i, w = 100;                                /* (about a period of the 440 Hz the tests play) */
    for (i = a; i + w < b; i += w / 4) {
        double r = rms_of(y, i, i + w);
        if (down ? r <= ref * frac : r >= ref * frac)
            return (double)(i + w / 2 - a) / FS;
    }
    return -1;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : 0;
    uint32_t pi, i, q;

    /* 1. the factory patches: four three-note chords and a held one */
    for (pi = 0; pi < DUO_NFACTORY; pi++) {
        static const uint8_t CH[4][3] = {{48, 52, 55}, {45, 48, 52}, {41, 45, 48}, {43, 47, 50}};
        uint32_t n = 0, k, j;
        double pk = 0, e = 0, tail = 0;
        char what[160];
        reset_all();
        host_preset(&trk[0], ENGI_HERA, pi);
        trk[0].p[P_VOICE] = DUO_PRESETS[pi].mono ? V_MONO : V_POLY;
        quiet_fx(&trk[0]);
        for (k = 0; k < 4; k++) {
            for (j = 0; j < 3; j++)
                trk_note_on(&trk[0], CH[k][j] + 12u, 100);
            render(ybuf + n, SEC(0.9));
            n += SEC(0.9);
            for (j = 0; j < 3; j++)
                trk_note_off(&trk[0], CH[k][j] + 12u);
            render(ybuf + n, SEC(0.1));
            n += SEC(0.1);
        }
        render(ybuf + n, SEC(8.0));
        n += SEC(8.0);
        for (i = 0; i < SEC(4); i++) {
            pk = fmax(pk, fabs(ybuf[i]));
            e += ybuf[i] * ybuf[i];
        }
        for (i = n - SEC(0.2); i < n; i++)
            tail = fmax(tail, fabs(ybuf[i]));
        for (k = 0, j = 0; k < NVOICE; k++)
            j += trk[0].v[k].active;
        snprintf(what, sizeof what, "patch %2u %-11s: audible (rms %.0f), bounded (peak %.0f), silent after (tail %.0f, voices %u)",
                 pi, DUO_PRESETS[pi].name, sqrt(e / SEC(4)), pk, tail, j);
        check(what, sqrt(e / SEC(4)) > 300 && pk < 4 * 65536.0 && tail < 2 && !j);
        if (dir) {   /* the stereo render, with the HPF and the chorus */
            char path[512], nm[32];
            uint32_t c;
            reset_all();
            host_preset(&trk[0], ENGI_HERA, pi);
            trk[0].p[P_VOICE] = DUO_PRESETS[pi].mono ? V_MONO : V_POLY;
            for (n = 0, k = 0; k < 4; k++) {
                for (j = 0; j < 3; j++)
                    trk_note_on(&trk[0], CH[k][j] + 12u, 100);
                render_post(ybuf + n, ybr + n, SEC(0.9));
                n += SEC(0.9);
                for (j = 0; j < 3; j++)
                    trk_note_off(&trk[0], CH[k][j] + 12u);
                render_post(ybuf + n, ybr + n, SEC(0.1));
                n += SEC(0.1);
            }
            render_post(ybuf + n, ybr + n, SEC(3.0));
            n += SEC(3.0);
            for (c = 0; DUO_PRESETS[pi].name[c] && c < 31; c++)
                nm[c] = DUO_PRESETS[pi].name[c] == ' ' ? '_' : (char)tolower((unsigned char)DUO_PRESETS[pi].name[c]);
            nm[c] = 0;
            snprintf(path, sizeof path, "%s/hera_%02u_%s.wav", dir, pi + 1, nm);
            wav_write2(path, ybuf, ybr, n);
        }
    }

    /* 2. the DCO */
    {
        static const struct { uint8_t note, range; } P[4] = {{69, 1}, {57, 1}, {69, 0}, {69, 2}};
        for (q = 0; q < 4; q++) {
            double f, want = hz_of(P[q].note) * (P[q].range == 0 ? 0.5 : P[q].range == 2 ? 2.0 : 1.0);
            char what[128];
            base_patch();
            pv[HR_RANGE] = P[q].range;
            setup_own(V_MONO);
            trk_note_on(&trk[0], P[q].note, 100);
            render(ybuf, SEC(1.2));
            f = pitch_of(ybuf, SEC(0.2), SEC(1.2));
            snprintf(what, sizeof what, "DCO: note %u, RANGE %s: %.2f Hz (%.2f; within 1 cent)", P[q].note,
                     P[q].range == 0 ? "16'" : P[q].range == 1 ? "8'" : "4'", f, want);
            check(what, fabs(1200 * log2(f / want)) < 1);
        }
    }
    {   /* the sub alone: an octave under the key, a square (no even harmonics) */
        double f, h2, h3, h1, fs0 = hz_of(57) / 2;
        char what[128];
        base_patch();
        pv[HR_SAW] = 0;
        pv[HR_SUB] = 127;
        setup_own(V_MONO);
        trk_note_on(&trk[0], 57, 100);
        render(ybuf, SEC(2.5));
        f = pitch_of(ybuf, SEC(0.2), SEC(2.2));
        spectrum(ybuf + SEC(0.2), SEC(2.2));
        h1 = band_db(fs0);
        h2 = band_db(2 * fs0);
        h3 = band_db(3 * fs0);
        snprintf(what, sizeof what, "SUB: %.2f Hz (%.2f), a square: 2nd harmonic %.1f dB, 3rd %.1f dB under the 1st", f, fs0, h1 - h2, h1 - h3);
        check(what, fabs(1200 * log2(f / fs0)) < 1 && h1 - h2 > 40 && fabs(h1 - h3 - 9.5) < 2);
    }
    {   /* the pulse's width: MANUAL 0 = 50.84 % (the measured DCO), 64 ~ 27 %, 127 = 2.84 % (from its harmonics: d and 1 - d alike) */
        static const uint8_t PW[3] = {0, 64, 127};
        static const double WANT[3] = {0.5084, 0.5084 - 0.48 * 64 / 127.0, 0.5084 - 0.48};
        for (q = 0; q < 3; q++) {
            double duty, r21, hs;
            uint32_t a = SEC(0.3), b = SEC(2.3);
            char what[128];
            base_patch();
            pv[HR_SAW] = 0;
            pv[HR_PULSE] = 1;
            pv[HR_PWMM] = 1;
            pv[HR_PWM] = PW[q];
            pv[HR_RANGE] = 0;
            setup_own(V_MONO);
            trk_note_on(&trk[0], 36, 100);
            render(ybuf, b);
            /* from the 2nd harmonic against the 1st (a pulse of width d: |cos(pi d)|), the pulse's shelf taken out */
            spectrum(ybuf + a, b - a);
            hs = cabs(0.364 + 0.636 / (1 + I * 2 / 3.07)) / cabs(0.364 + 0.636 / (1 + I / 3.07));
            r21 = pow(10, (band_db(2 * hz_of(24)) - band_db(hz_of(24))) / 20) / hs;
            duty = acos(fmin(1, r21)) / M_PI;
            snprintf(what, sizeof what, "PULSE, PWM MANUAL %u: width %.3f (%.3f)", PW[q], duty, WANT[q]);
            check(what, fabs(duty - (WANT[q] < 0.5 ? WANT[q] : 1 - WANT[q])) < 0.01);
        }
    }
    {   /* the measured DCO (tools/hera_model.py), at the mixer (before the VCF: its input's tanh is an estimate): each
         * wave's shelf against the model at harmonics 2 .. 9 over three octaves, the level's fall up the keyboard, the
         * mix's weights */
        static const uint8_t NT[3] = {36, 48, 60};
        static const struct { const char *nm; double a, r; int saw, odd, h[3]; } W[2] = {
            {"SAW", 0.468, 2.14, 1, 0, {2, 3, 6}}, {"PULSE", 0.364, 3.07, 0, 1, {3, 5, 9}}};
        static double sv[66150], pvv[66150];   /* (SEC(1.5)) */
        double f36 = 0, f60 = 0, ss_ = 0, pp = 0, sp_ = 0, ms = 0, mp = 0, det, ws, wp;
        uint32_t w;
        char what[200];
        for (w = 0; w < 2; w++)
            for (q = 0; q < 3; q++) {
                double f0 = hz_of(NT[q]), h1, worst = 0, d[3];
                uint32_t k;
                base_patch();
                pv[HR_SAW] = (uint8_t)W[w].saw;
                pv[HR_PULSE] = (uint8_t)!W[w].saw;
                setup_own(V_MONO);
                trk_note_on(&trk[0], NT[q], 100);
                dco_n = 0;
                dco_on = 1;
                render(ybuf, SEC(2.5));
                dco_on = 0;
                spectrum(dco_tap + SEC(0.2), SEC(2.2));
                h1 = band_db(f0);
                for (k = 0; k < 3; k++) {
                    int n = W[w].h[k];
                    double hm = cabs(W[w].a + (1 - W[w].a) / (1 + I * n / W[w].r)) / cabs(W[w].a + (1 - W[w].a) / (1 + I / W[w].r));
                    d[k] = band_db(n * f0) - h1 + 20 * log10(n) - 20 * log10(hm);
                    worst = fmax(worst, fabs(d[k]));
                }
                if (W[w].saw && NT[q] == 36)
                    f36 = h1;
                if (W[w].saw && NT[q] == 60)
                    f60 = h1;
                snprintf(what, sizeof what, "DCO %s at %.0f Hz: harmonics %d %d %d against the measured shelf: %+.2f %+.2f %+.2f dB",
                         W[w].nm, f0, W[w].h[0], W[w].h[1], W[w].h[2], d[0], d[1], d[2]);
                check(what, worst < 1.0);
            }
        snprintf(what, sizeof what, "DCO level: C2 %.2f dB over C4 (the measured %.2f)", f36 - f60, 2 * 0.94);
        check(what, fabs(f36 - f60 - 2 * 0.94) < 0.3);
        /* SAW + PULSE as a x SAW alone + b x PULSE alone (the same start: the same phases), as the recordings were */
        for (w = 0; w < 3; w++) {
            base_patch();
            pv[HR_SAW] = w != 1;
            pv[HR_PULSE] = w != 0;
            setup_own(V_MONO);
            trk_note_on(&trk[0], 48, 100);
            dco_n = 0;
            dco_on = 1;
            render(ybuf, SEC(1.5));
            dco_on = 0;
            memcpy(w == 0 ? sv : w == 1 ? pvv : ybuf, dco_tap, sizeof sv);
        }
        for (i = SEC(0.2); i < SEC(1.5); i++) {
            ss_ += sv[i] * sv[i]; pp += pvv[i] * pvv[i]; sp_ += sv[i] * pvv[i];
            ms += ybuf[i] * sv[i]; mp += ybuf[i] * pvv[i];
        }
        det = ss_ * pp - sp_ * sp_;
        ws = (ms * pp - mp * sp_) / det;
        wp = (mp * ss_ - ms * sp_) / det;
        snprintf(what, sizeof what, "DCO mix: SAW + PULSE = %.3f x SAW + %.3f x PULSE (the measured 0.645, 0.510)", ws, wp);
        check(what, fabs(ws - 0.515 / 0.799) < 0.02 && fabs(wp - 0.326 / 0.639) < 0.02);
    }
    {   /* the saw band-limited at a high note */
        double db;
        char what[128];
        base_patch();
        setup_own(V_MONO);
        trk_note_on(&trk[0], 96, 100);
        render(ybuf, SEC(2.5));
        spectrum(ybuf + SEC(0.2), SEC(2.2));
        db = off_grid_db(hz_of(96), 18000);
        {   /* a naive saw at the same pitch */
            double ph = 0, nv;
            for (i = 0; i < SEC(2.5); i++) {
                ph += hz_of(96) / FS;
                ph -= floor(ph);
                ybr[i] = 2 * ph - 1;
            }
            spectrum(ybr + SEC(0.2), SEC(2.2));
            nv = off_grid_db(hz_of(96), 18000);
            snprintf(what, sizeof what, "SAW at %.0f Hz: energy off the harmonic grid %.1f dB, a naive saw's %.1f (at least 12 dB less)", hz_of(96), db, nv);
            check(what, db < nv - 12);
        }
    }

    {   /* sounds saved before the measured laws keep their cutoffs and resonance: format 1 (v0.1.0, v0.2.0), format 2
         * (v0.3.0); format 3 keeps its bytes */
        uint8_t a[DP_SIZE], b[DP_SIZE], c[DP_SIZE];
        double pa, pb;
        char what[200];
        memcpy(a, DUO_FACTORY[0], DP_SIZE);
        a[HR_FMT] = 1;
        a[HR_FREQ] = 26;                                  /* 83 Hz on the first law */
        a[HR_RES] = 0;
        memcpy(b, a, DP_SIZE);
        b[HR_FMT] = 2;
        b[HR_FREQ] = 57;                                  /* 446 Hz, singing (k 4.37 on the old resonance law) */
        b[HR_RES] = 118;
        memcpy(c, b, DP_SIZE);
        c[HR_FMT] = HERA_FMT;
        duo_sanitize(a);
        duo_sanitize(b);
        duo_sanitize(c);
        pa = cut_of(a[HR_FREQ]) * pow(2, HERA_RSH[a[HR_RES]] / 192.0);
        pb = cut_of(b[HR_FREQ]) * pow(2, HERA_RSH[b[HR_RES]] / 192.0);
        snprintf(what, sizeof what, "old sounds: format 1 FREQ 26 -> %u (%.0f Hz, was 83); format 2 FREQ 57 RES 118 -> %u %u (%.0f Hz, was %.0f, k %.2f); format 3 kept",
                 a[HR_FREQ], pa, b[HR_FREQ], b[HR_RES], pb, cut_of(57), HERA_K[b[HR_RES]] / 4096.0);
        check(what, fabs(1200 * log2(pa / (20.0 * pow(2, 10.0 * 26 / 127.0)))) < 80 && fabs(1200 * log2(pb / cut_of(57))) < 80 &&
                    HERA_K[b[HR_RES]] >= 4 * 4096 && a[HR_FMT] == HERA_FMT && b[HR_FMT] == HERA_FMT && c[HR_FREQ] == 57 && c[HR_RES] == 118);
    }

    /* 3. FREQ's law against the measured cutoffs (tools/hera_model.py VCF_FREQ_HZ: noise through DCO-106 at RES 0) */
    {
        static const double M[5] = {25.7, 50.5, 774.9, 5285.9, 21814.6};   /* at FREQ 0, 25, 50, 75, 100 % */
        double worst = 0, got[5];
        char what[160];
        for (q = 0; q < 5; q++) {
            double x = 127.0 * q / 4, fr = x - floor(x);  /* (25 % is FREQ 31.75: between the table's steps, linearly) */
            int v = (int)floor(x), v1 = v < 127 ? v + 1 : 127;
            got[q] = 440.0 * pow(2, ((HERA_CUT[v] + (HERA_CUT[v1] - HERA_CUT[v]) * fr) / 16.0 - 69) / 12.0);
            worst = fmax(worst, fabs(1200 * log2(got[q] / M[q])));
        }
        snprintf(what, sizeof what, "VCF FREQ's law: 0 / 25 / 50 / 75 / 100 %% at %.1f / %.1f / %.0f / %.0f / %.0f Hz (the measured, worst %.0f cents)",
                 got[0], got[1], got[2], got[3], got[4], worst);
        check(what, worst < 10);
    }

    /* 3. the VCF on noise: the response re the open filter at the cutoff and an octave above */
    {
        static const uint8_t FQ[3] = {48, 64, 80};
        static double open_[SEC(4)];
        for (q = 0; q < 3; q++) {
            double fc = cut_of(FQ[q]), r_lo, r_c, r_o, r_o2, o_lo, o_c, o_o, o_o2;
            char what[200];
            base_patch();
            pv[HR_SAW] = 0;
            pv[HR_NOISE] = 64;
            setup_own(V_MONO);
            trk_note_on(&trk[0], 60, 100);
            render(open_, SEC(4));
            spectrum(open_ + SEC(0.2), SEC(3.8));
            o_lo = band_db(fc / 4); o_c = band_db(fc); o_o = band_db(fc * 2); o_o2 = band_db(fc * 4);
            pv[HR_FREQ] = FQ[q];
            setup_own(V_MONO);
            trk_note_on(&trk[0], 60, 100);
            render(ybuf, SEC(4));
            spectrum(ybuf + SEC(0.2), SEC(3.8));
            r_lo = band_db(fc / 4) - o_lo; r_c = band_db(fc) - o_c; r_o = band_db(fc * 2) - o_o; r_o2 = band_db(fc * 4) - o_o2;
            snprintf(what, sizeof what, "VCF FREQ %u (%.0f Hz): %+.1f dB at fc/4, %+.1f at fc (-12), %+.1f at 2fc, %+.1f at 4fc (24 dB/oct)",
                     FQ[q], fc, r_lo, r_c, r_o, r_o2);
            check(what, fabs(r_lo) < 2 && fabs(r_c + 12) < 3 && r_o < -20 && r_o2 - r_o < -18);
        }
    }
    {   /* RESONANCE against the measurements (tools/hera_model.py RES_*: noise through DCO-106) at 25, 50, 75 %: the bass
         * it takes, and the response 100 Hz .. 3 kHz re RES 0 against the measured model's (the ladder with the measured k at
         * the cutoff lifted as measured, at the measured bass), third-octave bands */
        static const struct { uint8_t v; double bass, cents, k; } R[3] = {{32, -3.73, 16.9, 1.38}, {64, -5.73, 56.2, 2.37},
                                                                         {95, -7.39, 138.3, 3.20}};
        static double ref_ps[NF / 2];
        double b0 = 0, fc = cut_of(64), bin = (double)FS / NF;
        uint32_t k;
        for (q = 0; q < 4; q++) {
            double bass = 0, err = 0, worst = 0, f;
            int nb = 0;
            char what[200];
            base_patch();
            pv[HR_SAW] = 0;
            pv[HR_NOISE] = 64;
            pv[HR_FREQ] = 64;
            pv[HR_RES] = q ? R[q - 1].v : 0;
            setup_own(V_MONO);
            trk_note_on(&trk[0], 60, 100);
            render(ybuf, SEC(4));
            spectrum(ybuf + SEC(0.2), SEC(3.8));
            for (k = (uint32_t)(40 / bin); k <= (uint32_t)(150 / bin); k++)
                bass += ps[k];
            bass = 10 * log10(bass);
            if (!q) {
                b0 = bass;
                memcpy(ref_ps, ps, sizeof ref_ps);
                continue;
            }
            for (f = 100; f < 3000; f *= 1.26) {
                double e = 0, e0 = 0, w0 = f / fc, w1 = f / (fc * pow(2, R[q - 1].cents / 1200)), got, want;
                for (k = (uint32_t)(f * 0.891 / bin); k <= (uint32_t)(f * 1.122 / bin); k++) {
                    e += ps[k];
                    e0 += ref_ps[k];
                }
                got = 10 * log10(e / e0);
                want = R[q - 1].bass + 20 * log10((1 + R[q - 1].k) * cabs(cpow(1 + I * w0, 4)) / cabs(cpow(1 + I * w1, 4) + R[q - 1].k));
                err += (got - want) * (got - want);
                worst = fmax(worst, fabs(got - want));
                nb++;
            }
            snprintf(what, sizeof what, "RES %u: the bass %+.1f dB (the measured %+.1f); 100 Hz .. 3 kHz against the measured: rms %.1f dB, worst %.1f",
                     R[q - 1].v, bass - b0, R[q - 1].bass, sqrt(err / nb), worst);
            check(what, fabs(bass - b0 - R[q - 1].bass) < 1.0 && sqrt(err / nb) < 1.5);
        }
    }
    {   /* self-oscillation: RESONANCE 127 sings over the cutoff (measured: 236 cents), KYBD 127 an octave for an octave; 90 does not sing */
        double f1, f2, a1, a90, h2, h3;
        char what[240];
        base_patch();
        pv[HR_SAW] = 0;
        pv[HR_RES] = 127;
        pv[HR_KYBD] = 127;
        pv[HR_FREQ] = 74;
        setup_own(V_MONO);
        trk_note_on(&trk[0], 60, 100);
        render(ybuf, SEC(2.5));
        a1 = rms_of(ybuf, SEC(1), SEC(2.5));
        spectrum(ybuf + SEC(0.3), SEC(2.2));
        f1 = peak_hz(50, 15000);
        h2 = band_db(2 * f1) - band_db(f1);
        h3 = band_db(3 * f1) - band_db(f1);
        setup_own(V_MONO);
        trk_note_on(&trk[0], 72, 100);
        render(ybuf, SEC(2.5));
        spectrum(ybuf + SEC(0.3), SEC(2.2));
        f2 = peak_hz(50, 15000);
        pv[HR_RES] = 90;
        setup_own(V_MONO);
        trk_note_on(&trk[0], 60, 100);
        render(ybuf, SEC(2.5));
        a90 = rms_of(ybuf, SEC(1), SEC(2.5));
        snprintf(what, sizeof what, "RES 127 sings: %.0f Hz (the cutoff %.0f), a key an octave up %.0f Hz (x%.3f), level %.0f, 2nd %.0f dB 3rd %.0f dB (the measured -55, -73); RES 90 silent (%.1f)",
                 f1, cut_of(74) * pow(2, HERA_RSH[127] / 192.0), f2, f2 / f1, a1, h2, h3, a90);
        check(what, fabs(1200 * log2(f1 / (cut_of(74) * pow(2, HERA_RSH[127] / 192.0)))) < 80 && fabs(f2 / f1 - 2) < 0.03 && a1 > 2000 && a90 < 5);
    }

    /* 4. the envelope (VCA ENV, the VCF open) against the measurements (tools/hera_model.py ENV_*: DCO-106): the attack's
     * curve at A 0 / 64 / 127; the decay's and the release's curve at -6 / -20 / -40 dB at 64 (its -20 dB time and the shared
     * curve: 0.343, 1, 1.720); RELEASE 0; SUSTAIN's level; a retrigger in the release; the old patches' times */
    {
        static const struct { uint8_t v; double t; } AT[3] = {{0, 0.0016}, {64, 0.3557}, {127, 3.4607}};   /* whole, s */
        for (q = 0; q < 3; q++) {
            double T = AT[q].t, ref, t10, t50, t90;
            uint32_t off = SEC(T + 0.35);
            char what[200];
            base_patch();
            pv[HR_A] = AT[q].v;
            pv[HR_D] = 127;                               /* (the decay to SUSTAIN 127 slow: the peak held after it) */
            setup_own(V_MONO);
            trk_note_on(&trk[0], 69, 100);
            render(ybuf, off);
            ref = rms_of(ybuf, off - SEC(0.1), off);
            t10 = t_reach(ybuf, 0, off, ref, 0.1, 0);
            t50 = t_reach(ybuf, 0, off, ref, 0.5, 0);
            t90 = t_reach(ybuf, 0, off, ref, 0.9, 0);
            snprintf(what, sizeof what, "ENV ATTACK %3u: 10 / 50 / 90 %% at %.4f / %.4f / %.4f s (the measured %.4f / %.4f / %.4f)", AT[q].v,
                     t10, t50, t90, 0.2128 * T, 0.6280 * T, 0.9318 * T);
            check(what, AT[q].v ? fabs(t10 / (0.2128 * T) - 1) < 0.12 && fabs(t50 / (0.6280 * T) - 1) < 0.06 && fabs(t90 / (0.9318 * T) - 1) < 0.06
                                : t90 >= 0 && t90 < 0.005);
        }
    }
    {
        static const double LV[3] = {-6, -20, -40}, U[3] = {0.343, 1.0, 1.720};
        double ref, t[3], worst;
        uint32_t k, off, len;
        int w;
        char what[220];
        for (w = 0; w < 2; w++) {                         /* 0: DECAY 64 (SUSTAIN 0), 1: RELEASE 64 (let go at 0.3 s) */
            double T20 = w ? 1.6431 : 1.6906;             /* (the measured, at 50 %: 64 is 50.4 %) */
            base_patch();
            if (w)
                pv[HR_R] = 64;
            else {
                pv[HR_D] = 64;
                pv[HR_S] = 0;
            }
            setup_own(V_MONO);
            trk_note_on(&trk[0], 69, 100);
            off = w ? SEC(0.3) : SEC(0.01);
            len = off + SEC(3.6);
            render(ybuf, off);
            if (w)
                trk_note_off(&trk[0], 69);
            render(ybuf + off, len - off);
            ref = w ? rms_of(ybuf, off - SEC(0.1), off) : rms_of(ybuf, SEC(0.003), SEC(0.01));
            for (worst = 0, k = 0; k < 3; k++) {
                t[k] = t_reach(ybuf, off, len, ref, pow(10, LV[k] / 20), 1) + (w ? 0 : (double)off / FS);   /* (the decay: from the key) */
                worst = fmax(worst, fabs(t[k] / (U[k] * T20) - 1));
            }
            snprintf(what, sizeof what, "ENV %s 64: -6 / -20 / -40 dB at %.3f / %.3f / %.3f s (the measured %.3f / %.3f / %.3f)",
                     w ? "RELEASE" : "DECAY", t[0], t[1], t[2], U[0] * T20, T20, U[2] * T20);
            check(what, worst < 0.08);
        }
    }
    {   /* RELEASE 0 (DCO-106's: -20 dB in 46 ms); SUSTAIN 64's level (0.937 x 64 / 127 of the peak) */
        double ref, t20, hold, pk;
        char what[200];
        base_patch();
        setup_own(V_MONO);
        trk_note_on(&trk[0], 69, 100);
        render(ybuf, SEC(0.3));
        trk_note_off(&trk[0], 69);
        render(ybuf + SEC(0.3), SEC(0.5));
        ref = rms_of(ybuf, SEC(0.2), SEC(0.3));
        t20 = t_reach(ybuf, SEC(0.3), SEC(0.8), ref, 0.1, 1);
        base_patch();
        pv[HR_D] = 127;
        setup_own(V_MONO);
        trk_note_on(&trk[0], 69, 100);
        render(ybuf, SEC(0.3));
        pk = rms_of(ybuf, SEC(0.2), SEC(0.3));
        base_patch();
        pv[HR_S] = 64;
        setup_own(V_MONO);
        trk_note_on(&trk[0], 69, 100);
        render(ybuf, SEC(0.5));
        hold = rms_of(ybuf, SEC(0.4), SEC(0.5));
        snprintf(what, sizeof what, "ENV RELEASE 0: -20 dB at %.1f ms (the measured 46.0); SUSTAIN 64 at %.3f of the peak (the measured %.3f)",
                 t20 * 1000, hold / pk, 0.937 * 64 / 127);
        check(what, fabs(t20 / 0.046 - 1) < 0.15 && fabs(hold / pk - 0.937 * 64 / 127) < 0.01);
    }
    {   /* a key struck again in the release: the attack starts where the release is (no jump), and rises */
        double a0, a1, a2;
        char what[200];
        base_patch();
        pv[HR_A] = 64;
        pv[HR_R] = 64;
        setup_own(V_MONO);
        trk_note_on(&trk[0], 69, 100);
        render(ybuf, SEC(0.8));
        trk_note_off(&trk[0], 69);
        render(ybuf + SEC(0.8), SEC(0.5));
        trk_note_on(&trk[0], 69, 100);
        render(ybuf + SEC(1.3), SEC(0.4));
        a0 = rms_of(ybuf, SEC(1.3) - SEC(0.01), SEC(1.3));
        a1 = rms_of(ybuf, SEC(1.3), SEC(1.3) + SEC(0.01));
        a2 = rms_of(ybuf, SEC(1.6), SEC(1.7));
        snprintf(what, sizeof what, "ENV retrigger in the release: %.0f just before, %.0f just after (%.2f dB), %.0f after 0.3 s", a0, a1,
                 20 * log10(a1 / a0), a2);
        check(what, fabs(20 * log10(a1 / a0)) < 1.0 && a2 > 1.3 * a1);
    }
    {   /* a sound of format 3 (v0.4.0) keeps its times: ATTACK whole, DECAY and RELEASE to -40 dB */
        uint8_t a[DP_SIZE];
        double ta0, ta1, td0, td1;
        char what[200];
        memcpy(a, DUO_FACTORY[0], DP_SIZE);
        a[HR_FMT] = 3;
        a[HR_A] = 72;
        a[HR_D] = 80;
        a[HR_R] = 76;
        duo_sanitize(a);
        ta0 = 0.0015 * pow(3.0 / 0.0015, 72 / 127.0);
        ta1 = (double)(1u << 24) * CTL / ((double)HERA_ENVA[a[HR_A]] * FS);
        td0 = 0.0015 * pow(12.0 / 0.0015, 80 / 127.0) * 40 / 60;
        td1 = 1.720 * (double)(1u << 22) * CTL / ((double)HERA_ENVDU[a[HR_D]] * FS);
        snprintf(what, sizeof what, "old sounds' envelope: ATTACK 72 -> %u (%.3f s, was %.3f), DECAY 80 -> %u (-40 dB %.3f s, was %.3f), RELEASE 76 -> %u, format %u",
                 a[HR_A], ta1, ta0, a[HR_D], td1, td0, a[HR_R], a[HR_FMT]);
        check(what, fabs(log(ta1 / ta0)) < 0.15 && fabs(log(td1 / td0)) < 0.15 && a[HR_FMT] == HERA_FMT);
    }
    {   /* GATE: full at once, off at once, the envelope's slow attack ignored */
        double a0, a1, a2;
        char what[160];
        base_patch();
        pv[HR_VCAM] = 1;
        pv[HR_A] = 127;
        pv[HR_R] = 127;
        setup_own(V_MONO);
        trk_note_on(&trk[0], 69, 100);
        render(ybuf, SEC(0.5));
        trk_note_off(&trk[0], 69);
        render(ybuf + SEC(0.5), SEC(0.5));
        a0 = rms_of(ybuf, SEC(0.005), SEC(0.02));
        a1 = rms_of(ybuf, SEC(0.3), SEC(0.5));
        a2 = rms_of(ybuf, SEC(0.51), SEC(0.6));
        snprintf(what, sizeof what, "VCA GATE: at once (%.0f of %.0f in the first 20 ms), off at once (%.1f), the voice free", a0, a1, a2);
        check(what, a0 > 0.95 * a1 && a2 < 1 && !trk[0].v[0].active);
    }

    /* 5. six voices; the LFO DELAY */
    {
        uint32_t k, nv = 0;
        char what[128];
        base_patch();
        setup_own(V_POLY);
        for (k = 0; k < 7; k++)
            trk_note_on(&trk[0], 48 + 3 * k, 100);
        render(ybuf, SEC(0.3));
        for (k = 0; k < NVOICE; k++)
            nv += trk[0].v[k].active && trk[0].v[k].gate;
        snprintf(what, sizeof what, "POLY: seven keys held, %u voices sound (six)", nv);
        check(what, nv == 6);
    }
    {   /* DELAY 127: no vibrato at first, full after 3 s */
        double d0, d1;
        uint32_t w;
        char what[160];
        base_patch();
        pv[HR_DLFO] = 60;
        pv[HR_LFOD] = 127;
        setup_own(V_MONO);
        trk[0].p[P_LRATE] = 80;
        trk_note_on(&trk[0], 69, 100);
        render(ybuf, SEC(4.5));
        for (d0 = 1e9, d1 = 0, w = 0; w < 20; w++) {   /* the pitch's swing in 50 ms windows */
            double f = pitch_of(ybuf, SEC(0.05) + w * SEC(0.01), SEC(0.1) + w * SEC(0.01));
            (void)f;
        }
        {
            double lo = 1e9, hi = 0, lo2 = 1e9, hi2 = 0;
            for (w = 0; w < 20; w++) {
                double f = pitch_of(ybuf, SEC(0.02) + w * SEC(0.01), SEC(0.06) + w * SEC(0.01));
                lo = fmin(lo, f); hi = fmax(hi, f);
                f = pitch_of(ybuf, SEC(3.5) + w * SEC(0.04), SEC(3.54) + w * SEC(0.04));
                lo2 = fmin(lo2, f); hi2 = fmax(hi2, f);
            }
            d0 = 1200 * log2(hi / lo);
            d1 = 1200 * log2(hi2 / lo2);
        }
        snprintf(what, sizeof what, "LFO DELAY 127: vibrato %.1f cents in the first 0.25 s, %.0f cents after 3.5 s", d0, d1);
        check(what, d0 < 15 && d1 > 100);
    }

    /* 6. the HPF and the chorus (the track's post) */
    {
        double e[4];
        char what[200];
        for (q = 0; q < 4; q++) {
            base_patch();
            pv[HR_HPF] = (uint8_t)q;
            setup_own(V_MONO);
            trk_note_on(&trk[0], 33, 100);                   /* A1, 55 Hz */
            render_post(ybuf, ybr, SEC(2));
            spectrum(ybuf + SEC(0.2), SEC(1.8));
            e[q] = band_db(55);
        }
        snprintf(what, sizeof what, "HPF at 55 Hz: 0 %+.1f dB, 2 %+.1f, 3 %+.1f re 1 (boost, cut, more cut)", e[0] - e[1], e[2] - e[1], e[3] - e[1]);
        check(what, e[0] - e[1] > 6 && e[2] - e[1] < -9 && e[3] - e[1] < e[2] - e[1] - 6);
    }
    for (q = 1; q <= 2; q++) {   /* chorus on a 100 Hz sine: L and R differ, and |L - R| swells twice a cycle of its LFO */
        static int32_t bb[CTL], sd[CTL];
        static double env_[400];
        double cor, sl = 0, sr = 0, slr = 0, rate = 0;
        uint32_t w, nw = 0, k;
        char what[200];
        base_patch();
        pv[HR_CHO] = (uint8_t)q;
        setup_own(V_MONO);
        duo_eff[0].ok = 0;
        hera_block(&trk[0]);                                 /* (the patch into the ISR's copy) */
        for (i = 0; i < SEC(8); i += CTL) {
            for (k = 0; k < CTL; k++)
                bb[k] = (int32_t)(16000 * sin(2 * M_PI * 100.0 * (i + k) / FS));
            hera_post(&trk[0], bb, sd, CTL);
            for (k = 0; k < CTL; k++) {
                ybuf[i + k] = bb[k] + sd[k];
                ybr[i + k] = bb[k] - sd[k];
            }
        }
        for (i = SEC(0.5); i < SEC(8); i++) {
            sl += ybuf[i] * ybuf[i];
            sr += ybr[i] * ybr[i];
            slr += ybuf[i] * ybr[i];
        }
        cor = slr / sqrt(sl * sr);
        for (w = 0; SEC(0.5) + (w + 1) * SEC(0.02) <= SEC(8) && w < 400; w++, nw++) {
            double e = 0;
            for (i = SEC(0.5) + w * SEC(0.02); i < SEC(0.5) + (w + 1) * SEC(0.02); i++)
                e += (ybuf[i] - ybr[i]) * (ybuf[i] - ybr[i]);
            env_[w] = sqrt(e);
        }
        {
            uint32_t nz = 0;
            double mean = 0, first = 0, last = 0;
            for (w = 0; w < nw; w++)
                mean += env_[w];
            mean /= nw;
            for (w = 1; w < nw; w++)
                if (env_[w - 1] < mean && env_[w] >= mean) {
                    if (!nz++)
                        first = w;
                    last = w;
                }
            rate = nz > 2 ? 50.0 * (nz - 1) / (last - first) / 2 : 0;
        }
        snprintf(what, sizeof what, "CHORUS %s: left / right correlation %.3f (stereo), its LFO %.3f Hz (%.3f)", q == 1 ? "I" : "II", cor, rate,
                 q == 1 ? 0.513 : 0.863);
        check(what, cor < 0.995 && fabs(rate / (q == 1 ? 0.513 : 0.863) - 1) < 0.1);
    }

    /* 7. stress */
    {
        uint32_t seed = 12345, it, k;
        double pk = 0;
        int nan = 0;
        for (it = 0; it < 200; it++) {
            for (k = 0; k < DP_NUM; k++) {
                seed = seed * 1664525u + 1013904223u;
                pv[k] = (uint8_t)((seed >> 24) % (duo_max(k) + 1u));
            }
            pv[HR_VCA] = 127;
            setup_own(it & 1 ? V_POLY : V_UNISON);
            for (k = 0; k < 6; k++) {
                seed = seed * 1664525u + 1013904223u;
                trk_note_on(&trk[0], 24 + (seed >> 26) % 72, 127);
            }
            midi_bend_q8[0] = (int32_t)((seed >> 8) % 1025) - 512;
            render_post(ybuf, ybr, SEC(0.4));
            for (k = 0; k < 128; k++)
                trk_note_off(&trk[0], k);
            render_post(ybuf + SEC(0.4), ybr + SEC(0.4), SEC(0.2));
            midi_bend_q8[0] = 0;
            for (i = 0; i < SEC(0.6); i++) {
                if (ybuf[i] != ybuf[i])
                    nan = 1;
                pk = fmax(pk, fmax(fabs(ybuf[i]), fabs(ybr[i])));
            }
        }
        {
            char what[128];
            snprintf(what, sizeof what, "200 random patches, chords, bends: bounded (peak %.0f)", pk);
            check(what, !nan && pk < 8 * 65536.0);
        }
    }
    printf("hera: %s\n", bad ? "FAILED" : "all ok");
    return bad ? 1 : 0;
}
