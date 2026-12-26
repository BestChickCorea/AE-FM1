/* SPDX-License-Identifier: MPL-2.0 */
/* What PLAY plays (ae_gen.h). No divide by a constant here: this chip's compiler makes a 64-bit multiply of one. */
#include "ae_gen.h"

#define N(key, label, what, lo, hi, def) {key, label, what, lo, hi, def, 0}
#define C(key, label, what, list, n, def) {key, label, what, 0, (n) - 1, def, list}
#define RATES "1/4|1/8|1/8T|1/16|1/16T|1/32"
const lossy_param_t GEN_PARAM[GEN_NP] = {
    [GEN_MODE] = C("pattern.play", "PLAY PLAYS", "What the PLAY button starts.", "ARP|CHORDS|EUCLID|TURING|HOLD", 5, 0),
    [GEN_TEMPO] = N("pattern.tempo", "TEMPO", "Or tap it: hold SEL and tap PLAY in time.", 40, 240, 110),
    [GA_PAT] = C("arp.order", "ORDER", "The order the chord's notes come in.", "UP|DOWN|UP-DOWN|RANDOM|AS PLAYED", 5, 0),
    [GA_RATE] = C("arp.rate", "RATE", "How many notes to a beat.", RATES, 6, 3),
    [GA_OCT] = N("arp.octaves", "OCTAVES", "How far the chord climbs.", 0, 3, 1),
    [GA_GATE] = N("arp.gate", "GATE", "Short to overlapping. Over 100% notes run together, so voices meet.", 1, 48, 10),
    [GC_PROG] = C("chords.progression", "CHORDS", "Four chords, or twelve bars of blues.", "POP|JAZZ|ROCK|DOO-WOP|EPIC|MINOR|SAD POP|BLUES", 8, 0),
    [GC_VOICE] = C("chords.voicing", "VOICING", "Close, richer, wide, or neither major nor minor.", "TRIAD|SEVENTH|OPEN|POWER", 4, 0),
    [GC_RHY] = C("chords.rhythm", "RHYTHM", "When each bar's chord is struck.", "WHOLE|HALF|QUARTER|EIGHTHS|OFFBEAT|PUSH", 6, 1),
    [GC_KEY] = C("chords.key", "KEY", "While it plays, a key you press sets it too.", "C|C#|D|D#|E|F|F#|G|G#|A|A#|B", 12, 0),
    [GE_STEPS] = N("euclid.steps", "STEPS", "How long before it repeats.", 1, 16, 8),
    [GE_HITS] = N("euclid.hits", "HITS", "Hits, spread as evenly as they go.", 0, 16, 3),
    [GE_ROT] = N("euclid.rotate", "ROTATE", "The same rhythm, begun later.", 0, 15, 0),
    [GE_RATE] = C("euclid.rate", "RATE", "How many steps to a beat.", RATES, 6, 3),
    [GT_LEN] = N("turing.length", "LENGTH", "How many notes before it loops.", 2, 16, 8),
    [GT_CHANGE] = N("turing.change", "CHANGE", "0 is locked: the same tune each time. Up, it rewrites itself.", 0, 16, 2),
    [GT_RANGE] = N("turing.range", "RANGE", "A hum, a tune, or leaps.", 0, 2, 1),
    [GT_RATE] = C("turing.rate", "RATE", "How many notes to a beat.", RATES, 6, 1),
};
static const float BEATS[6] = {1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f};
static const char NOTE[12][3] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
/* the progressions: each chord's root over the key, and whether it is minor */
static const uint8_t ROOT[8][12] = {{0, 7, 9, 5}, {2, 7, 0, 0}, {0, 5, 7, 7}, {0, 9, 5, 7}, {0, 8, 3, 10}, {0, 5, 7, 0}, {9, 5, 0, 7},
                                    {0, 0, 0, 0, 5, 5, 0, 0, 7, 5, 0, 7}};
static const uint8_t MINOR[8][12] = {{0, 0, 1, 0}, {1, 0, 0, 0}, {0}, {0, 1, 0, 0}, {1, 0, 0, 0}, {1, 1, 1, 1}, {1, 0, 0, 0}, {0}};
static const uint8_t RMASK[6] = {0x01, 0x11, 0x55, 0xFF, 0xAA, 0x49};    /* which of a bar's eighths begin the chord */
static const uint8_t RLEN[6] = {8, 4, 2, 1, 1, 3};                       /* and how many it lasts */
static const uint8_t PENT[5] = {0, 2, 4, 7, 9};
static const uint8_t SIX[LOSSY_VOICES] = {45, 57, 60, 64, 67, 72};

