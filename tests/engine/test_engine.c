/* SPDX-License-Identifier: MPL-2.0 */
/* Lossy's engine tests, on a computer: build doc section 8. Prints every number it judges. Exit 0: all passed. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lossy_dsp.h"
#define SR 44117.647
#define PI 3.14159265358979323846
#define SEC(s) ((uint32_t)((s) * SR) / 32u * 32u)
#define NMAX (1u << 19)
static lossy_t e, e2;
static lossy_fxmem_t m, m2;
static float l[NMAX], r[NMAX], l2[NMAX], r2[NMAX];
static int checks, bad;
#define CHECK(ok, ...) do { checks++; printf("%s ", (ok) ? "  ok  " : "FAIL  "); if (!(ok)) bad++; printf(__VA_ARGS__); puts(""); } while (0)

static void set(lossy_t *x, int id, int v) { lossy_set_param(x, (uint32_t)id, v); }
static void plain(lossy_t *x, lossy_fxmem_t *mem, uint32_t seed)      /* every macro 0, filter open, no envelope moves */
{
    lossy_init(x, mem, (float)SR, seed);
    set(x, LP_CONDITION, 0); set(x, LP_RAIL, 0); set(x, LP_BIAS, 0); set(x, LP_PROXIMITY, 0);
    set(x, LP_CUTOFF, 127); set(x, LP_RES, 0); set(x, LP_ENV_AMT, 0); set(x, LP_KEYTRACK, 0);
    set(x, LP_DETUNE, 0); set(x, LP_MIX, 0); set(x, LP_AMP_S, 127); set(x, LP_AMP_A, 0); set(x, LP_LEVEL, 100);
}
static double amp_at(const float *x, uint32_t n, double f)            /* Hann-windowed amplitude at f */
{
    double c = 0, s = 0, w = 0;
    uint32_t i;
    for (i = 0; i < n; i++) {
        double h = 0.5 - 0.5 * cos(2 * PI * i / n), a = 2 * PI * f * i / SR;
        c += h * x[i] * cos(a), s += h * x[i] * sin(a), w += h;
    }
    return 2 * sqrt(c * c + s * s) / w;
}
static double phase_at(const float *x, uint32_t n, double f, uint32_t t0)
{
    double c = 0, s = 0;
    uint32_t i;
    for (i = 0; i < n; i++) {
        double h = 0.5 - 0.5 * cos(2 * PI * i / n), a = 2 * PI * f * (i + t0) / SR;
        c += h * x[i] * cos(a), s -= h * x[i] * sin(a);
    }
    return atan2(s, c);
}
static double pitch_of(const float *x, uint32_t n, double near)       /* the fundamental, from its phase's march */
{
    int k;
    for (k = 0; k < 5; k++) {
        double d = phase_at(x + n / 2, n / 2, near, n / 2) - phase_at(x, n / 2, near, 0);
        d -= 2 * PI * floor(d / (2 * PI) + 0.5);
        near += d / (2 * PI) / ((n / 2) / SR);
    }
    return near;
}
static double rms(const float *x, uint32_t n) { double s = 0; uint32_t i; for (i = 0; i < n; i++) s += (double)x[i] * x[i]; return sqrt(s / n); }
static double peak(const float *x, uint32_t n) { double p = 0; uint32_t i; for (i = 0; i < n; i++) p = fabs(x[i]) > p ? fabs(x[i]) : p; return p; }
static double db(double x) { return 20 * log10(x + 1e-30); }
static double cents(double a, double b) { return 1200 * log2(a / b); }
static int finite_all(const float *x, uint32_t n) { uint32_t i; for (i = 0; i < n; i++) if (!isfinite(x[i])) return 0; return 1; }
static double hz(int note) { return 440 * pow(2, (note - 69) / 12.0); }

static void t_clean(void)
{
    int i, notes[] = {29, 45, 60, 72, 84};
    double worst = 0, lo = 1e9, hi = 0;
    puts("\nAll macros at zero");
    for (i = 0; i < 5; i++) {
        double f;
        plain(&e, &m, 7);
        lossy_post_note(&e, notes[i], 100);
        lossy_render(&e, l, r, SEC(0.2));
        lossy_render(&e, l, r, SEC(1.5));
        f = pitch_of(l, SEC(1.5), hz(notes[i]));
        worst = fabs(cents(f, hz(notes[i]))) > worst ? fabs(cents(f, hz(notes[i]))) : worst;
    }
    CHECK(worst < 0.5, "tuning, F1 to C6: at most %.3f cents out", worst);
    plain(&e, &m, 7);
    set(&e, LP_AMP_R, 0);
    for (i = 0; i < 6; i++) {                        /* the six voices, one by one */
        double a;
        lossy_post_note(&e, 57, 100);
        lossy_render(&e, l, r, SEC(0.1));
        lossy_render(&e, l, r, SEC(0.5));
        a = rms(l, SEC(0.5));
        lo = a < lo ? a : lo, hi = a > hi ? a : hi;
        lossy_post_note(&e, 57, 0);
        lossy_render(&e, l, r, SEC(0.3));
    }
    CHECK(db(hi / lo) < 0.05, "six voices alike: %.4f dB apart", db(hi / lo));
    lossy_render(&e, l, r, SEC(3));
    lossy_render(&e, l, r, SEC(1));
    CHECK(peak(l, SEC(1)) == 0.0 || peak(l, SEC(1)) < 1e-9, "at rest: peak %.1f dBFS", db(peak(l, SEC(1))));
    CHECK(lossy_quiet(&e), "lossy_quiet says so");
    plain(&e, &m, 7);
    set(&e, LP_WAVE1, LW_TRI); set(&e, LP_CUTOFF, 70);
    lossy_post_note(&e, 69, 100);
    lossy_render(&e, l, r, SEC(0.3));
    lossy_render(&e, l, r, SEC(1));
    {
        double h1 = amp_at(l, SEC(1), 440), h2 = amp_at(l, SEC(1), 880);
        CHECK(db(h2 / h1) < -70, "no even harmonics from a triangle: second %.1f dB", db(h2 / h1));
    }
}

