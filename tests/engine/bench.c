/* SPDX-License-Identifier: MPL-2.0 */
/* Work per frame, for counting under valgrind:   valgrind --tool=callgrind --callgrind-out-file=/dev/null bench VOICES FX MACROS
 * A guide only: the FM-1's own load meter decides. */
#include <stdlib.h>
#include "lossy_dsp.h"
static lossy_t e;
static lossy_fxmem_t m;
static float l[128], r[128];
int main(int c, char **a)
{
    int v = c > 1 ? atoi(a[1]) : 6, fx = c > 2 ? atoi(a[2]) : 1, mac = c > 3 ? atoi(a[3]) : 1, i;
    lossy_init(&e, &m, 44117.647f, 1);
    lossy_set_param(&e, LP_SUB, 60);
    for (i = LP_CONDITION; i <= LP_PROXIMITY; i++) lossy_set_param(&e, (uint32_t)i, mac ? 127 : 0);
    lossy_set_param(&e, LP_BOARD, LBD_CRAMPED);
    if (fx) { lossy_set_param(&e, LP_CHORUS, 2); lossy_set_param(&e, LP_DLY_MIX, 60); lossy_set_param(&e, LP_REV_MIX, 60); }
    for (i = 0; i < v; i++) lossy_post_note(&e, 40 + 5 * i, 100);
    for (i = 0; i < 1000; i++) lossy_render(&e, l, r, 128);
    return 0;
}
