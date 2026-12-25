/* SPDX-License-Identifier: MPL-2.0 */
/* Lossy: chorus, ping-pong delay, reverb. Mono in, stereo out. The delay's and reverb's 16-bit lines and the reverb's
 * layout are Subtract 101's (sub_fx.c, MPL-2.0, same author). The chorus and the delay are lossy; the reverb is not:
 * something has to be the room. */
#include "lossy_dsp.h"
#include "fastmath.h"

#define DLY_SCALE 8192.0f
#define RV_SCALE 4096.0f

static const uint16_t RV_LEN[12] = {1116, 1188, 1277, 1356, 1139, 1211, 1300, 1379, 556, 441, 579, 464};

static inline __attribute__((always_inline)) int16_t to16(float x, float scale)
{
    float v = x * scale;
    v = v > 32767.0f ? 32767.0f : v < -32768.0f ? -32768.0f : v;
    return (int16_t)v;
}
static inline __attribute__((always_inline)) float soft(float t)
{
    float q;
    t = t > 3.0f ? 3.0f : t < -3.0f ? -3.0f : t;
    q = t * t;
    return t * (27.0f + q) / (27.0f + 9.0f * q);
}
static void clear16(int16_t *p, uint32_t n) { while (n--) *p++ = 0; }

void lossy_fx_init(lossy_fx_t *fx, lossy_fxmem_t *mem, float sr)
{
    uint32_t i, base = 0;
    fx->m = mem;
    fx->rng = 0x2545F491u;
    for (i = 0; i < 12u; i++) {
        fx->rv_len[i] = (uint32_t)((float)RV_LEN[i] * sr * (1.0f / 44100.0f) + 0.5f);
        fx->rv_base[i] = base;
        base += fx->rv_len[i];
    }
    for (i = 0; i < LOSSY_CH_LEN; i++)
        mem->ch[i] = 0.0f;
    fx->dly_stale = fx->rv_stale = 1;
}

/* a bucket-brigade chorus: dull going in and coming out, duller as the clock slows (a longer delay), a little bent,
 * its two sides not quite alike; its hiss comes with the noise floor (CONDITION) */
static void chorus(lossy_t *e, float *l, float *r)
{
    lossy_fx_t *fx = &e->fx;
    const int two = e->p[LP_CHORUS] == 2;
    const float rate = two ? 0.83f : 0.5f, base = (two ? 6.0f : 7.0f) * 0.001f * e->sr, depth = (two ? 2.6f : 1.5f) * 0.001f * e->sr;
    const float n1 = 1.0f / (float)LOSSY_STEP, hiss = e->floor * (0.8f / 2147483648.0f), worn = (float)e->p[LP_CONDITION] * (0.12f / 127.0f);
    const float push = 1.0f + (float)e->p[LP_BIAS] * (1.5f / 127.0f), pull = 1.0f / push;
    float p0 = fx->ch_ph, p1 = p0 + rate * e->step_s, a0, a1, b0, b1, da, db, ca, cb, in = fx->ch_in, ol = fx->ch_l, or_ = fx->ch_r;
    uint32_t i, w = fx->ch_w, s = fx->rng;
    p1 -= p1 >= 1.0f ? 1.0f : 0.0f;
    fx->ch_ph = p1;
    a0 = base + depth * fm_sin_turns(p0);
    a1 = base + depth * fm_sin_turns(p1);
    b0 = base * (1.0f + worn) - depth * (1.0f - worn) * fm_sin_turns(p0);
    b1 = base * (1.0f + worn) - depth * (1.0f - worn) * fm_sin_turns(p1);
    da = (a1 - a0) * n1;
    db = (b1 - b0) * n1;
    ca = fm_minf(0.72f * base / a0, 0.95f);
    cb = fm_minf(0.72f * base / b0, 0.95f);
    for (i = 0; i < LOSSY_STEP; i++) {
        float pa = (float)(w + LOSSY_CH_LEN) - a0, pb = (float)(w + LOSSY_CH_LEN) - b0, dry = l[i], x, y, f;
        uint32_t k = (uint32_t)pa;
        s = s * 1664525u + 1013904223u;
        in += 0.8f * (dry - in);
        fx->m->ch[w] = soft(in * push) * pull + (float)(int32_t)s * hiss;
        f = pa - (float)k;
        x = fx->m->ch[k & (LOSSY_CH_LEN - 1u)];
        y = fx->m->ch[(k + 1u) & (LOSSY_CH_LEN - 1u)];
        ol += ca * (x + (y - x) * f - ol);
        k = (uint32_t)pb;
        f = pb - (float)k;
        x = fx->m->ch[k & (LOSSY_CH_LEN - 1u)];
        y = fx->m->ch[(k + 1u) & (LOSSY_CH_LEN - 1u)];
        or_ += cb * (x + (y - x) * f - or_);
        l[i] = 0.75f * (dry + ol);
        r[i] = 0.75f * (dry + or_);
        w = (w + 1u) & (LOSSY_CH_LEN - 1u);
        a0 += da;
        b0 += db;
    }
    fx->ch_w = w;
    fx->rng = s;
    fx->ch_in = fm_flush(in);
    fx->ch_l = fm_flush(ol);
    fx->ch_r = fm_flush(or_);
}