static void t_seed(void)
{
    uint32_t s, n = SEC(1), v, i, same = 1, diff = 0;
    double worst = 0, big = 0;
    puts("\nThe parts");
    for (i = 0; i < 2; i++) {
        lossy_t *x = i ? &e2 : &e;
        lossy_init(x, i ? &m2 : &m, (float)SR, 1234);
        set(x, LP_CONDITION, 100);
        lossy_post_note(x, 48, 100); lossy_post_note(x, 55, 100); lossy_post_note(x, 64, 100);
        lossy_render(x, i ? l2 : l, i ? r2 : r, n);
    }
    CHECK(!memcmp(l, l2, n * sizeof *l) && !memcmp(r, r2, n * sizeof *r), "the same seed: the same samples");
    lossy_init(&e2, &m2, (float)SR, 1235);
    set(&e2, LP_CONDITION, 100);
    lossy_post_note(&e2, 48, 100); lossy_post_note(&e2, 55, 100); lossy_post_note(&e2, 64, 100);
    lossy_render(&e2, l2, r2, n);
    for (i = 0; i < n; i++) if (l[i] != l2[i]) diff++;
    CHECK(diff > n / 2, "another seed: another sound");
    for (s = 0; s < 500; s++) {
        double sum = 0;
        lossy_init(&e2, &m2, (float)SR, s);
        for (v = 0; v < LOSSY_VOICES; v++) sum += e2.tol[v].pitch, big = fabs(14 * e2.tol[v].pitch) > big ? fabs(14 * e2.tol[v].pitch) : big;
        worst = fabs(sum) > worst ? fabs(sum) : worst;
    }
    CHECK(worst < 1e-5, "500 seeds: the voices' mean tuning is 0 (worst %.1e)", worst);
    {
        double ss = 0;
        for (s = 0; s < 500; s++) { lossy_init(&e2, &m2, (float)SR, s); for (v = 0; v < 6; v++) ss += 196.0 * e2.tol[v].pitch * e2.tol[v].pitch; }
        CHECK(sqrt(ss / 3000) > 3 && sqrt(ss / 3000) < 6, "voice offsets at full CONDITION: %.1f cents typical, %.1f the most in 500 synths", sqrt(ss / 3000), big);
    }
    (void)same;
}

static void t_filter(void)
{
    int c, q, d, ok = 1;
    uint32_t i;
    double top = 0, worst = 0;
    puts("\nFilter");
    for (c = 0; c <= 127; c += 8) for (d = 0; d <= 127; d += 127) for (q = 0; q < 2; q++) {
        plain(&e, &m, 3);
        set(&e, LP_CUTOFF, c); set(&e, LP_RES, 127); set(&e, LP_DRIVE, d); set(&e, LP_SUB, 127); set(&e, LP_MIX, 64);
        set(&e, LP_OSC_LEVEL, 127); set(&e, LP_BIAS, q * 127); set(&e, LP_CONDITION, q * 127);
        lossy_post_note(&e, 36, 127);
        lossy_render(&e, l, r, SEC(0.7));
        for (i = 0; i < 6; i++) { double a = fabs(e.v[i].s[0]) + fabs(e.v[i].s[3]); top = a > top ? a : top; }
        ok &= finite_all(l, SEC(0.7));
    }
    CHECK(ok && top < 200, "20 Hz to 18 kHz, full resonance, with and without drive: steady (largest state %.1f)", top);
    plain(&e, &m, 3);
    set(&e, LP_RES, 127); set(&e, LP_LFO_DEST, LD_CUTOFF); set(&e, LP_LFO_RATE, 127); set(&e, LP_LFO_DEPTH, 127); set(&e, LP_CUTOFF, 80);
    set(&e, LP_DRIVE, 127);
    for (i = 0; i < 6; i++) lossy_post_note(&e, 36 + 7 * (int)i, 127);
    lossy_render(&e, l, r, SEC(3));
    CHECK(finite_all(l, SEC(3)) && peak(l, SEC(3)) <= 1.0, "swept six octaves 20 times a second: peak %.2f", peak(l, SEC(3)));
    for (q = 118; q <= 127; q += 9) for (c = 30; c <= 110; c += 8) {
        double f0 = 20 * pow(2, c * 9.9657842 / 127), f, w;
        plain(&e, &m, 3);
        set(&e, LP_OSC_LEVEL, 0); set(&e, LP_RES, q); set(&e, LP_CUTOFF, c);
        lossy_post_note(&e, 60, 100);
        lossy_render(&e, l, r, SEC(8)); lossy_render(&e, l, r, SEC(1));
        f = pitch_of(l, SEC(1), f0);
        for (w = f0 * 0.97; w < f0 * 1.03; w *= 1.002) if (amp_at(l, 8192, w) > amp_at(l, 8192, f) * 1.3) f = pitch_of(l, SEC(1), w);
        w = cents(f, f0);
        worst = f0 > 100 && f0 < 8000 && fabs(w) > fabs(worst) ? w : worst;
    }
    CHECK(fabs(worst) < 20, "singing by itself, 100 Hz to 8 kHz: at most %+.1f cents out", worst);
    {
        double a[3];
        for (q = 0; q < 3; q++) {
            plain(&e, &m, 3);
            set(&e, LP_CUTOFF, 95); set(&e, LP_RES, 100); set(&e, LP_RES_COMP, q);
            lossy_post_note(&e, 36, 100);
            lossy_render(&e, l, r, SEC(0.3)); lossy_render(&e, l, r, SEC(1));
            a[q] = db(amp_at(l, SEC(1), hz(36)));
        }
        CHECK(a[1] > a[0] + 6 && a[2] > a[0] + 6, "bass at high resonance: none %.1f, into filter %.1f, into VCA %.1f dB", a[0], a[1], a[2]);
    }
}