void gen_init(gen_t *g, uint8_t *p)
{
    static const uint8_t FIRST[4] = {57, 60, 64, 67};
    uint32_t i;
    for (i = 0; i < GEN_NP; i++)
        p[i] = (uint8_t)GEN_PARAM[i].def;
    for (i = 0; i < 4u; i++)             /* something to hear at once */
        g->held[i] = FIRST[i];
    g->nheld = 4, g->root = 57, g->reg = 0x5A2Du;
}
int gen_valid(const uint8_t *p)
{
    uint32_t i;
    for (i = 0; i < GEN_NP; i++)
        if (p[i] < GEN_PARAM[i].lo || p[i] > GEN_PARAM[i].hi)
            return 0;
    return 1;
}
static char *n_(char *d, uint32_t v)     /* 0 .. 999 */
{
    uint32_t h = 0, t = 0;
    while (v >= 100u) v -= 100u, h++;
    while (v >= 10u) v -= 10u, t++;
    if (h) *d++ = (char)('0' + h);
    if (h || t) *d++ = (char)('0' + t);
    *d++ = (char)('0' + v);
    *d = 0;
    return d;
}
void gen_text(uint32_t k, int32_t v, char *t)
{
    const uint32_t pc = k == GA_GATE || k == GT_CHANGE, oct = k == GA_OCT || k == GT_RANGE;
    const char *u = k == GEN_TEMPO ? " BPM" : pc ? "%" : oct ? " OCT" : "";
    t = n_(t, pc ? ((uint32_t)v * 100u + 8u) >> 4 : (uint32_t)v + oct);
    while ((*t++ = *u++))
        ;
}

/* ---- what to play ---- */
uint32_t gen_arp_list(const gen_t *g, const uint8_t *p, uint8_t out[GEN_LIST])
{
    uint8_t s[LOSSY_VOICES];
    uint32_t n = g->nheld < LOSSY_VOICES ? g->nheld : LOSSY_VOICES, i, j, o, k = 0;
    for (i = 0; i < n; i++)
        s[i] = g->held[i];
    if (p[GA_PAT] != 4u)                 /* low to high, unless it is as played */
        for (i = 1; i < n; i++)
            for (j = i; j && s[j - 1u] > s[j]; j--) {
                const uint8_t x = s[j];
                s[j] = s[j - 1u], s[j - 1u] = x;
            }
    for (o = 0; o <= p[GA_OCT]; o++)
        for (i = 0; i < n; i++)
            if (k < GEN_LIST && s[i] + 12u * o < 128u)
                out[k++] = (uint8_t)(s[i] + 12u * o);
    if (p[GA_PAT] == 1u)
        for (i = 0; i < k / 2u; i++) {
            const uint8_t x = out[i];
            out[i] = out[k - 1u - i], out[k - 1u - i] = x;
        }
    else if (p[GA_PAT] == 2u)            /* and back, without playing the ends twice */
        for (i = k; i > 2u && k < GEN_LIST; i--)
            out[k++] = out[i - 2u];
    return k;
}
int gen_euclid_hit(uint32_t i, uint32_t steps, uint32_t hits, uint32_t rot)
{
    if (!steps || !hits)
        return 0;
    return (i + steps - rot % steps) % steps * hits % steps < hits;
}
uint32_t gen_prog_len(const uint8_t *p) { return p[GC_PROG] == 7u ? 12u : 4u; }
void gen_chord_name(const uint8_t *p, uint32_t c, char out[8])
{
    const uint32_t g = p[GC_PROG] & 7u;
    uint32_t n = p[GC_KEY] + ROOT[g][c], i;
    while (n >= 12u)
        n -= 12u;
    for (i = 0; NOTE[n][i]; i++)
        out[i] = NOTE[n][i];
    if (MINOR[g][c])
        out[i++] = 'm';
    out[i] = 0;
}
uint32_t gen_chord_notes(const uint8_t *p, uint32_t c, uint8_t out[4])
{
    const uint32_t g = p[GC_PROG] & 7u, mi = MINOR[g][c], r = 48u + p[GC_KEY] + ROOT[g][c], third = mi ? 3u : 4u;
    out[0] = (uint8_t)r, out[1] = (uint8_t)(r + third), out[2] = (uint8_t)(r + 7u);
    switch (p[GC_VOICE]) {
    case 1: out[3] = (uint8_t)(r + (mi || g == 7u || ROOT[g][c] == 7u ? 10u : 11u)); return 4;     /* the blues' and the fifth's are flat */
    case 2: out[0] = (uint8_t)(r - 12u), out[1] = (uint8_t)(r + 7u), out[2] = (uint8_t)(r + 12u + third); return 3;
    case 3: out[1] = (uint8_t)(r + 7u), out[2] = (uint8_t)(r + 12u); return 3;
    default: return 3;
    }
}
int gen_rhythm_hit(const uint8_t *p, uint32_t eighth) { return RMASK[p[GC_RHY] < 6u ? p[GC_RHY] : 0u] >> (eighth & 7u) & 1u; }
int32_t gen_turing_note(const gen_t *g, const uint8_t *p, uint16_t reg)
{
    const uint32_t l = p[GT_LEN];
    uint32_t i, j = 0, v = 0, deg, oct = 0;
    for (i = 0; i < 8u; i++) {           /* eight bits of the loop, round it if it is shorter, so even two notes differ */
        v |= (uint32_t)(reg >> j & 1u) << i;
        if (++j >= l)
            j = 0;
    }
    for (deg = v * 5u * (p[GT_RANGE] + 1u) >> 8; deg >= 5u; deg -= 5u)
        oct += 12u;
    return (int32_t)(g->root + oct + PENT[deg]);
}