static void delay(lossy_t *e, float *l, float *r)
{
    lossy_fx_t *fx = &e->fx;
    const float wet = 0.7f * (float)e->p[LP_DLY_MIX] * (1.0f / 127.0f), fb = 0.85f * (float)e->p[LP_DLY_FB] * (1.0f / 127.0f);
    const float push = 0.8f + (float)e->p[LP_BIAS] * (2.0f / 127.0f), pull = 1.0f / push;
    float to = (0.040f + 0.460f * (float)e->p[LP_DLY_TIME] * (1.0f / 127.0f)) * e->sr, dl = fx->damp_l, dr = fx->damp_r, t;
    uint32_t i, w = fx->dly_w;
    to = fm_minf(to, (float)(LOSSY_DLY_LEN - 2u));
    if (fx->dly_stale) {
        clear16(fx->m->dl, LOSSY_DLY_LEN);
        clear16(fx->m->dr, LOSSY_DLY_LEN);
        fx->dly_stale = 0;
        fx->dly_t = to;
        dl = dr = 0.0f;
    }
    t = fx->dly_t;
    to = (to - t) * (0.02f / (float)LOSSY_STEP);            /* a new time glides there, as a tape would */
    for (i = 0; i < LOSSY_STEP; i++) {
        float at = (float)w - t, f, a, b, yl, yr;
        uint32_t i0, i1;
        if (at < 0.0f)
            at += (float)LOSSY_DLY_LEN;
        i0 = (uint32_t)at;
        f = at - (float)i0;
        i0 = i0 >= LOSSY_DLY_LEN ? 0u : i0;
        i1 = i0 + 1u >= LOSSY_DLY_LEN ? 0u : i0 + 1u;
        a = (float)fx->m->dl[i0];
        b = (float)fx->m->dl[i1];
        yl = (a + (b - a) * f) * (1.0f / DLY_SCALE);
        a = (float)fx->m->dr[i0];
        b = (float)fx->m->dr[i1];
        yr = (a + (b - a) * f) * (1.0f / DLY_SCALE);
        dl += 0.45f * (yl - dl);
        dr += 0.45f * (yr - dr);
        fx->m->dl[w] = to16(soft((0.5f * (l[i] + r[i]) + fb * dr) * push) * pull, DLY_SCALE);
        fx->m->dr[w] = to16(fb * dl, DLY_SCALE);
        l[i] += wet * yl;
        r[i] += wet * yr;
        w = w + 1u >= LOSSY_DLY_LEN ? 0u : w + 1u;
        t += to;
    }
    fx->dly_w = w;
    fx->dly_t = t;
    fx->damp_l = fm_flush(dl);
    fx->damp_r = fm_flush(dr);
}

static void reverb(lossy_t *e, float *l, float *r)
{
    lossy_fx_t *fx = &e->fx;
    const float fb = 0.70f + 0.28f * (float)e->p[LP_REV_SIZE] * (1.0f / 127.0f), wet = 1.8f * (float)e->p[LP_REV_MIX] * (1.0f / 127.0f);
    uint32_t i, c, side;
    if (fx->rv_stale) {
        clear16(fx->m->rv, LOSSY_RV_POOL);
        for (c = 0; c < 8u; c++)
            fx->rv_filt[c] = 0.0f;
        fx->rv_stale = 0;
    }
    for (i = 0; i < LOSSY_STEP; i++) {
        float x = (l[i] + r[i]) * 0.015f, out[2];
        for (side = 0; side < 2u; side++) {
            float acc = 0.0f;
            for (c = 0; c < 4u; c++) {
                uint32_t k = side * 4u + c;
                int16_t *at = &fx->m->rv[fx->rv_base[k] + fx->rv_pos[k]];
                float y = (float)*at * (1.0f / RV_SCALE);
                fx->rv_filt[k] = y * 0.7f + fx->rv_filt[k] * 0.3f;
                *at = to16(x + fx->rv_filt[k] * fb, RV_SCALE);
                if (++fx->rv_pos[k] >= fx->rv_len[k])
                    fx->rv_pos[k] = 0;
                acc += y;
            }
            for (c = 0; c < 2u; c++) {
                uint32_t k = 8u + side * 2u + c;
                int16_t *at = &fx->m->rv[fx->rv_base[k] + fx->rv_pos[k]];
                float y = (float)*at * (1.0f / RV_SCALE);
                *at = to16(acc + y * 0.5f, RV_SCALE);
                acc = y - acc;
                if (++fx->rv_pos[k] >= fx->rv_len[k])
                    fx->rv_pos[k] = 0;
            }
            out[side] = acc;
        }
        l[i] += wet * out[0];
        r[i] += wet * out[1];
    }
    for (c = 0; c < 8u; c++)
        fx->rv_filt[c] = fm_flush(fx->rv_filt[c]);
}

void lossy_fx(lossy_t *e, float *l, float *r)
{
    uint32_t i;
    if (e->p[LP_CHORUS])
        chorus(e, l, r);
    else
        for (i = 0; i < LOSSY_STEP; i++)
            r[i] = l[i];
    if (e->p[LP_DLY_MIX])
        delay(e, l, r);
    else
        e->fx.dly_stale = 1;
    if (e->p[LP_REV_MIX])
        reverb(e, l, r);
    else
        e->fx.rv_stale = 1;
}
