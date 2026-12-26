/* SPDX-License-Identifier: MPL-2.0 */
/* Sound cues: a few quiet notes that say what a hand has done, so the screen need not be looked at. After Subtract 101's
 * app/cue.h (MPL-2.0, same author). One small sine mixed in after the synth and before MASTER, all of it above 400 Hz, which
 * the FM-1's speaker can play. Off unless the COMFORT page says. Part of app.c: cue() asks, from the main loop; cue_mix()
 * plays, in the audio interrupt. */
enum { CUE_MIDDLE, CUE_END, CUE_PAGE, CUE_DONE, CUE_NO, CUE_N };
typedef struct { float hz[3], on[3], len[3]; uint8_t n; } cue_t;      /* on and len in seconds */
static struct { cue_t next, now; volatile uint32_t asked; uint32_t seen, last; float t, ph; volatile uint8_t busy; } cues;
static int cue_quiet(void) { return cues.asked == cues.seen && !cues.busy; }
static void cue(uint32_t kind, uint32_t page)        /* page: CUE_PAGE's, 1 the first: the second note climbs with it */
{
    static const float SCALE[8] = {1047.0f, 1175.0f, 1319.0f, 1397.0f, 1568.0f, 1760.0f, 1976.0f, 2093.0f};
    static const cue_t C[CUE_N] = {
        [CUE_MIDDLE] = {{2093.0f}, {0.0f}, {0.014f}, 1},
        [CUE_END] = {{1568.0f, 1568.0f}, {0.0f, 0.07f}, {0.016f, 0.016f}, 2},
        [CUE_PAGE] = {{880.0f, 1047.0f}, {0.0f, 0.07f}, {0.06f, 0.09f}, 2},
        [CUE_DONE] = {{1047.0f, 1319.0f, 1568.0f}, {0.0f, 0.09f, 0.18f}, {0.11f, 0.11f, 0.22f}, 3},
        [CUE_NO] = {{622.0f, 466.0f}, {0.0f, 0.1f}, {0.1f, 0.16f}, 2},
    };
    const int32_t on = SET_V(S_CUES);
    if (!on || (on == 1 && kind > CUE_END) || kind >= CUE_N)
        return;
    cues.next = C[kind];
    if (kind == CUE_PAGE)
        cues.next.hz[1] = SCALE[page ? (page - 1u) & 7u : 0u];
    cues.last = kind + 1u;
    cues.asked = cues.asked + 1u;
}
static void cue_mix(float *l, float *r, uint32_t n)
{
    const float dt = 1.0f / 44117.647f;
    uint32_t i, k;
    if (cues.asked != cues.seen)
        cues.busy = 1, cues.seen = cues.asked, cues.now = cues.next, cues.t = 0.0f;
    if (!cues.busy)
        return;
    for (i = 0; i < n; i++, cues.t += dt) {
        float hz = 0.0f, env = 0.0f, s;
        int more = 0;
        for (k = 0; k < cues.now.n; k++) {
            const float a = cues.t - cues.now.on[k], len = cues.now.len[k];
            if (a >= 0.0f && a < len)
                hz = cues.now.hz[k], env = fm_minf(1.0f, a * 500.0f) * (1.0f - a / len);
            more |= a < len;
        }
        if (!more) {
            cues.busy = 0;
            return;
        }
        cues.ph += hz * dt;
        cues.ph -= fm_floorf(cues.ph);
        s = 0.1f * env * fm_sinf(6.2831853f * cues.ph);
        l[i] += s, r[i] += s;
    }
}