static void t_bias(void)
{
    int b;
    double first = 0, lo = 1e9, hi = -1e9, h2 = 0, dcw = 0;
    puts("\nBIAS");
    for (b = 0; b <= 127; b += 21) {
        double h1, dc = 0, r0;
        uint32_t i;
        plain(&e, &m, 3);
        set(&e, LP_BIAS, b); set(&e, LP_WAVE1, LW_TRI); set(&e, LP_CUTOFF, 100);
        lossy_post_note(&e, 57, 127);
        lossy_render(&e, l, r, SEC(1)); lossy_render(&e, l, r, SEC(1));
        r0 = db(rms(l, SEC(1)));
        for (i = 0; i < SEC(1); i++) dc += l[i];
        dc = fabs(dc / SEC(1));
        h1 = amp_at(l, SEC(1), 220);
        h2 = db(amp_at(l, SEC(1), 440) / h1);
        dcw = dc > dcw ? dc : dcw;
        first = b ? first : r0;
        lo = r0 < lo ? r0 : lo, hi = r0 > hi ? r0 : hi;
        printf("        BIAS %3d: level %+.2f dB, second harmonic %.1f dB, third %.1f dB\n", b, r0 - first, h2, db(amp_at(l, SEC(1), 660) / h1));
    }
    CHECK(hi - lo < 1.0, "the level holds within %.2f dB", hi - lo);
    CHECK(h2 > -30 && h2 < -10, "a second harmonic at full: %.1f dB", h2);
    CHECK(db(dcw) < -60, "DC at most %.1f dBFS", db(dcw));
}

static void t_drift(void)
{
    int mode;
    puts("\nDrift, an hour of it");
    for (mode = 0; mode < 2; mode++) {
        double ss = 0, top = 0, worst = 0, sep = 0;
        uint32_t i, n = 0, steps = (uint32_t)(3600.0 / (32 / SR));
        plain(&e, &m, 5);
        set(&e, LP_DRIFT_MODE, mode);
        for (i = 0; i < steps; i++) {
            float was = e.dr_now[0];
            lossy_control(&e);
            worst = fabs(e.dr_now[0] - was) > worst ? fabs(e.dr_now[0] - was) : worst;
            if (i % 1378u == 0) {
                double c = 3 * (0.714 * e.dr_now[12] + 0.7 * e.dr_now[0]), d = 3 * 0.7 * (e.dr_now[0] - e.dr_now[2]);
                c = c > 8 ? 8 : c < -8 ? -8 : c;
                ss += c * c, sep += d * d, n++;
                top = fabs(c) > top ? fabs(c) : top;
            }
        }
        CHECK(sqrt(ss / n) > 1.8 && sqrt(ss / n) < 4 && top <= 8.0 && worst < 0.02,
              "%s: %.1f cents typical, %.1f at most, voices %.1f apart, no jump over %.3f cents a step", mode ? "GLIDE " : "WANDER",
              sqrt(ss / n), top, sqrt(sep / n), 3 * worst);
    }
    {
        int k;
        double a = 0, b = 0;
        for (k = 0; k < 6; k++) {                       /* a voice each of six synths, before and after */
            double c;
            lossy_init(&e, &m, (float)SR, 20u + (uint32_t)k);
            set(&e, LP_CONDITION, 127); set(&e, LP_MIX, 0); set(&e, LP_BIAS, 0);
            e.next = (uint32_t)k;
            lossy_post_note(&e, 57, 100);
            lossy_render(&e, l, r, SEC(1)); lossy_render(&e, l, r, SEC(1));
            c = fabs(cents(pitch_of(l, SEC(1), 220), 220)), a = c > a ? c : a;
            lossy_tune(&e);
            lossy_render(&e, l, r, SEC(1)); lossy_render(&e, l, r, SEC(1));
            c = fabs(cents(pitch_of(l, SEC(1), 220), 220)), b = c > b ? c : b;
        }
        CHECK(a > 3 && b < 0.5, "TUNE at full CONDITION: the worst voice %.1f cents out before, %.2f after", a, b);
    }
}

static void t_rail(void)
{
    int i;
    double one, six, rec;
    puts("\nRAIL");
    plain(&e, &m, 3);
    set(&e, LP_RAIL, 127);
    lossy_post_note(&e, 45, 100);
    lossy_render(&e, l, r, SEC(1)); lossy_render(&e, l, r, SEC(1));
    one = cents(pitch_of(l, SEC(1), 110), 110);
    for (i = 1; i < 6; i++) lossy_post_note(&e, 45 + 5 * i + 1, 100);
    lossy_render(&e, l, r, SEC(1)); lossy_render(&e, l, r, SEC(1));
    six = cents(pitch_of(l, SEC(1), 110), 110);
    CHECK(one < 0 && six < one - 2 && six > -12, "one note %.1f cents, under a chord %.1f: down only", one, six);
    for (i = 1; i < 6; i++) lossy_post_note(&e, 45 + 5 * i + 1, 0);
    set(&e, LP_AMP_R, 0);
    lossy_render(&e, l, r, SEC(2)); lossy_render(&e, l, r, SEC(1));
    rec = cents(pitch_of(l, SEC(1), 110), 110);
    CHECK(fabs(rec - one) < 0.3, "and back: %.1f", rec);
}

