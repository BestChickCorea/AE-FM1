/* SPDX-License-Identifier: MPL-2.0 */
/* Listening files.   render_wavs OUTDIR */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "lossy_dsp.h"
#define SRI 44118
#define MAXN (SRI * 60)
static lossy_t e;
static lossy_fxmem_t m;
static float L[MAXN], R[MAXN];
static uint32_t at;
static const char *dir;

static void set(int id, int v) { lossy_set_param(&e, (uint32_t)id, v); }
static void run(double s) { uint32_t n = (uint32_t)(s * 44117.647) / 32u * 32u; if (at + n < MAXN) lossy_render(&e, L + at, R + at, n), at += n; }
static void on(int n) { lossy_post_note(&e, n, 100); }
static void off(int n) { lossy_post_note(&e, n, 0); }
static void start(void) { at = 0; lossy_init(&e, &m, 44117.647f, 0xF311); set(LP_CONDITION, 0); set(LP_BIAS, 0); }
static void put(FILE *f, uint32_t v, int n) { while (n--) fputc((int)(v & 255u), f), v >>= 8; }
static void save(const char *name)
{
    char path[600];
    FILE *f;
    uint32_t i;
    double pk = 0, s = 0;
    for (i = 0; i < at; i++) { pk = fabs(L[i]) > pk ? fabs(L[i]) : pk; pk = fabs(R[i]) > pk ? fabs(R[i]) : pk; s += L[i] * L[i] + R[i] * R[i]; }
    snprintf(path, sizeof path, "%s/%s.wav", dir, name);
    f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    fwrite("RIFF", 1, 4, f); put(f, 36 + at * 4, 4); fwrite("WAVEfmt ", 1, 8, f); put(f, 16, 4); put(f, 1, 2); put(f, 2, 2);
    put(f, SRI, 4); put(f, SRI * 4, 4); put(f, 4, 2); put(f, 16, 2); fwrite("data", 1, 4, f); put(f, at * 4, 4);
    for (i = 0; i < at; i++) { put(f, (uint32_t)(int32_t)lrintf(L[i] * 32000), 2); put(f, (uint32_t)(int32_t)lrintf(R[i] * 32000), 2); }
    fclose(f);
    printf("%-34s %5.1f s  peak %.2f  loudness %.1f dB\n", name, at / 44117.647, pk, 10 * log10(s / (2 * at)));
}

static void pad(void)
{
    set(LP_WAVE1, LW_SAW); set(LP_WAVE2, LW_SAW); set(LP_DETUNE, 5); set(LP_CUTOFF, 78); set(LP_RES, 40); set(LP_ENV_AMT, 14);
    set(LP_AMP_A, 45); set(LP_AMP_D, 80); set(LP_AMP_S, 105); set(LP_AMP_R, 60); set(LP_FLT_A, 55); set(LP_FLT_D, 80); set(LP_FLT_S, 60);
    set(LP_LEVEL, 100);
}
static void bass(void)
{
    set(LP_WAVE1, LW_SAW); set(LP_WAVE2, LW_PULSE); set(LP_SEMI, 0); set(LP_DETUNE, 4); set(LP_SUB, 60); set(LP_CUTOFF, 48); set(LP_RES, 55);
    set(LP_ENV_AMT, 34); set(LP_AMP_A, 0); set(LP_AMP_D, 60); set(LP_AMP_S, 70); set(LP_AMP_R, 25); set(LP_FLT_A, 0); set(LP_FLT_D, 48); set(LP_FLT_S, 10);
    set(LP_PLAY, LM_MONO);
}
static void chords(double hold)
{
    static const int C[4][4] = {{45, 60, 64, 67}, {41, 57, 60, 64}, {48, 55, 64, 71}, {43, 59, 62, 66}};
    int i, k;
    for (i = 0; i < 4; i++) {
        for (k = 0; k < 4; k++) on(C[i][k]);
        run(hold);
        for (k = 0; k < 4; k++) off(C[i][k]);
        run(0.15);
    }
    run(0.8);
}
static void bassline(void)
{
    static const int B[16] = {33, 0, 33, 45, 0, 33, 36, 0, 31, 0, 31, 43, 0, 40, 38, 36};
    int i, j;
    for (j = 0; j < 2; j++) for (i = 0; i < 16; i++) {
        if (B[i]) on(B[i]);
        run(0.10);
        if (B[i]) off(B[i]);
        run(0.05);
    }
    run(0.4);
}
static void stabs(void)                       /* a held low note under hard chords: hear it duck */
{
    int i, k;
    static const int C[4] = {57, 60, 64, 69};
    on(33);
    for (i = 0; i < 8; i++) {
        run(0.12);
        for (k = 0; k < 4; k++) on(C[k] + (i > 3 ? -2 : 0));
        run(0.18);
        for (k = 0; k < 4; k++) off(C[k] + (i > 3 ? -2 : 0));
        run(0.2);
    }
    off(33);
    run(0.8);
}