/* ---- the notes ---- */
static void end_note(gen_t *g, lossy_t *e, uint32_t i)
{
    lossy_note_off(e, g->on[i]);
    g->non--;
    g->on[i] = g->on[g->non], g->off_at[i] = g->off_at[g->non];
}
static void play(gen_t *g, lossy_t *e, int32_t note, uint32_t len)
{
    uint32_t i, old = 0;
    if (note < 0 || note > 127)
        return;
    for (i = 0; i < g->non; i++)
        if (g->on[i] == note) {          /* the same again: the one before ends first */
            end_note(g, e, i);
            break;
        }
    if (g->non >= LOSSY_VOICES) {        /* full: the one nearest its end goes */
        for (i = 1; i < g->non; i++)
            if ((int32_t)(g->off_at[i] - g->off_at[old]) < 0)
                old = i;
        end_note(g, e, old);
    }
    lossy_note_on(e, note, 100);
    g->on[g->non] = (uint8_t)note;
    g->off_at[g->non++] = g->clock + (len ? len : 1u);
    g->last = (uint8_t)note;
    g->notes++;
}
static uint32_t rnd(gen_t *g) { g->rng = g->rng * 1664525u + 1013904223u; return g->rng >> 8; }
static void step(gen_t *g, lossy_t *e, const uint8_t *p, uint32_t len)
{
    uint8_t s[GEN_LIST];
    uint32_t i, n;
    switch (p[GEN_MODE]) {
    case GEN_ARP:
        n = gen_arp_list(g, p, s);
        if (n)
            play(g, e, s[p[GA_PAT] == 3u ? rnd(g) % n : g->step % n], len * p[GA_GATE] >> 4);
        break;
    case GEN_CHORDS: {                   /* a step is an eighth, a chord a bar */
        const uint32_t bars = gen_prog_len(p);
        if (gen_rhythm_hit(p, g->step))
            for (i = 0, n = gen_chord_notes(p, (g->step >> 3) % bars, s); i < n; i++)
                play(g, e, s[i], len * RLEN[p[GC_RHY] < 6u ? p[GC_RHY] : 0u] * 7u >> 3);
        break;
    }
    case GEN_EUCLID:
        if (gen_euclid_hit(g->step % p[GE_STEPS], p[GE_STEPS], p[GE_HITS], p[GE_ROT]))
            for (i = 0; i < g->nheld; i++)
                play(g, e, g->held[i], len >> 1);
        break;
    default: {
        const uint32_t l = p[GT_LEN];
        uint32_t bit = g->reg >> (l - 1u) & 1u;
        bit ^= (rnd(g) & 15u) < p[GT_CHANGE];
        g->reg = (uint16_t)(g->reg << 1 | bit);
        play(g, e, gen_turing_note(g, p, g->reg), len >> 1);
        break;
    }
    }
}
static void hold(gen_t *g, lossy_t *e, const volatile uint8_t *want, uint32_t n)       /* these sound, and no others */
{
    uint32_t i, j;
    for (i = 0; i < g->non;) {
        for (j = 0; j < n && want[j] != g->on[i]; j++)
            ;
        if (j == n)
            end_note(g, e, i);
        else
            i++;
    }
    for (j = 0; j < n; j++) {
        for (i = 0; i < g->non && g->on[i] != want[j]; i++)
            ;
        if (i == g->non)
            play(g, e, want[j], 0);
    }
}
static void add(gen_t *g, uint32_t note, int first)
{
    uint32_t i;
    if (first)
        g->nheld = 0;
    g->root = (uint8_t)note;
    for (i = 0; i < g->nheld; i++)
        if (g->held[i] == note)
            return;
    if (g->nheld < LOSSY_VOICES) {
        g->held[g->nheld] = (uint8_t)note;       /* the note first, then the count that shows it */
        g->nheld++;
    }
}
void gen_note(gen_t *g, lossy_t *e, uint8_t *p, int32_t note, int32_t vel)
{
    const uint32_t w = (uint32_t)note >> 5 & 3u, bit = 1u << (note & 31);
    const int first = !(g->down[0] | g->down[1] | g->down[2] | g->down[3]);
    if (vel) {
        g->down[w] |= bit, g->sus[w] &= ~bit;
        add(g, (uint32_t)note & 127u, first);      /* kept after the keys are let go, until the next chord */
    } else
        g->down[w] &= ~bit;
    if (!g->run || g->want == 2u) {
        if (!vel && g->pedal) {
            g->sus[w] |= bit;
            return;
        }
        lossy_note_on(e, note, vel);
        return;
    }
    if (vel && p[GEN_MODE] == GEN_CHORDS) {
        while (note >= 12)
            note -= 12;
        p[GC_KEY] = (uint8_t)note, g->moved = 1;
    }
}
void gen_pedal(gen_t *g, lossy_t *e, int down)
{
    uint32_t i;
    g->pedal = (uint8_t)(down != 0);
    for (i = 0; !down && i < 128u; i++)
        if (g->sus[i >> 5] >> (i & 31u) & 1u)
            lossy_note_off(e, (int32_t)i);
    if (!down)
        g->sus[0] = g->sus[1] = g->sus[2] = g->sus[3] = 0;
}
void gen_forget(gen_t *g)
{
    uint32_t i;
    for (i = 0; i < 4u; i++)
        g->down[i] = g->sus[i] = 0;
    g->pedal = 0;
}