static void t_board(void)
{
    static const char *NAME[] = {"VOICE CARDS", "ONE BIG BOARD", "CRAMPED", "HOT CORNER"};
    uint32_t b, v, u, k, i;
    int ok = 1;
    double drop[4] = {0};
    puts("\nThe board");
    for (k = 0; k < 20000; k++) {                       /* any layout at all, parts on top of each other too */
        lossy_board_t bd;
        lossy_mesh_t ms;
        for (i = 0; i < LB_PARTS; i++) bd.at[i][0] = (uint8_t)(rand() % (k % 7 ? 256 : 4)), bd.at[i][1] = (uint8_t)(rand() % (k % 7 ? 256 : 4));
        bd.star = (uint8_t)(rand() & 1), bd.shield = (uint8_t)(rand() % 101);
        lossy_mesh(&ms, &bd);
        for (v = 0; v < 6; v++) {
            double h = 0, p = 0;
            for (u = 0; u < 6; u++) h += ms.heat[v][u], p += ms.pull[v][u];
            ok &= h <= 1.0001 && p <= 1.0001 && ms.bleed[v][0] + ms.bleed[v][1] <= 1.0001 && ms.bleed[v][1] >= 0 && ms.near[v][0] < 6
                  && ms.near[v][0] != v && ms.near[v][1] != v && fabs(ms.rail[v]) <= 1.0001 && isfinite(h + p);
        }
    }
    CHECK(ok, "20,000 random layouts: every coupling within its limit");
    for (b = 0; b < 4; b++) {
        lossy_mesh_t ms;
        double h = 0, s = 0, p = 0;
        lossy_mesh(&ms, &LOSSY_BOARD[b]);
        for (v = 0; v < 6; v++) { s += ms.bleed[v][0] + ms.bleed[v][1]; for (u = 0; u < 6; u++) if (u != v) h += ms.heat[v][u], p += ms.pull[v][u]; }
        printf("        %-14s from other voices: heat %.2f  stray signal %.2f  pull %.2f\n", NAME[b], h / 6, s / 6, p / 6);
    }
    for (i = 0; i < 2; i++) {                           /* PROXIMITY 0: the board does not matter */
        lossy_t *x = i ? &e2 : &e;
        plain(x, i ? &m2 : &m, 3);
        set(x, LP_BOARD, i ? LBD_CRAMPED : LBD_CARDS);
        for (k = 0; k < 6; k++) lossy_post_note(x, 40 + 5 * (int)k, 100);
        lossy_render(x, i ? l2 : l, i ? r2 : r, SEC(1));
    }
    CHECK(!memcmp(l, l2, SEC(1) * sizeof *l), "PROXIMITY 0: every board gives the same samples");
    for (b = 0; b < 4; b++) {                           /* heat: a held voice, its two neighbours played a while, then not */
        double f0, f1, f2;
        plain(&e, &m, 3);
        set(&e, LP_PROXIMITY, 127); set(&e, LP_BOARD, (int)b); set(&e, LP_AMP_R, 0); set(&e, LP_WAVE1, LW_TRI);
        lossy_post_note(&e, 69, 100);
        for (k = 0; k < 5; k++) lossy_render(&e, l, r, SEC(6));
        lossy_render(&e, l, r, SEC(1));
        f0 = pitch_of(l, SEC(1), e.v[0].inc1 * SR);
        lossy_post_note(&e, 47, 100); lossy_post_note(&e, 51, 100);
        for (k = 0; k < 4; k++) lossy_render(&e, l, r, SEC(6));
        lossy_post_note(&e, 47, 0); lossy_post_note(&e, 51, 0);
        lossy_render(&e, l, r, SEC(0.2)); lossy_render(&e, l, r, SEC(1));
        f1 = pitch_of(l, SEC(1), e.v[0].inc1 * SR);
        for (k = 0; k < 6; k++) lossy_render(&e, l, r, SEC(6));
        lossy_render(&e, l, r, SEC(1));
        f2 = pitch_of(l, SEC(1), e.v[0].inc1 * SR);
        drop[b] = cents(f1, f0);
        ok &= fabs(cents(f2, f0)) < 0.35;
        printf("        %-14s a held A4 after its neighbours play 24 s: %+.2f cents; 36 s later %+.2f\n", NAME[b], drop[b], cents(f2, f0));
    }
    CHECK(fabs(drop[0]) < 1 && drop[2] < -2 && drop[2] < drop[1] && ok, "heat: cards keep to themselves, a cramped board does not, and it cools");
    {                                                   /* catch: a singing filter near a neighbour's harmonic */
        int c, caught[2] = {0, 0}, p;
        for (p = 0; p < 2; p++) for (c = -6; c <= 6; c++) {
            double want, f;
            plain(&e, &m, 3);
            set(&e, LP_BOARD, LBD_CRAMPED); set(&e, LP_PROXIMITY, p ? 127 : 0); set(&e, LP_RES, 120);
            lossy_control(&e);
            set(&e, LP_AMP_S, 127);
            lossy_post_note(&e, 45, 100);               /* voice 0: a saw. Voice 1: its oscillators off below */
            lossy_post_note(&e, 60, 100);
            lossy_render(&e, l, r, SEC(0.1));
            want = 6 * SR * e.v[0].inc1;
            for (i = 0; i < SEC(2.2); i += 32) {        /* voice 1's filter alone, held c * 4 cents from the harmonic */
                float a[32], z[32];
                uint32_t j;
                lossy_control(&e);
                e.v[0].inc1 = (float)(want / 6 / SR);
                e.v[1].m1 = e.v[1].m2 = e.v[1].msub = 0;
                e.v[1].gs[0] = e.v[1].gs[1] = e.v[1].gs[2] = e.v[1].gs[3] = (float)tan(PI * want * pow(2, c * 4 / 1200.0) / SR);
                e.v[1].nb[0] = 0; e.v[1].bl[1] = 0;
                e.v[1].bl[0] = p ? e.mesh[e.mesh_at].bleed[1][0] : 0;
                lossy_voices(&e, 0, 1, z); lossy_voices(&e, 1, 2, a);
                for (j = 0; j < 32; j++) l[i + j] = a[j];
            }
            f = pitch_of(l + SEC(1), SEC(1), want);
            if (fabs(cents(f, want)) < 0.5) caught[p]++;
        }
        CHECK(caught[0] <= 2 && caught[1] >= caught[0] + 3, "a singing filter catches on a neighbour's 6th harmonic: %d of 13 places apart, %d crowded", caught[0], caught[1]);
    }
    {                                                   /* pull: two oscillators nearly in tune fall into step */
        int p;
        double beat[2];
        for (p = 0; p < 2; p++) {
            float a, b0;
            plain(&e, &m, 3);
            set(&e, LP_MIX, 64); set(&e, LP_DETUNE, 3); set(&e, LP_PROXIMITY, p ? 127 : 0);
            lossy_post_note(&e, 45, 100);
            for (i = 0; i < 40; i++) lossy_render(&e, l, r, SEC(0.5));
            a = e.v[0].ph2 - e.v[0].ph1;
            beat[p] = 0;
            for (i = 0; i < 40; i++) {
                float d;
                lossy_render(&e, l, r, SEC(0.25));
                b0 = e.v[0].ph2 - e.v[0].ph1;
                d = b0 - a;
                d -= floorf(d + 0.5f);
                beat[p] += d, a = b0;
            }
        }
        CHECK(fabs(beat[0]) > 1.5 && fabs(beat[1]) < 0.05, "3 cents apart at A2: %.2f beats in 10 s alone, %.2f crowded (in step)", fabs(beat[0]), fabs(beat[1]));
    }
}