int main(int c, char **a)
{
    int i, k;
    dir = c > 1 ? a[1] : ".";
    start(); pad();
    for (i = 0; i < 3; i++) { set(LP_CONDITION, i * 63 + (i == 2)); chords(1.6); }
    save("1_CONDITION_pad_0_50_100");
    start(); pad(); set(LP_AMP_A, 2); set(LP_FLT_A, 0); set(LP_AMP_R, 30); set(LP_SUB, 50); set(LP_FLT_S, 30); set(LP_FLT_D, 55); set(LP_ENV_AMT, 26); set(LP_CUTOFF, 66);
    for (i = 0; i < 3; i++) { set(LP_RAIL, i * 63 + (i == 2)); stabs(); }
    save("2_RAIL_stabs_0_50_100");
    start(); bass();
    for (i = 0; i < 3; i++) { set(LP_BIAS, i * 63 + (i == 2)); set(LP_DRIVE, 40); bassline(); }
    save("3_BIAS_bass_0_50_100");
    start(); pad(); set(LP_DETUNE, 2);
    for (i = 0; i < 3; i++) { set(LP_BOARD, LBD_CRAMPED); set(LP_PROXIMITY, i * 63 + (i == 2)); chords(1.6); }
    save("4_PROXIMITY_pad_0_50_100");
    /* a filter singing by itself, swept slowly while its neighbour holds a low saw: smooth alone, catching when crowded */
    start(); set(LP_BOARD, LBD_CRAMPED);
    for (k = 0; k < 2; k++) {
        set(LP_PROXIMITY, k * 127); set(LP_RES, 122); set(LP_OSC_LEVEL, 60); set(LP_MIX, 0); set(LP_ENV_AMT, 0); set(LP_KEYTRACK, 0); set(LP_AMP_S, 127); set(LP_AMP_R, 20);
        on(33); on(45);
        for (i = 45; i < 100; i++) { set(LP_CUTOFF, i); run(0.13); }
        off(33); off(45);
        run(0.7);
    }
    save("5_PROXIMITY_filter_sweep_0_100");
    /* the same busy phrase on each board: cards, big, cramped, hot corner */
    start(); pad(); set(LP_AMP_A, 2); set(LP_FLT_A, 0); set(LP_RES, 112); set(LP_CUTOFF, 62); set(LP_ENV_AMT, 24); set(LP_FLT_D, 66); set(LP_FLT_S, 20); set(LP_DETUNE, 3); set(LP_PROXIMITY, 110);
    set(LP_CONDITION, 50);
    for (k = 0; k < 4; k++) {
        static const int N[12] = {45, 52, 57, 60, 64, 57, 43, 50, 55, 59, 62, 67};
        set(LP_BOARD, k);
        for (i = 0; i < 24; i++) { on(N[i % 12]); run(0.17); off(N[(i + 9) % 12]); run(0.03); }
        lossy_all_off(&e); run(1.0);
    }
    save("6_BOARDS_cards_big_cramped_hot");
    /* the lot, with the effects: first with every macro at 0, then as I would set them */
    start(); pad(); set(LP_CHORUS, 1); set(LP_DLY_MIX, 28); set(LP_DLY_FB, 55); set(LP_REV_MIX, 34); set(LP_LEVEL, 90);
    for (i = 0; i < 2; i++) {
        if (i) { set(LP_CONDITION, 75); set(LP_RAIL, 60); set(LP_BIAS, 55); set(LP_PROXIMITY, 60); set(LP_BOARD, LBD_HOT); }
        chords(1.9); run(1.5);
    }
    save("7_ALL_clean_then_lossy_with_effects");
    start(); bass(); set(LP_PLAY, LM_UNISON); set(LP_SEMI, 0); set(LP_CUTOFF, 70); set(LP_RES, 70); set(LP_SUB, 0); set(LP_WAVE2, LW_SAW); set(LP_GLIDE, 45); set(LP_AMP_S, 110); set(LP_DLY_MIX, 30); set(LP_FLT_D, 70); set(LP_FLT_S, 40);
    for (i = 0; i < 3; i++) {
        static const int N[8] = {57, 60, 64, 69, 67, 64, 62, 60};
        set(LP_CONDITION, i * 63 + (i == 2));
        for (k = 0; k < 8; k++) { on(N[k]); run(0.32); if (k) off(N[k - 1]); }
        run(0.5); off(N[7]); run(0.9);
    }
    save("8_UNISON_lead_condition_0_50_100");
    return 0;
}
