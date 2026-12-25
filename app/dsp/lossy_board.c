/* SPDX-License-Identifier: MPL-2.0 */
/* Lossy: the virtual circuit board. Places in, coupling out (lossy_mesh). Runs in the main loop, only when a board
 * changes. The laws are the usual ones for closeness, softened near zero; their sizes are not real ones: a real board's
 * coupling is mostly inaudible, so the board gives the pattern and PROXIMITY the amount. Every row that could feed on
 * itself is held to a sum of 1, so no layout can run away. */
#include "lossy_dsp.h"

#define V(ox, oy, fx, fy, ax, ay) {ox, oy}, {fx, fy}, {ax, ay}
const lossy_board_t LOSSY_BOARD[LOSSY_BOARDS] = {
    /* VOICE CARDS: six cards in a rack, each with its own feed, metal between them */
    [LBD_CARDS] = {{V(20, 20, 20, 60, 20, 100), V(55, 20, 55, 60, 55, 100), V(90, 20, 90, 60, 90, 100),
                    V(125, 20, 125, 60, 125, 100), V(160, 20, 160, 60, 160, 100), V(195, 20, 195, 60, 195, 100),
                    {240, 60}}, 1, 85},
    /* ONE BIG BOARD: two rows of three, one supply trace */
    [LBD_BIG] = {{V(20, 20, 45, 20, 65, 30), V(95, 20, 120, 20, 140, 30), V(170, 20, 195, 20, 215, 30),
                  V(20, 90, 45, 90, 65, 80), V(95, 90, 120, 90, 140, 80), V(170, 90, 195, 90, 215, 80),
                  {240, 55}}, 0, 0},
    /* CRAMPED: everything in one corner of a small board, oscillators beside other voices' filters */
    [LBD_CRAMPED] = {{V(10, 10, 32, 12, 18, 22), V(26, 10, 14, 34, 34, 24), V(42, 12, 24, 36, 50, 22),
                      V(10, 40, 44, 34, 20, 48), V(28, 44, 52, 40, 36, 52), V(46, 46, 36, 14, 54, 54),
                      {70, 30}}, 0, 0},
    /* HOT CORNER: five voices spaced out, the sixth by the power supply, at the far end of the trace's heat */
    [LBD_HOT] = {{V(170, 20, 150, 20, 160, 35), V(130, 20, 110, 20, 120, 35), V(90, 20, 70, 25, 80, 40),
                  V(60, 50, 55, 70, 45, 60), V(40, 80, 50, 95, 30, 90), V(22, 102, 30, 110, 14, 112),
                  {8, 118}}, 0, 0},
};

static float dist2(const lossy_board_t *b, uint32_t i, uint32_t j)
{
    float dx = (float)b->at[i][0] - (float)b->at[j][0], dy = (float)b->at[i][1] - (float)b->at[j][1];
    return dx * dx + dy * dy;
}
static float near2(float d2, float r) { return 1.0f / (1.0f + d2 / (r * r)); }      /* 1 touching, 1/2 at r mm */
static float root(float x)                                       /* (few and slow: a board changes rarely) */
{
    float y = x > 1.0f ? x : 1.0f;
    int i;
    for (i = 0; i < 14; i++)
        y = 0.5f * (y + x / y);
    return y;
}

void lossy_mesh(lossy_mesh_t *m, const lossy_board_t *b)
{
    float open = 1.0f - 0.01f * (float)(b->shield > 100u ? 100u : b->shield), len[LOSSY_VOICES], mean = 0.0f, far = 0.0f;
    uint32_t v, u, k, at, used = 0;
    for (v = 0; v < LOSSY_VOICES; v++) {
        float hs = 0.0f, ps = 0.0f, best[2] = {-1.0f, -1.0f};
        m->near[v][0] = m->near[v][1] = (uint8_t)v;
        for (u = 0; u < LOSSY_VOICES; u++) {
            float o = u == v ? 1.0f : open, h, p, s;
            h = o * near2(dist2(b, LB_PART(v, LB_OSC), LB_PART(u, LB_VCA)), 22.0f);     /* heat spreads widely */
            p = u == v ? 0.0f : o * near2(dist2(b, LB_PART(v, LB_OSC), LB_PART(u, LB_OSC)), 16.0f);
            h *= u == v ? 0.2f : 1.0f;            /* its own is mostly trimmed out where it is made */
            m->heat[v][u] = h, hs += h;
            m->pull[v][u] = p, ps += p;
            if (u == v)
                continue;
            s = o * near2(dist2(b, LB_PART(v, LB_FILT), LB_PART(u, LB_OSC)), 12.0f);    /* stray signal: close only */
            if (s > best[0]) {
                best[1] = best[0], m->near[v][1] = m->near[v][0];
                best[0] = s, m->near[v][0] = (uint8_t)u;
            } else if (s > best[1])
                best[1] = s, m->near[v][1] = (uint8_t)u;
        }
        for (u = 0; u < LOSSY_VOICES; u++) {
            if (hs > 1.0f)
                m->heat[v][u] /= hs;
            if (ps > 1.0f)
                m->pull[v][u] /= ps;
        }
        for (k = 0; k < 2u; k++)
            m->bleed[v][k] = best[k] / (best[0] + best[1] > 1.0f ? best[0] + best[1] : 1.0f);
        m->psu_heat[v] = near2(dist2(b, LB_PART(v, LB_OSC), LB_PSU), 25.0f);
        m->hum[v] = near2(dist2(b, LB_PART(v, LB_FILT), LB_PSU), 25.0f);
    }
    /* the supply: a feed each, or one trace from the power supply to the nearest VCA, on to the nearest left, .. */
    for (at = LB_PSU, k = 0, mean = 0.0f; k < LOSSY_VOICES; k++) {
        uint32_t pick = 0;
        float dm = 1e30f;
        for (v = 0; v < LOSSY_VOICES; v++) {
            float d = used >> v & 1u ? 1e30f : dist2(b, at, LB_PART(v, LB_VCA));
            if (d < dm)
                dm = d, pick = v;
        }
        used |= 1u << pick;
        if (b->star)
            len[pick] = root(dm);
        else {
            far += root(dm);
            len[pick] = far;
            at = LB_PART(pick, LB_VCA);
        }
    }
    for (v = 0, far = 0.0f; v < LOSSY_VOICES; v++)
        mean += len[v] * (1.0f / (float)LOSSY_VOICES);
    for (v = 0; v < LOSSY_VOICES; v++) {
        float d = len[v] > mean ? len[v] - mean : mean - len[v];
        far = d > far ? d : far;
    }
    for (v = 0; v < LOSSY_VOICES; v++)                /* (separate feeds differ less) */
        m->rail[v] = far > 0.0f ? (len[v] - mean) / far * (b->star ? 0.3f : 1.0f) : 0.0f;
}