static void t_chip(void)
{
    int k;
    double c[3], lo = 1e9, hi = -1e9;
    puts("\nThe FM-1's own heat");
    for (k = 0; k < 2; k++) {                           /* off (the default): a reading changes nothing */
        lossy_t *x = k ? &e2 : &e;
        lossy_init(x, k ? &m2 : &m, (float)SR, 5);
        set(x, LP_CONDITION, 127);
        if (k) lossy_chip_heat(x, 15);
        lossy_post_note(x, 57, 100);
        lossy_render(x, k ? l2 : l, k ? r2 : r, SEC(2));
    }
    CHECK(!memcmp(l, l2, SEC(2) * sizeof *l), "OFF: the same samples, hot or cold");
    lossy_init(&e, &m, (float)SR, 5);
    set(&e, LP_CONDITION, 0); set(&e, LP_CHIP_HEAT, 1); set(&e, LP_RAIL, 0); set(&e, LP_PROXIMITY, 0);
    lossy_chip_heat(&e, 10);
    lossy_post_note(&e, 57, 100);
    for (k = 0; k < 6; k++) lossy_render(&e, l, r, SEC(6));
    CHECK(fabs(cents(e.v[0].inc1 * SR, 220)) < 0.01, "CONDITION 0: still in tune, hot");
    lossy_init(&e, &m, (float)SR, 5);
    set(&e, LP_CONDITION, 127); set(&e, LP_CHIP_HEAT, 1); set(&e, LP_RAIL, 0); set(&e, LP_PROXIMITY, 0);
    for (k = 0; k < 6; k++) lossy_post_note(&e, 57 + k, 100);
    lossy_tune(&e);
    lossy_render(&e, l, r, 32);
    c[0] = cents(e.v[0].inc1 * SR, 220);
    lossy_chip_heat(&e, 10);
    for (k = 0; k < 5; k++) { lossy_tune(&e); e.chip_ref = 0; lossy_render(&e, l, r, SEC(6)); }
    lossy_tune(&e); lossy_control(&e); e.chip_ref = 0; lossy_control(&e);
    for (k = 0; k < 6; k++) { double d = cents(e.v[k].inc1 * SR, hz(57 + k)); lo = d < lo ? d : lo, hi = d > hi ? d : hi; }
    c[1] = 0.5 * (lo + hi);
    lossy_tune(&e); lossy_control(&e);
    for (k = 0, c[2] = 0; k < 6; k++) { double d = fabs(cents(e.v[k].inc1 * SR, hz(57 + k))); c[2] = d > c[2] ? d : c[2]; }
    CHECK(fabs(c[0]) < 0.1 && c[1] < -6 && c[1] > -34 && hi - lo > 3 && c[2] < 0.1,
          "10 degrees warmer at full CONDITION: %.1f to %.1f cents by voice; TUNE brings all within %.2f", lo, hi, c[2]);
    lossy_init(&e, &m, (float)SR, 5);                   /* a cold start: at once as cold as it is, then into tune */
    set(&e, LP_CONDITION, 127); set(&e, LP_CHIP_HEAT, 1); set(&e, LP_RAIL, 0); set(&e, LP_PROXIMITY, 0);
    lossy_chip_heat(&e, -10);
    lossy_control(&e);
    CHECK(fabs(e.chip_now + 10) < 0.01, "the first reading is taken at once: no slide after switching on");
    for (k = 0; k < 8; k++) { lossy_chip_heat(&e, 0); lossy_render(&e, l, r, SEC(6)); }
    CHECK(fabs(e.chip_now) < 0.01, "warm again: back in tune (%.3f left)", e.chip_now);
}

static double hit(int vel, int touch, float *out)
{
    double p = 0; uint32_t i;
    lossy_init(&e, &m, (float)SR, 5);
    e.touch = (uint8_t)touch;
    set(&e, LP_CONDITION, 0); set(&e, LP_CUTOFF, 70); set(&e, LP_AMP_A, 0); set(&e, LP_AMP_S, 127); set(&e, LP_BIAS, 0); set(&e, LP_RAIL, 0);
    lossy_post_note(&e, 57, vel);
    lossy_render(&e, l, r, SEC(1));
    for (i = SR / 2; i < SEC(1); i++) p += (double)l[i] * l[i];
    if (out) memcpy(out, l, SEC(1) * sizeof *l);
    return 10 * log10(p / (SR / 2) + 1e-20);
}
static void t_touch(void)
{
    static float a[sizeof l / sizeof *l];
    double soft, mid, hard;
    int k; uint32_t i; float pk = 0;
    puts("\nHow hard a key is hit");
    hit(100, 0, a); mid = hit(100, 1, l2);
    CHECK(!memcmp(a, l2, SEC(1) * sizeof *a), "velocity 100: the same samples with TOUCH as without");
    hit(20, 0, l2);
    CHECK(!memcmp(a, l2, SEC(1) * sizeof *a), "TOUCH off: velocity changes nothing, as before");
    soft = hit(12, 1, 0), hard = hit(127, 1, 0);
    CHECK(mid - soft > 15 && mid - soft < 34 && hard - mid > 1 && hard - mid < 6, "soft is %.1f dB under, hard %.1f over", mid - soft, hard - mid);
    for (k = 20, soft = hit(8, 1, 0); k < 128; k += 12) { mid = hit(k, 1, 0); if (mid <= soft) break; soft = mid; }
    CHECK(k >= 128, "every step harder is louder");
    lossy_init(&e, &m, (float)SR, 5); e.touch = 1;
    for (k = 0; k < 6; k++) lossy_post_note(&e, 45 + 5 * k, 127);
    lossy_render(&e, l, r, SEC(2));
    for (i = 0; i < SEC(2); i++) pk = fmaxf(pk, fmaxf(fabsf(l[i]), fabsf(r[i])));
    CHECK(pk <= 1.0f && pk > 0.05f, "six notes at 127: the peak is %.2f of full scale", pk);
}

