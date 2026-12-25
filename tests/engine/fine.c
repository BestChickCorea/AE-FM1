/* SPDX-License-Identifier: MPL-2.0 */
/* The engine against itself with its control steps eight times finer, nearer to a circuit, which has none.
 * run.sh builds this twice (LOSSY_STEP 32 and 4) and compares:   fine OUT        writes; fine A B   compares */
#include <math.h>
#include <stdio.h>
#include "lossy_dsp.h"
#define N 8192u
static lossy_t e;
static lossy_fxmem_t m;
static float l[N], r[N], x[N];
static double edge(const float *p) { double s = 0; int i; for (i = 2; i < 132; i++) { double d = p[i] - 2.0 * p[i - 1] + p[i - 2]; s += d * d; } return sqrt(s); }
int main(int c, char **a)
{
    static const char *NAME[3] = {"a plain note", "a fast filter sweep", "a very short note"};
    int k, i, bad = 0;
    FILE *f = fopen(a[1], c > 2 ? "rb" : "wb"), *g = c > 2 ? fopen(a[2], "rb") : 0;
    if (!f || (c > 2 && !g)) return 1;
    for (k = 0; k < 3; k++) {
        if (c > 2) {
            double q;
            if (fread(l, 4, N, f) != N || fread(x, 4, N, g) != N) return 1;
            q = 20 * log10(edge(l) / edge(x));
            printf("%s %s: its first 3 ms within %+.1f dB of steps eight times finer\n", fabs(q) < 1.5 ? "  ok  " : "FAIL  ", NAME[k], q);
            bad |= fabs(q) >= 1.5;
            continue;
        }
        lossy_init(&e, &m, 44117.647f, 5);
        for (i = LP_CONDITION; i <= LP_PROXIMITY; i++) lossy_set_param(&e, (uint32_t)i, 0);
        lossy_set_param(&e, LP_START, 1); lossy_set_param(&e, LP_MIX, 0); lossy_set_param(&e, LP_AMP_A, 0); lossy_set_param(&e, LP_AMP_S, 127);
        lossy_set_param(&e, LP_FLT_A, 0); lossy_set_param(&e, LP_KEYTRACK, 0); lossy_set_param(&e, LP_CUTOFF, k == 1 ? 40 : 127);
        lossy_set_param(&e, LP_RES, k == 1 ? 90 : 0); lossy_set_param(&e, LP_ENV_AMT, k == 1 ? 64 : 0);
        if (k == 1) { lossy_set_param(&e, LP_FLT_D, 20); lossy_set_param(&e, LP_FLT_S, 0); }
        if (k == 2) { lossy_set_param(&e, LP_AMP_D, 14); lossy_set_param(&e, LP_AMP_S, 0); }
        lossy_post_note(&e, 57, 100);
        lossy_render(&e, l, r, N);
        fwrite(l, 4, N, f);
    }
    return bad;
}