/* ---- a clock from outside ----
 * 24 ticks to a beat, and they come unevenly: a computer sends them when it gets round to it, and they are read once a
 * block. So the pattern is not stepped by them. It goes at the tempo they average to over a beat, and each tick only pulls
 * it an eighth of the way to where it should be: smooth from step to step, and never adrift. */
#define BEAT20 (1u << 20)
#define T24 24000000.0f
float gen_tempo(const gen_t *g, const lossy_t *e) { return g->follow && g->ext && g->beat > 0.0f ? 60.0f * e->sr / g->beat : 0.0f; }
void gen_clock(gen_t *g, const lossy_t *e, uint32_t st, uint32_t t24)
{
    uint32_t at, k;
    int32_t off;
    if (!g->follow)
        return;
    if (st == 0xFCu) {
        if (g->want == 1u)
            g->want = 0, g->resume = 1;
        return;
    }
    if (st == 0xFAu || st == 0xFBu) {
        if (st == 0xFAu)
            g->fresh = 1, g->wait = (int32_t)(e->sr * 0.15f), g->step = 0;
        if (!g->want && (g->resume || g->follow == 2u))
            g->want = 1;
        g->resume = 0;
        return;
    }
    if (st != 0xF8u)
        return;
    if (g->nt && t24 - g->t[(g->nt - 1u) % 25u] > (uint32_t)(T24 * 0.25f))
        g->nt = 0;                       /* (it had stopped: a new count) */
    g->t[g->nt % 25u] = t24;
    k = g->nt < 24u ? g->nt : 24u;
    if (k) {
        const float beat = (float)(t24 - g->t[(g->nt - k) % 25u]) * (24.0f / T24) / (float)k * e->sr;
        if (beat > e->sr * 0.18f && beat < e->sr * 3.1f)      /* 20 to 330 BPM */
            g->beat = beat;
    }
    g->nt++;
    if (g->nt >= 250u)
        g->nt -= 200u;                   /* (25 goes into 200: the ring stays as it is) */
    g->idle = 0;
    if (g->fresh) {
        g->fresh = 0, g->wait = 0, g->ticks = 0, g->pos = g->next = 0, g->len = 1u, g->step = 0, g->ext = 1;
        return;
    }
    g->ticks++;
    at = g->ticks / 24u * BEAT20 + g->ticks % 24u * BEAT20 / 24u;
    off = (int32_t)(at - g->pos);
    if (!g->ext || off > (int32_t)(BEAT20 / 4u) || off < -(int32_t)(BEAT20 / 4u))
        g->pos = at, g->len = 0;         /* (len 0: the next step is found again) */
    else
        g->pos += (uint32_t)(off / 8);
    g->ext = 1;
}