static double fund(int shape, int level)          /* the fundamental, and that shape's level */
{
    plain(&e, &m, 3);
    set(&e, LP_WAVE1, shape); set(&e, LP_LEVEL, level);
    lossy_post_note(&e, 57, 100);
    lossy_render(&e, l, r, SEC(0.3)); lossy_render(&e, l, r, SEC(0.5));
    return amp_at(l, SEC(0.5), 220);
}
static void t_waves(void)
{
    int k;
    double was = 0, step = 0, low = 1e9, a, edge[4];
    const int at[4] = {LW_SINE, LW_TRI, LW_SAW, LW_PULSE};
    puts("\nThe waves");
    for (k = 0; k <= 127; k++) {
        a = db(fund(k, 100));
        if (k) step = fabs(a - was) > step ? fabs(a - was) : step;
        low = a < low ? a : low, was = a;
    }
    for (k = 0; k < 4; k++) edge[k] = db(fund(at[k], 100));
    CHECK(step < 0.2 && low > fmin(fmin(edge[0], edge[1]), fmin(edge[2], edge[3])) - 0.2,
          "128 places from sine to pulse: no step over %.2f dB, no dip between the named ones", step);
    fund(LW_SINE, 100);
    a = db(amp_at(l, SEC(0.5), 660) / amp_at(l, SEC(0.5), 220));
    CHECK(a < -45, "0 is a sine: third harmonic %.1f dB, the amp stage's own", a);
    plain(&e, &m, 3);                                   /* swept end to end under a note: no clicks beyond the waves' own */
    lossy_post_note(&e, 45, 100);
    set(&e, LP_LFO_DEST, LD_MORPH); set(&e, LP_LFO_DEPTH, 127); set(&e, LP_WAVE1, 64); set(&e, LP_LFO_RATE, 100);
    lossy_render(&e, l, r, SEC(3));
    CHECK(finite_all(l, SEC(3)) && peak(l, SEC(3)) < 0.5, "the LFO on the waves: steady, peak %.2f", peak(l, SEC(3)));
}

static void t_attack(void)
{
    int k, s;
    double spread[2];
    uint32_t i;
    puts("\nAttack");
    plain(&e, &m, 3);
    lossy_post_note(&e, 81, 100);
    lossy_render(&e, l, r, SEC(0.2));
    { double top = peak(l, SEC(0.2)); for (i = 0; fabs(l[i]) < 0.8 * top; i++) ; }
    CHECK(i < 0.003 * SR, "ATTACK 0: at full level in %.1f ms", 1000 * i / SR);
    for (s = 0; s < 2; s++) {                           /* twelve notes, two saws: how alike their first 15 ms are */
        double lo = 1e9, hi = -1e9;
        plain(&e, &m, 3);
        set(&e, LP_MIX, 64); set(&e, LP_DETUNE, 6); set(&e, LP_AMP_R, 0); set(&e, LP_START, s);
        for (k = 0; k < 12; k++) {
            double a;
            lossy_post_note(&e, 57, 100); lossy_render(&e, l, r, 672);
            a = db(rms(l, 672)), lo = a < lo ? a : lo, hi = a > hi ? a : hi;
            lossy_render(&e, l, r, SEC(0.1)); lossy_post_note(&e, 57, 0); lossy_render(&e, l, r, SEC(0.3));
        }
        spread[s] = hi - lo;
    }
    CHECK(spread[0] > 2 && spread[1] < 0.1, "how hard twelve notes hit: FREE varies by %.1f dB, TOGETHER by %.2f", spread[0], spread[1]);
}

static double corner(const float *x, uint32_t n) { double t = 0; uint32_t i; for (i = 2; i < n; i++) { double d = fabs(x[i] - 2.0 * x[i - 1] + x[i - 2]); t = d > t ? d : t; } return t; }
static void t_hand(void)
{
    static const int K[] = {LP_CUTOFF, LP_RES, LP_DRIVE, LP_MIX, LP_LEVEL, LP_OSC_LEVEL, LP_BIAS, LP_RAIL, LP_PROXIMITY, LP_CONDITION, LP_WAVE1, LP_SUB, LP_ENV_AMT, LP_KEYTRACK};
    uint32_t k, i, j;
    double worst = 0, a[2], b[2];
    int at = 0;
    puts("\nAs a circuit would (the scans of 25 December)");
    for (k = 0; k < sizeof K / sizeof K[0]; k++) {      /* each knob thrown back and forth under a dark note */
        for (j = 0; j < 2; j++) {
            plain(&e, &m, 5);
            set(&e, LP_WAVE1, LW_TRI); set(&e, LP_WAVE2, LW_TRI); set(&e, LP_CUTOFF, 60); set(&e, LP_RES, 20);
            lossy_post_note(&e, 33, 100);
            lossy_render(&e, l, r, 32000);
            { const int v = e.p[K[k]];
              for (i = 0; i < 40; i++) {
                  if (j) set(&e, K[k], v + (i & 1 ? 12 : 0) - (v > 110 ? 12 : 0));
                  lossy_render(&e, l + i * 704, r + i * 704, 704);
              } }
            a[j] = corner(l, 28160);
        }
        if (a[1] / a[0] > worst) worst = a[1] / a[0], at = K[k];
    }
    CHECK(worst < 5, "turned knobs slide: the worst, %s, %.1f times the note's own sharpest corner (it was 920)", LOSSY_PARAM[at].label, worst);
    plain(&e, &m, 5);
    set(&e, LP_MIX, 64); set(&e, LP_DETUNE, 20); set(&e, LP_AMP_R, 0);
    lossy_post_note(&e, 57, 100); lossy_render(&e, l, r, 4096); lossy_post_note(&e, 57, 0); lossy_render(&e, l, r, 8192);
    { const float p = e.v[0].ph1; lossy_render(&e, l, r, 3200); CHECK(!e.v[0].live && p != e.v[0].ph1, "a silent voice's oscillators keep running"); }
    for (j = 0; j < 2; j++) {                           /* two sines, a fifth apart: the tone between them */
        plain(&e, &m, 5);
        set(&e, LP_WAVE1, LW_SINE); set(&e, LP_BIAS, j ? 127 : 0); set(&e, LP_LEVEL, 60);
        lossy_post_note(&e, 60, 100); lossy_post_note(&e, 67, 100);
        lossy_render(&e, l, r, 32000); lossy_render(&e, l, r, 44128);
        b[j] = db(amp_at(l, 44128, hz(67) - hz(60)) / amp_at(l, 44128, hz(60)));
    }
    CHECK(b[0] < -90 && b[1] > -40, "chords bend together: the tone between two notes %.0f dB with BIAS 0, %.0f at full", b[0], b[1]);
}

