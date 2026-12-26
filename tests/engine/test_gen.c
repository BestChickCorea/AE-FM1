/* SPDX-License-Identifier: MPL-2.0 */
/* The patterns (app/dsp/ae_gen.c): in time, in order, and nothing left sounding. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ae_gen.h"
static lossy_t e;
static lossy_fxmem_t m;
static gen_t g;
static uint8_t p[GEN_NP];
static int fails, checks;
#define CHECK(ok, ...) do { checks++; printf("  %s ", (ok) ? "ok  " : "FAIL"); printf(__VA_ARGS__); puts(""); fails += !(ok); } while (0)
static uint8_t tune[4096];
static uint32_t when[4096], n, t;
static void begin(void) { memset(&g, 0, sizeof g); lossy_init(&e, &m, 44117.647f, 1); gen_init(&g, p); lossy_set_param(&e, LP_AMP_R, 0); n = t = 0; }
static uint32_t most;
static void run(double s)
{
    uint32_t k = (uint32_t)(s * 44117.647 / LOSSY_STEP);
    float a[LOSSY_STEP], b[LOSSY_STEP], l[LOSSY_STEP], r[LOSSY_STEP];
    for (most = 0; k--; t += LOSSY_STEP) {
        const uint32_t was = g.notes;
        gen_step(&g, &e, p, LOSSY_STEP);
        if (g.notes != was && n < 4096u) tune[n] = g.last, when[n++] = t;
        lossy_control(&e), lossy_voices(&e, 0, 2, a), lossy_voices(&e, 2, 6, b), lossy_finish(&e, a, b, l, r);
        most = g.non > most ? g.non : most;
    }
}
static void keys(const int *k, int on) { for (; *k; k++) gen_note(&g, &e, p, *k, on ? 100 : 0); }
static int gates(void) { int i, c = 0; for (i = 0; i < 6; i++) c += e.v[i].gate; return c; }
/* a computer's clock: ticks up to jit ms late, read once a block of 128 as on the FM-1. Returns when each step began */
static double clk_next, clk_tick, now_s; static uint32_t jr = 7;
static double jitter(double ms) { jr = jr * 1664525u + 1013904223u; return (jr >> 8) / 16777216.0 * ms / 1000; }
static void clocked(double s, double bpm, double jit, int on)
{
    const double end = now_s + s; uint32_t i;
    while (now_s < end) {
        while (on && clk_tick <= now_s) { gen_clock(&g, &e, 0xF8, (uint32_t)(uint64_t)(clk_tick * 24e6)); clk_next += 60 / bpm / 24; clk_tick = clk_next + jitter(jit); }
        for (i = 0; i < 4; i++) { const uint32_t was = g.notes; gen_step(&g, &e, p, LOSSY_STEP); if (g.notes != was && n < 4096u) tune[n] = g.last, when[n++] = t; lossy_control(&e); t += LOSSY_STEP; }
        now_s += 128 / 44117.647;
    }
}
static void t_clock(void)
{
    static const int C4[] = {60, 64, 67, 0};
    uint32_t i, a; double worst = 0, d;
    puts("\nA clock from outside");
    begin(); g.follow = 1; now_s = 1; clk_next = clk_tick = 1;
    p[GEN_MODE] = GEN_ARP, p[GA_RATE] = 3, p[GEN_TEMPO] = 60;
    keys(C4, 1), keys(C4, 0);
    gen_clock(&g, &e, 0xFA, 0); clocked(2, 140, 3, 1);
    CHECK(fabs(gen_tempo(&g, &e) - 140) < 2, "140 BPM, 3 ms uneven: read as %.1f", gen_tempo(&g, &e));
    n = 0; g.want = 1; clocked(60, 140, 3, 1);
    CHECK(abs((int)n - 560) <= 2, "a minute of quarter beats: %u notes, 560 expected", n);
    for (i = 9; i < n; i++) { d = (when[i] - when[i - 1]) / 44117.647 * 1000 - 60000 / 140.0 / 4; if (fabs(d) > worst) worst = fabs(d); }
    CHECK(worst < 4, "from step to step at most %.1f ms uneven", worst);
    d = fmod(when[n - 1] / 44117.647 * 140 / 60 * 4 + 0.5, 1) - 0.5;
    CHECK(fabs(d) < 0.12, "after it all, %.0f ms off the clock's own grid", d * 60000 / 140 / 4);
    gen_clock(&g, &e, 0xFC, 0); clocked(0.2, 140, 3, 1);
    CHECK(!g.want && !gates(), "Stop: it stops, nothing held");
    n = 0; gen_clock(&g, &e, 0xFA, 0); a = t; clocked(1, 140, 0, 1);
    CHECK(g.want == 1 && n && (when[0] - a) / 44117.647 < 0.03 && tune[0] == 60, "Start: it goes on, from the first note, %.0f ms after", n ? (when[0] - a) / 44.117647 : -1);
    clocked(4, 90, 2, 1); n = 0; clocked(20, 90, 2, 1);
    CHECK(abs((int)n - 120) <= 1, "the tempo changed to 90: %u notes in 20 s, 120 expected", n);
    n = 0; clocked(0.6, 90, 0, 0); n = 0; clocked(10, 90, 0, 0);
    CHECK(!g.ext && abs((int)n - 40) <= 1, "the clock gone: on at its own 60 BPM, %u notes in 10 s", n);
    g.want = 0; clocked(0.1, 90, 0, 0); gen_clock(&g, &e, 0xFA, 0); clocked(0.3, 90, 0, 0);
    CHECK(!g.want, "FOLLOW: Start does not start what was not playing");
    g.follow = 2; n = 0; gen_clock(&g, &e, 0xFA, 0); clocked(1.05, 90, 0, 0);
    CHECK(g.want == 1 && n >= 3 && n <= 5, "START, and no clock after it: it plays at its own tempo (%u notes)", n);
    g.follow = 0; g.want = 0; clocked(0.1, 90, 0, 0); clk_next = clk_tick = now_s; clocked(1, 90, 0, 1); gen_clock(&g, &e, 0xFA, 0);
    CHECK(!g.ext && !g.want && gen_tempo(&g, &e) == 0, "OWN: a clock changes nothing");
    /* the pedal */
    begin(); keys(C4, 1); clocked(0.1, 90, 0, 0); gen_pedal(&g, &e, 1); keys(C4, 0); clocked(0.2, 90, 0, 0);
    CHECK(gates() == 3, "the pedal down, the keys let go: %d still held", gates());
    gen_note(&g, &e, p, 60, 100); clocked(0.05, 90, 0, 0); gen_pedal(&g, &e, 0); clocked(0.05, 90, 0, 0);
    CHECK(gates() == 1, "the pedal up: only the key still down (%d)", gates());
    gen_note(&g, &e, p, 60, 0); gen_pedal(&g, &e, 1); gen_note(&g, &e, p, 62, 100); gen_note(&g, &e, p, 62, 0); g.want = 1; clocked(0.3, 90, 0, 0); g.want = 0; clocked(0.05, 90, 0, 0); gen_pedal(&g, &e, 0); clocked(0.05, 90, 0, 0);
    CHECK(!gates(), "PLAY started and stopped with the pedal down: nothing left (%d)", gates());
}
int main(void)
{
    static const int A[] = {60, 64, 67, 0}, B[] = {50, 53, 57, 60, 0};
    static const uint8_t UP[6] = {60, 64, 67, 72, 76, 79};
    uint32_t i, k, bpm;
    int ok;
    puts("\nPATTERNS");
    begin();
    keys(A, 1);
    CHECK(gates() == 3, "stopped, the keys sound: %d voices", gates());
    g.want = 1; run(0.01);
    CHECK(gates() == 1, "started, they become the chord: %d voice", gates());
    keys(A, 0); run(2.0);
    for (ok = 1, i = 0; i < 12; i++) ok &= tune[i] == UP[i % 6];
    CHECK(ok, "ARP up over two octaves, still going with the keys let go");
    keys(B, 1); keys(B, 0); n = 0; run(2);
    for (ok = 1, i = 0; i < n; i++) ok &= tune[i] != 64;
    CHECK(ok && g.nheld == 4, "a new chord takes its place (%u notes)", g.nheld);
    g.want = 0; run(0.05);
    CHECK(gates() == 0 && g.non == 0, "stopped: nothing held");
    for (bpm = 40; bpm <= 240; bpm += 50) {
        begin(); p[GEN_TEMPO] = (uint8_t)bpm; g.want = 1; run(60);
        CHECK(fabs((double)(when[n - 1] - when[0]) / (n - 1) / (44117.647 * 15 / bpm) - 1) < 2e-4, "%u BPM, sixteenths for a minute: %u notes, %.3f ms apart", bpm, n, (when[n - 1] - when[0]) / 44.117647 / (n - 1));
    }
    begin(); p[GA_GATE] = 48; g.want = 1; run(3);
    CHECK(most == 3 || most == 4, "GATE 300%%: %u notes overlap", most);
    for (k = 0; k < 5; k++) {
        begin(); p[GEN_MODE] = GEN_ARP; p[GA_PAT] = (uint8_t)k; g.want = 1; run(4);
        for (i = 1, ok = 0; i < n; i++) ok += tune[i] < tune[i - 1];
        CHECK(n > 25 && (k == 0 ? ok < (int)n / 4 : k == 1 ? ok > (int)n / 2 : 1), "ORDER %u: %u notes, %d downward", k, n, ok);
    }
    for (k = 0; k < 8; k++) {
        begin(); p[GEN_MODE] = GEN_CHORDS; p[GC_PROG] = (uint8_t)k; p[GC_VOICE] = (uint8_t)(k & 3u); p[GC_RHY] = (uint8_t)(k % 6u); g.want = 1; run(20); i = most;
        g.want = 0; run(0.05);
        CHECK(n > 8 && i >= 3 && i <= 6 && gates() == 0, "CHORDS %u: %u strikes, at most %u notes, silent after", k, n, i);
    }
    begin(); p[GEN_MODE] = GEN_CHORDS; g.want = 1; run(1); gen_note(&g, &e, p, 67, 100); gen_note(&g, &e, p, 67, 0);
    CHECK(p[GC_KEY] == 7 && g.moved, "a key moves the progression: G");
    begin(); p[GEN_MODE] = GEN_EUCLID; p[GE_RATE] = 3; g.want = 1; run(60 * 4.0 / 110 * 4 - 0.02);
    CHECK(n == 24, "EUCLID 3 in 8, four bars: %u hits", n);
    begin(); p[GEN_MODE] = GEN_TURING; p[GT_CHANGE] = 0; g.want = 1; run(30);
    for (ok = 1, i = 8; i < n; i++) ok &= tune[i] == tune[i - 8];
    CHECK(ok && n > 40, "TURING locked: the same eight notes for %u", n);
    begin(); p[GEN_MODE] = GEN_TURING; p[GT_CHANGE] = 8; g.want = 1; run(30);
    for (ok = 0, i = 8; i < n; i++) ok += tune[i] != tune[i - 8];
    CHECK(ok > (int)n / 4, "and at 50%% it changes: %d of %u", ok, n);
    begin(); p[GEN_MODE] = GEN_HOLD; g.want = 1; run(5);
    CHECK(gates() == 4 && g.notes == 4, "HOLD: four notes, struck once");
    keys(A, 1); keys(A, 0); run(1);
    CHECK(gates() == 3, "a new chord changes only what differs: %d voices", gates());
    g.want = 2; run(1); CHECK(gates() == 6, "the LOAD page's: %d voices", gates());
    g.want = 1; p[GEN_MODE] = GEN_ARP; run(1); CHECK(g.non <= 1, "back to ARP: nothing left from HOLD");
    for (i = 0; i < 4000; i++) { g.rng += i * 7919u; g.want = (uint8_t)(g.rng >> 9 & 1u); p[GEN_MODE] = (uint8_t)((i * 7u) % 5u); p[GA_GATE] = (uint8_t)(1u + i % 48u); run(0.013); gen_note(&g, &e, p, 40 + (int)(i * 13u % 40u), i & 1 ? 100 : 0); gen_note(&g, &e, p, 40 + (int)((i - 1u) * 13u % 40u), 0); }
    for (i = 0; i < 128; i++) gen_note(&g, &e, p, (int)i, 0);
    g.want = 0; run(0.5);
    CHECK(gates() == 0 && !lossy_active(&e), "4,000 starts, stops, changes and keys at random: nothing left sounding");
    {   /* POLY, MONO and UNISON changed, and patterns started, under held keys: nothing may stay on */
        uint32_t s1 = 1, bad = 0, r;
        for (r = 0; r < 300; r++) {
            uint8_t d[128] = {0};
            begin();
            for (i = 0; i < 200; i++) {
                uint32_t q, note;
                s1 = s1 * 1664525u + 1013904223u, q = s1 >> 12, note = 36 + (q >> 5) % 30;
                if ((q & 31) < 2) lossy_set_param(&e, LP_PLAY, (int)((q >> 10) % 3));
                else if ((q & 31) == 3 && (r & 1)) g.want = !g.want;
                else d[note] ^= 1, gen_note(&g, &e, p, (int)note, d[note] ? 100 : 0);
                run(0.003);
            }
            g.want = 0; run(0.01);
            for (i = 0; i < 128; i++) if (d[i]) gen_note(&g, &e, p, (int)i, 0);
            run(0.02); bad += gates() > 0;
        }
        CHECK(!bad, "300 runs of playing while POLY, MONO and UNISON change: %u left a note on", bad);
    }
    t_clock();
    printf("\n%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