void gen_step(gen_t *g, lossy_t *e, const uint8_t *p, uint32_t frames)
{
    static const uint8_t AT[GEN_MODES] = {GA_RATE, 0, GE_RATE, GT_RATE, 0};
    const uint32_t want = g->want, mode = want == 2u ? GEN_HOLD : p[GEN_MODE] < GEN_MODES ? p[GEN_MODE] : 0u;
    uint32_t i, len;
    float beat;
    if (want && !g->run) {               /* what is held becomes its chord, and stops sounding by itself */
        for (i = 0; i < 128u; i++)
            if ((g->down[i >> 5] | g->sus[i >> 5]) >> (i & 31u) & 1u)
                lossy_note_off(e, (int32_t)i);
        g->sus[0] = g->sus[1] = g->sus[2] = g->sus[3] = 0;
        g->due = 0, g->step = 0, g->resume = 0;
        if (g->ext && !g->fresh) {       /* on the beat: this one if it has only just gone, else the next */
            g->next = g->pos & ~(BEAT20 - 1u);
            if (g->pos - g->next > BEAT20 / 12u)
                g->next += BEAT20;
            g->len = 1u;                 /* (found) */
        }
    }
    if (g->run && (want != g->run || mode != g->was))              /* another pattern, or none: nothing left over */
        while (g->non)
            end_note(g, e, 0);
    g->run = (uint8_t)want, g->was = (uint8_t)mode;
    if (g->ext) {
        const float b = g->beat > 0.0f ? g->beat : e->sr * 60.0f / (float)p[GEN_TEMPO];
        g->pos += (uint32_t)((float)frames * (float)BEAT20 / b + 0.5f);
        g->idle += (int32_t)frames;
        if (!g->follow || g->idle > (int32_t)(e->sr * 0.5f)) {               /* gone: on by itself, from here */
            g->ext = 0, g->nt = 0, g->beat = 0.0f;
            g->due = (int32_t)((float)(int32_t)(g->next - g->pos) * (1.0f / (float)BEAT20) * b * 256.0f);
            if (g->due < 0 || !g->len)
                g->due = 0;
        }
    }
    if (g->wait > 0)
        g->wait -= (int32_t)frames;
    else
        g->fresh = 0;                    /* (Start, and no clock after it) */
    if (!want)
        return;
    g->clock += frames;
    if (mode == GEN_HOLD) {
        hold(g, e, want == 2u ? SIX : g->held, want == 2u ? LOSSY_VOICES : g->nheld);
        return;
    }
    beat = (g->ext && g->beat > 0.0f ? g->beat : e->sr * 60.0f / (float)p[GEN_TEMPO]) * (mode == GEN_CHORDS ? 0.5f : BEATS[p[AT[mode]] < 6u ? p[AT[mode]] : 0u]);
    len = (uint32_t)beat;
    for (i = 0; i < g->non;)
        if ((int32_t)(g->off_at[i] - g->clock) <= 0)
            end_note(g, e, i);
        else
            i++;
    if (g->fresh)
        return;
    if (g->ext) {
        const uint32_t l = (uint32_t)((mode == GEN_CHORDS ? 0.5f : BEATS[p[AT[mode]] < 6u ? p[AT[mode]] : 0u]) * (float)BEAT20 + 0.5f);
        if (g->len != l) {               /* another rate, or a jump: the next place on this rate's grid */
            if (g->len != 1u) {
                g->next = g->pos & ~(BEAT20 - 1u);
                while ((int32_t)(g->next - g->pos) < -(int32_t)(BEAT20 / 48u))
                    g->next += l;
            }
            g->len = l;
        }
        if ((int32_t)(g->next - g->pos) <= 0) {
            step(g, e, p, len);
            g->step++;
            g->next += l;
        }
        return;
    }
    if (g->due <= 0) {
        step(g, e, p, len);
        g->step++;
        g->due += (int32_t)(beat * 256.0f);
    }
    g->due -= (int32_t)(frames << 8);
}