static void t_play(void)
{
    uint32_t i, k;
    int seen = 0, ok = 1;
    double jump = 0, calm = 0;
    puts("\nPlaying");
    plain(&e, &m, 3);
    set(&e, LP_AMP_R, 0);
    for (i = 0; i < 6; i++) {
        lossy_post_note(&e, 60, 100); lossy_render(&e, l, r, SEC(0.05));
        for (k = 0; k < 6; k++) if (e.v[k].gate) seen |= 1 << k;
        lossy_post_note(&e, 60, 0); lossy_render(&e, l, r, SEC(0.05));
    }
    CHECK(seen == 63, "one key six times: six different voices");
    lossy_init(&e, &m, (float)SR, 3);
    for (i = 0; i < 3000; i++) {                        /* anything at all */
        if (rand() % 3 == 0) lossy_post_note(&e, 24 + rand() % 80, rand() % 2 ? 100 : 0);
        if (rand() % 4 == 0) { uint32_t id = (uint32_t)rand() % LP_N; set(&e, (int)id, LOSSY_PARAM[id].lo + rand() % (LOSSY_PARAM[id].hi - LOSSY_PARAM[id].lo + 1)); }
        if (rand() % 200 == 0) lossy_reseed(&e, (uint32_t)rand());
        if (rand() % 200 == 0) lossy_tune(&e);
        lossy_render(&e, l, r, 320);
        ok &= finite_all(l, 320) && finite_all(r, 320) && peak(l, 320) <= 1.0 && peak(r, 320) <= 1.0;
    }
    CHECK(ok, "3,000 random notes, knobs, rerolls: never past full scale, never lost");
    /* clicks: a dark triangle pad; the largest second difference while things change, against the pad's own */
    for (k = 0; k < 2; k++) {
        double top = 0;
        plain(&e, &m, 3);
        set(&e, LP_WAVE1, LW_TRI); set(&e, LP_CUTOFF, 60); set(&e, LP_AMP_A, 40); set(&e, LP_AMP_R, 60);
        for (i = 0; i < 6; i++) lossy_post_note(&e, 41 + 5 * (int)i, 100);
        lossy_render(&e, l, r, SEC(2));
        for (i = 0; i < SEC(3); i += 320) {
            if (k && i % 6400 == 0) {
                set(&e, LP_CONDITION, rand() % 128); set(&e, LP_RAIL, rand() % 128); set(&e, LP_PROXIMITY, rand() % 128);
                lossy_reseed(&e, (uint32_t)rand());
                lossy_post_note(&e, 41 + rand() % 30, 100);
            }
            lossy_render(&e, l + i, r + i, 320);
        }
        for (i = 2; i < SEC(3); i++) { double d = fabs(l[i] - 2.0 * l[i - 1] + l[i - 2]); top = d > top ? d : top; }
        if (k) jump = top; else calm = top;
    }
    CHECK(jump < 0.02, "stealing, macros and REROLL under a dark pad: sharpest corner %.4f (left alone %.4f)", jump, calm);
    lossy_init(&e, &m, (float)SR, 3);
    set(&e, LP_CONDITION, 127); set(&e, LP_CHORUS, 2); set(&e, LP_REV_MIX, 60); set(&e, LP_DLY_MIX, 60);
    lossy_post_note(&e, 60, 100); lossy_render(&e, l, r, SEC(1)); lossy_post_note(&e, 60, 0);
    lossy_render(&e, l, r, SEC(1.8));
    CHECK(!lossy_quiet(&e), "the noise floor stays for a moment after the last note");
    for (i = 0; i < 40 && !lossy_quiet(&e); i++) lossy_render(&e, l, r, SEC(1));
    CHECK(lossy_quiet(&e), "then silence, tails and all, %u s later: time to save", (unsigned)i + 2);
}

static void t_cores(void)
{
    uint32_t i, k, n = SEC(4), ok = 1;
    puts("\nTwo cores");
    for (k = 0; k < 2; k++) {
        lossy_t *x = k ? &e2 : &e;
        lossy_init(x, k ? &m2 : &m, (float)SR, 77);
        set(x, LP_PROXIMITY, 127); set(x, LP_RAIL, 90); set(x, LP_CONDITION, 100); set(x, LP_BOARD, LBD_CRAMPED); set(x, LP_CHORUS, 2);
        for (i = 0; i < 6; i++) lossy_post_note(x, 36 + 7 * (int)i, 100);
    }
    lossy_render(&e, l, r, n);
    for (i = 0; i < n; i += 32) {                       /* the second core's voices first: as if the other core were the faster */
        float a[32], b[32];
        lossy_control(&e2);
        lossy_voices(&e2, LOSSY_SPLIT, 6, b); lossy_voices(&e2, 0, LOSSY_SPLIT, a);
        lossy_finish(&e2, a, b, l2 + i, r2 + i);
    }
    ok = !memcmp(l, l2, n * sizeof *l) && !memcmp(r, r2, n * sizeof *r);
    CHECK(ok, "either core first: the same samples, with everything coupled");
}

static void t_alias(void)
{
    int b, notes[] = {84, 96};
    puts("\nAliasing (what is not a harmonic, 50 Hz to 16 kHz, against the note)");
    for (b = 0; b <= 127; b += 127) {
        int k;
        for (k = 0; k < 2; k++) {
            double f = hz(notes[k]), sig = 0, junk = 0, w;
            plain(&e, &m, 3);
            set(&e, LP_BIAS, b); set(&e, LP_DRIVE, b ? 64 : 0);
            lossy_post_note(&e, notes[k], 127);
            lossy_render(&e, l, r, SEC(0.5)); lossy_render(&e, l, r, SEC(0.5));
            for (w = 50; w < 16000; w += 7.3) {
                double a = amp_at(l, 8192, w), near = fabs(w / f - floor(w / f + 0.5)) * f;
                if (near < 25) sig = a > sig ? a : sig; else junk = a > junk ? a : junk;
            }
            printf("        BIAS %3d%s, %5.0f Hz: loudest stray tone %.1f dB\n", b, b ? " and half DRIVE" : "               ", f, db(junk / sig));
            CHECK(db(junk / sig) < -35, "below -35 dB");
        }
    }
}

static double pitch_now(void) { return 1200 * log2(e.v[0].inc1 * SR / 220.0); }
static void t_wheels(void)
{
    double lo = 1e9, hi = -1e9, dark, open; int i;
    puts("\nThe wheels");
    plain(&e, &m, 3); lossy_post_note(&e, 57, 100); lossy_render(&e, l, r, SEC(0.2));
    const double at = pitch_now();
    e.bend = 1, e.bend_range = 2; lossy_render(&e, l, r, SEC(0.2));
    CHECK(fabs(pitch_now() - at - 200) < 0.5, "bend all the way up: %.1f cents", pitch_now() - at);
    e.bend = -1, e.bend_range = 12; lossy_render(&e, l, r, SEC(0.2));
    CHECK(fabs(pitch_now() - at + 1200) < 0.5, "and down, over an octave: %.1f", pitch_now() - at);
    e.bend = 0; lossy_render(&e, l, r, SEC(0.2));
    CHECK(fabs(pitch_now() - at) < 0.05, "let go: back (%.2f)", pitch_now() - at);
    e.wheel = 1; lossy_render(&e, l, r, SEC(0.3));
    for (i = 0; i < 1000; i++) { double c; lossy_render(&e, l, r, 32); c = pitch_now() - at; if (c < lo) lo = c; if (c > hi) hi = c; }
    CHECK(lo < -46 && lo > -51 && hi > 46 && hi < 51, "VIBRATO: %.0f to %.0f cents", lo, hi);
    set(&e, LP_CUTOFF, 50); e.wheel = 0; e.wheel_to = 1; lossy_render(&e, l, r, SEC(0.3)); lossy_render(&e, l, r, SEC(0.2)); dark = amp_at(l, SEC(0.2), 2200);
    e.wheel = 1; lossy_render(&e, l, r, SEC(0.3)); lossy_render(&e, l, r, SEC(0.2)); open = amp_at(l, SEC(0.2), 2200);
    CHECK(open > 3 * dark, "BRIGHT: the tenth harmonic %.1f times stronger", open / dark);
}
static double band(float *x, double lo, double hi) { double f, p = 0; for (f = lo; f < hi; f *= 1.03) { double a = amp_at(x, SEC(0.5), f); p += a * a; } return 10 * log10(p + 1e-20); }
static void t_ease(void)
{
    double low, top, low1, top1; float pk = 0, pk1 = 0, jump = 0; uint32_t i; int k;
    puts("\nEar comfort");
    plain(&e, &m, 3); set(&e, LP_CUTOFF, 127); set(&e, LP_WAVE1, LW_SAW); lossy_post_note(&e, 45, 100); lossy_render(&e, l, r, SEC(0.5));
    lossy_render(&e, l, r, SEC(0.5)); low = band(l, 100, 1000), top = band(l, 9000, 15000);
    e.ease = 1; lossy_render(&e, l, r, SEC(0.5));
    for (i = 1; i < SEC(0.2); i++) jump = fmaxf(jump, fabsf(l[i] - l[i - 1]));
    lossy_render(&e, l, r, SEC(0.5)); low1 = band(l, 100, 1000), top1 = band(l, 9000, 15000);
    CHECK(fabs(low1 - low + 3) < 0.6 && top1 - top < -6.5, "the lows %.1f dB, the highs %.1f", low1 - low, top1 - top);
    e.ease = 0; lossy_render(&e, l, r, SEC(0.5));
    CHECK(e.ease_now == 0, "off again: wholly out of the way");
    for (k = 0; k < 2; k++) {
        lossy_init(&e, &m, (float)SR, 5); e.ease = (uint8_t)k; set(&e, LP_LEVEL, 127); set(&e, LP_RES, 127); set(&e, LP_DRIVE, 100);
        for (i = 0; i < 6; i++) lossy_post_note(&e, 45 + 5 * (int)i, 127);
        lossy_render(&e, l, r, SEC(1)); lossy_render(&e, l, r, SEC(1));
        for (i = 0; i < SEC(1); i++) { float q = fabsf(l[i]); if (k) pk1 = fmaxf(pk1, q); else pk = fmaxf(pk, q); }
    }
    CHECK(pk1 <= 0.75f && pk1 < pk, "everything up: the peak is %.2f with it, %.2f without", pk1, pk);
    plain(&e, &m, 3); set(&e, LP_RES, 127); set(&e, LP_CUTOFF, 90); set(&e, LP_OSC_LEVEL, 0); lossy_post_note(&e, 57, 100); lossy_render(&e, l, r, SEC(1.0));
    low = 0; for (i = 0; i < SEC(1); i++) low += l[i] * l[i];
    e.ease = 1; lossy_render(&e, l, r, SEC(1)); lossy_render(&e, l, r, SEC(1)); low1 = 0; for (i = 0; i < SEC(1); i++) low1 += l[i] * l[i];
    CHECK(low1 < low * 1e-3, "the filter no longer sings by itself (%.0f dB)", 10 * log10((low1 + 1e-20) / (low + 1e-20)));
}
int main(void)
{
    t_clean(); t_seed(); t_filter(); t_bias(); t_drift(); t_rail(); t_board(); t_chip(); t_waves(); t_attack(); t_hand(); t_touch(); t_wheels(); t_ease(); t_play(); t_cores(); t_alias();
    printf("\n%d checks, %d failed\n", checks, bad);
    return bad != 0;
}
