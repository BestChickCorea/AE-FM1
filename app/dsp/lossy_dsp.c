/* SPDX-License-Identifier: MPL-2.0 */
/* Lossy: parameters, the parts and their faults, voices. The effects are in lossy_fx.c, the board in lossy_board.c.
 * Note queue, voice stealing and mono stack: after Subtract 101's sub_engine.c (MPL-2.0, same author).
 * Once a step (32 frames): notes, LFO, envelopes, drift, heat, supply, pitch, filter coefficients (lossy_control).
 * Once a sample: oscillators, stray signal, noise, ladder, VCA (lossy_voices, RAM code). */
#include "lossy_dsp.h"
#include "fastmath.h"

#if defined(__PI32V2__) || defined(__pi32v2__)
#define RAM_CODE __attribute__((section(".app_ram"), noinline))      /* fm1-base's PLAT_RAM_CODE */
#else
#define RAM_CODE __attribute__((noinline))
#endif
#define HOT static inline __attribute__((always_inline))

#define VOICE_GAIN 0.20f
#define IN_LEVEL 0.30f                  /* a full wave inside the ladder: where its stages just begin to bend */
#define K_MAX 4.4f                      /* feedback at full RESONANCE; it sings by itself from 4 */
#define PI_F 3.14159265f
#define NDR (LOSSY_VOICES * 2u + 1u)
#define ROOM (LOSSY_VOICES * 2u)

/* ------------------------------------------------------------ parameters --- */
#define N(k, l, w, lo, hi, d) {k, l, w, lo, hi, d, 0}
#define C(k, l, w, ch, n, d) {k, l, w, 0, (n) - 1, d, ch}
const lossy_param_t LOSSY_PARAM[LP_N] = {
    [LP_WAVE1] = N("osc.wave1", "WAVE 1", "Sine 0, triangle 42, saw 85, pulse 127, and every blend between.", 0, 127, LW_SAW),
    [LP_WAVE2] = N("osc.wave2", "WAVE 2", "Sine 0, triangle 42, saw 85, pulse 127, and every blend between.", 0, 127, LW_SAW),
    [LP_PW] = N("osc.pulse_width", "PULSE WIDTH", "0 is a square; up is thinner and more nasal.", 0, 127, 0),
    [LP_MIX] = N("osc.mix", "OSC MIX", "0 is all oscillator 1, 127 all oscillator 2.", 0, 127, 64),
    [LP_SEMI] = N("osc.semitone", "SEMITONES", "Oscillator 2's interval.", -24, 24, 0),
    [LP_DETUNE] = N("osc.detune", "DETUNE", "Oscillator 2 in cents: slow beating.", -50, 50, 6),
    [LP_SYNC] = C("osc.sync", "SYNC", "Oscillator 1 restarts oscillator 2.", "OFF|ON", 2, 0),
    [LP_SUB] = N("osc.sub", "SUB", "A square an octave down.", 0, 127, 0),
    [LP_NOISE] = N("osc.noise", "NOISE", "Hiss into the filter.", 0, 127, 0),
    [LP_OSC_LEVEL] = N("osc.level", "OSC LEVEL", "0 leaves the filter to sing alone; over 100 leans on it.", 0, 127, 100),
    [LP_CUTOFF] = N("filter.cutoff", "CUTOFF", "How bright.", 0, 127, 90),
    [LP_RES] = N("filter.resonance", "RESONANCE", "A peak at the cutoff; near the top it sings.", 0, 127, 20),
    [LP_ENV_AMT] = N("filter.env_amount", "ENV AMOUNT", "How far the filter envelope moves the cutoff.", -64, 64, 20),
    [LP_KEYTRACK] = N("filter.keytrack", "KEY TRACK", "Higher notes open the filter.", 0, 127, 64),
    [LP_DRIVE] = N("filter.drive", "DRIVE", "Pushes the filter until it growls.", 0, 127, 0),
    [LP_SLOPE] = C("filter.slope", "SLOPE", "24 cuts harder than 12.", "24 DB|12 DB", 2, 0),
    [LP_AMP_A] = N("amp_env.attack", "ATTACK", "", 0, 127, 8),
    [LP_AMP_D] = N("amp_env.decay", "DECAY", "", 0, 127, 60),
    [LP_AMP_S] = N("amp_env.sustain", "SUSTAIN", "", 0, 127, 100),
    [LP_AMP_R] = N("amp_env.release", "RELEASE", "", 0, 127, 45),
    [LP_FLT_A] = N("filter_env.attack", "ATTACK", "", 0, 127, 4),
    [LP_FLT_D] = N("filter_env.decay", "DECAY", "", 0, 127, 62),
    [LP_FLT_S] = N("filter_env.sustain", "SUSTAIN", "", 0, 127, 40),
    [LP_FLT_R] = N("filter_env.release", "RELEASE", "", 0, 127, 45),
    [LP_LFO_RATE] = N("lfo.rate", "LFO RATE", "", 0, 127, 70),
    [LP_LFO_DEPTH] = N("lfo.depth", "LFO DEPTH", "", 0, 127, 0),
    [LP_LFO_DEST] = C("lfo.destination", "LFO TO", "", "PITCH|CUTOFF|PULSE WIDTH|WAVES", 4, LD_PITCH),
    [LP_PLAY] = C("voice.play", "PLAY", "UNISON puts all six voices on one key.", "POLY|MONO|UNISON", 3, LM_POLY),
    [LP_GLIDE] = N("voice.glide", "GLIDE", "", 0, 127, 0),
    [LP_VEL] = N("voice.velocity", "VELOCITY", "How much harder is louder. TOUCH, on GLO's last page, takes over from it.", 0, 127, 0),
    [LP_CHORUS] = C("chorus.mode", "CHORUS", "An old delay chip, wobbling.", "OFF|I|II", 3, 0),
    [LP_DLY_TIME] = N("delay.time", "DELAY TIME", "40 to 500 ms.", 0, 127, 80),
    [LP_DLY_FB] = N("delay.feedback", "FEEDBACK", "Each repeat is darker and thicker.", 0, 127, 50),
    [LP_DLY_MIX] = N("delay.mix", "DELAY", "", 0, 127, 0),
    [LP_REV_SIZE] = N("reverb.size", "ROOM SIZE", "", 0, 127, 70),
    [LP_REV_MIX] = N("reverb.mix", "REVERB", "The one clean thing here.", 0, 127, 0),
    [LP_LEVEL] = N("patch.level", "LEVEL", "", 0, 127, 100),
    [LP_CONDITION] = N("macro.condition", "CONDITION", "Factory mint to thrift shop: every voice wanders its own way.", 0, 127, 40),
    [LP_RAIL] = N("macro.rail", "RAIL", "Firm to starved: the more you play, the more it all sags.", 0, 127, 0),
    [LP_BIAS] = N("macro.bias", "BIAS", "Clean to bruised: warm at first, then thick, then torn.", 0, 127, 20),
    [LP_PROXIMITY] = N("macro.proximity", "PROXIMITY", "Roomy to crowded: voices leak into the ones beside them.", 0, 127, 0),
    [LP_BOARD] = C("board.layout", "BOARD", "Where the parts sit.", "VOICE CARDS|ONE BIG BOARD|CRAMPED|HOT CORNER|CUSTOM",
                   LBD_N, LBD_BIG),
    [LP_RAIL_MODE] = C("rail.supply", "SUPPLY", "12 V clips sooner and sags more.", "15 V|12 V", 2, LR_15V),
    [LP_DRIFT_MODE] = C("drift.mode", "DRIFT", "WANDER roams; GLIDE goes from place to place.", "WANDER|GLIDE", 2, LDR_WANDER),
    [LP_HUM] = C("rail.hum", "HUM", "Mains ripple, when the supply sags or a filter sits near it.", "OFF|50 HZ|60 HZ", 3, 0),
    [LP_RES_COMP] = C("filter.res_comp", "BASS MAKE-UP", "Resonance thins the bass. Leave it, or make it up.",
                      "NONE|INTO FILTER|INTO VCA", 3, LC_FILTER),
    [LP_WAVE_LEVELS] = C("osc.levels", "WAVE LEVELS", "HOT: as an old chip gives them, the pulse loudest.", "EVEN|HOT", 2, 0),
    [LP_VOICE_ORDER] = C("voice.order", "VOICE ORDER", "Which voice the next note takes.", "NEIGHBORS|SPREAD|FIRST FREE",
                         3, LO_NEIGHBORS),
    [LP_CHIP_HEAT] = C("drift.chip_heat", "CHIP HEAT", "The real chip: out of tune cold, in tune once warm. Needs CONDITION.",
                       "OFF|ON", 2, 0),
    [LP_START] = C("osc.start", "OSC START", "FREE: each note begins a little differently. TOGETHER: the same hard start every time.",
                   "FREE|TOGETHER", 2, 0),
};
#undef N
#undef C

/* ---------------------------------------------------------------- helpers --- */
static uint32_t rnd32(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *s = x;
}
static float rnd1(uint32_t *s) { return (float)(int32_t)rnd32(s) * (1.0f / 2147483648.0f); }
static float rnd3(uint32_t *s) { float a = rnd1(s), b = rnd1(s); return (a + b + rnd1(s)) * (1.0f / 3.0f); }   /* mostly small */
static float env_s(int32_t v) { float x = (float)v * (1.0f / 127.0f); return 0.001f + 5.999f * x * x * x; }
static float unit(const lossy_t *e, uint32_t id) { return (float)e->p[id] * (1.0f / 127.0f); }
/* a knob moves in steps of 1 in 127; what it moves slides after it in about 10 ms, so a turn is heard as a turn */
static const uint8_t SLIDE[] = {LP_CUTOFF, LP_RES, LP_ENV_AMT, LP_KEYTRACK, LP_DRIVE, LP_MIX, LP_PW, LP_OSC_LEVEL, LP_SUB, LP_NOISE,
                                LP_LFO_DEPTH, LP_CONDITION, LP_RAIL, LP_BIAS, LP_PROXIMITY, LP_LEVEL};
static float slid(const lossy_t *e, uint32_t id) { return e->sm[id]; }
static void slide(lossy_t *e, int now)
{
    uint32_t i;
    for (i = 0; i < sizeof SLIDE; i++) {
        const uint32_t id = SLIDE[i];
        const float to = (float)e->p[id] * (1.0f / 127.0f), gap = to - e->sm[id];
        if (gap != 0.0f)                 /* nothing sounding: there already (LEVEL has the echoes to think of) */
            e->sm[id] = (now && id != LP_LEVEL) || (gap < 2e-4f && gap > -2e-4f) ? to : e->sm[id] + gap * 0.07f;
    }
}

HOT float bend(float t)                  /* tanh's Pade form, held at 3: smooth, one divide */
{
    float q;
    t = t > 3.0f ? 3.0f : t < -3.0f ? -3.0f : t;
    q = t * t;
    return t * (27.0f + q) / (27.0f + 9.0f * q);
}
static float bend_slope(float t)
{
    float q = t * t, d = 27.0f + 9.0f * q;
    return ((27.0f + 3.0f * q) * d - (27.0f + q) * 18.0f * q) / (d * d);
}

/* --------------------------------------------------------------- the parts --- */
static void centre(lossy_t *e, uint32_t off)          /* one fault's mean over the voices to 0: the synth stays in tune */
{
    float m = 0.0f;
    uint32_t v;
    for (v = 0; v < LOSSY_VOICES; v++)
        m += *(float *)(void *)((uint8_t *)&e->tol[v] + off);
    m *= 1.0f / (float)LOSSY_VOICES;
    for (v = 0; v < LOSSY_VOICES; v++)
        *(float *)(void *)((uint8_t *)&e->tol[v] + off) -= m;
}

static void make_parts(lossy_t *e, uint32_t seed)
{
    uint32_t s = seed * 0x9E3779B1u ^ 0x5A17C0DEu, v, i;
    int32_t sum = 0;
    s = s ? s : 1u;
    for (i = 0; i < 8u; i++)
        rnd32(&s);
    e->seed = seed;
    for (v = 0; v < LOSSY_VOICES; v++) {
        float *f = (float *)(void *)&e->tol[v];
        for (i = 0; i < sizeof(lossy_tol_t) / sizeof(float); i++)
            f[i] = rnd3(&s);
    }
    centre(e, (uint32_t)((uint8_t *)&e->tol[0].pitch - (uint8_t *)&e->tol[0]));
    centre(e, (uint32_t)((uint8_t *)&e->tol[0].pitch2 - (uint8_t *)&e->tol[0]));
    centre(e, (uint32_t)((uint8_t *)&e->tol[0].scale - (uint8_t *)&e->tol[0]));
    centre(e, (uint32_t)((uint8_t *)&e->tol[0].cut - (uint8_t *)&e->tol[0]));
    for (i = 0; i < 128u; i++) {
        e->key_tol[i] = (int8_t)(rnd3(&s) * 127.0f);
        sum += e->key_tol[i];
    }
    for (i = 0; i < 128u; i++)
        e->key_tol[i] = (int8_t)(e->key_tol[i] - sum / 128);
}

/* ------------------------------------------------------------------- setup --- */
void lossy_init(lossy_t *e, lossy_fxmem_t *mem, float sr, uint32_t unit_seed)
{
    uint8_t *b = (uint8_t *)e;
    uint32_t i;
    for (i = 0; i < sizeof *e; i++)
        b[i] = 0;
    e->sr = sr;
    e->step_s = (float)LOSSY_STEP / sr;
    for (i = 0; i < LP_N; i++)
        e->p[i] = LOSSY_PARAM[i].def;
    e->rng = 0x12345678u;
    make_parts(e, unit_seed);
    for (i = 0; i < LOSSY_VOICES; i++) {
        lossy_voice_t *v = &e->v[i];
        v->note = -1;
        v->rng = 0x9E3779B9u * (i + 1u);
        v->ph1 = 0.5f + 0.5f * rnd1(&e->rng);     /* oscillators that have always been running */
        v->ph2 = 0.5f + 0.5f * rnd1(&e->rng);
        v->phs = 0.5f + 0.5f * rnd1(&e->rng);
        v->pitch = v->target = 60.0f;
        v->inc1 = v->inc2 = 261.6f / sr;
    }
    for (i = 0; i < NDR; i++)
        e->dr[i] = e->dr_now[i] = e->dr_to[i] = rnd1(&e->rng);
    e->last_pitch = 60.0f;
    e->morph[0] = e->morph[1] = (float)LW_SAW;
    lossy_mesh(&e->mesh[0], &LOSSY_BOARD[e->p[LP_BOARD]]);
    e->mesh[1] = e->mesh[0];
    lossy_fx_init(&e->fx, mem, sr);
}

/* --------------------------------------------------------------- main loop --- */
void lossy_set_board(lossy_t *e, const lossy_board_t *b)
{
    uint8_t to = e->mesh_at ^ 1u;        /* the one the render is not using: it looks at mesh_at once a step */
    lossy_mesh(&e->mesh[to], b);
    e->mesh_at = to;
}
void lossy_set_param(lossy_t *e, uint32_t id, int32_t v)
{
    const lossy_param_t *d;
    if (id >= LP_N)
        return;
    d = &LOSSY_PARAM[id];
    v = v < d->lo ? d->lo : v > d->hi ? d->hi : v;
    e->p[id] = (int16_t)v;
    if (id == LP_BOARD && v < (int32_t)LOSSY_BOARDS)
        lossy_set_board(e, &LOSSY_BOARD[v]);
}
void lossy_post_note(lossy_t *e, int32_t note, int32_t vel)
{
    uint32_t w = e->q_w;
    if (w - e->q_r >= LOSSY_QLEN)
        return;
    e->q_note[w % LOSSY_QLEN] = (uint8_t)(note & 0x7F);
    e->q_vel[w % LOSSY_QLEN] = (uint8_t)(vel & 0x7F);
    e->q_w = w + 1u;
}
void lossy_reseed(lossy_t *e, uint32_t unit_seed) { e->new_seed = unit_seed; e->reseed = 1; }
void lossy_tune(lossy_t *e) { e->tune_now = 1; }
void lossy_chip_heat(lossy_t *e, float degrees) { e->chip = fm_clampf(degrees, -20.0f, 20.0f), e->chip_told |= 1u; }

uint32_t lossy_active(const lossy_t *e)
{
    uint32_t i, n = 0;
    for (i = 0; i < LOSSY_VOICES; i++)
        n += e->v[i].as != LE_IDLE || e->v[i].again > 0.0f;
    return n;
}
int lossy_quiet(const lossy_t *e) { return !lossy_active(e) && e->floor <= 0.0f && e->level < 3e-5f; }

/* ------------------------------------------------------------------- notes --- */
static void env_coefs(lossy_env_t *c, float step_s, float k, int32_t a, int32_t d, int32_t s, int32_t r)
{
    /* the attack aims at 1.2 and stops at 1: tau = A / ln 6. The release aims at -0.01, so it ends */
    c->att = 1.0f - fm_expf(-step_s * 1.7917595f / (env_s(a) * k));
    c->dec = 1.0f - fm_expf(-step_s * 4.6051702f / (env_s(d) * k));
    c->rel = 1.0f - fm_expf(-step_s * 4.6151205f / (env_s(r) * k));
    c->sus = (float)s * (1.0f / 127.0f);
    c->att4 = 1.0f - fm_sqrtf(fm_sqrtf(1.0f - c->att));
    c->dec4 = 1.0f - fm_sqrtf(fm_sqrtf(1.0f - c->dec));
}
static void voice_envs(lossy_t *e, uint32_t i, float cond)
{
    lossy_voice_t *v = &e->v[i];
    float warm = 0.04f * e->dr_now[i * 2u];
    env_coefs(&v->ae, e->step_s, 1.0f + cond * (0.24f * e->tol[i].env + warm), e->p[LP_AMP_A], e->p[LP_AMP_D],
              e->p[LP_AMP_S], e->p[LP_AMP_R]);
    env_coefs(&v->fe, e->step_s, 1.0f + cond * (0.24f * e->tol[i].envf + warm), e->p[LP_FLT_A], e->p[LP_FLT_D],
              e->p[LP_FLT_S], e->p[LP_FLT_R]);
}
static float env_step(float lv, uint8_t *st, const lossy_env_t *c, int quarter)
{
    switch (*st) {
    case LE_ATTACK:
        lv += (1.2f - lv) * (quarter ? c->att4 : c->att);
        if (lv >= 1.0f)
            lv = 1.0f, *st = LE_DECAY;
        return lv;
    case LE_DECAY: return lv + (c->sus - lv) * (quarter ? c->dec4 : c->dec);
    case LE_RELEASE:
        lv += (-0.01f - lv) * c->rel;
        if (lv <= 0.0f)
            lv = 0.0f, *st = LE_IDLE;
        return lv;
    default: return 0.0f;
    }
}

static float square(float x) { return x * x; }
/* how hard a note was hit, when e->touch: 100 is the sound as made (and what a pattern plays). Below it 22 dB and 1.7 octaves
 * of brightness to the softest, above it 2 dB and 0.6: there is little room over a sound that already leans on its supply */
static void struck(lossy_voice_t *v, int32_t vel)
{
    const float x = (float)(vel - 100) * (1.0f / 127.0f);
    v->vel = !vel || vel == 100 ? 1.0f : fm_exp2f(x * (x < 0.0f ? 22.0f / 0.78f : 10.0f) * (1.0f / 6.02f));
    v->bright = x * (x < 0.0f ? 1.7f / 0.78f : 3.0f);
}
static void voice_start(lossy_t *e, uint32_t i, int32_t note, int32_t vel, int glide)
{
    lossy_voice_t *v = &e->v[i];
    float va = unit(e, LP_VEL);
    v->note = (int8_t)note;
    v->gate = 1;
    v->age = e->clock;
    v->vel = 1.0f - va + va * (float)vel * (1.0f / 127.0f), v->bright = 0.0f;
    if (e->touch)
        struck(v, vel);
    v->target = (float)note;
    v->pitch = glide && e->p[LP_GLIDE] ? e->last_pitch : (float)note;
    if (e->p[LP_START] && v->as == LE_IDLE && v->again <= 0.0f)
        v->ph1 = v->ph2 = v->phs = 0.0f;         /* (silent just now: no click) */
    v->as = v->fs = LE_ATTACK;           /* from where they are: what is left of the last note carries over */
    v->fresh = 14;                       /* 10 ms of finer steps: a circuit has none at all */
    voice_envs(e, i, square(unit(e, LP_CONDITION)));
}
static void voice_let_go(lossy_voice_t *v)
{
    v->fresh = 0;
    v->gate = 0;
    v->as = v->as ? LE_RELEASE : LE_IDLE;
    v->fs = v->fs ? LE_RELEASE : LE_IDLE;
}
static uint32_t voice_pick(lossy_t *e, int32_t note)
{
    static const uint8_t ORDER[3][LOSSY_VOICES] = {{0, 1, 2, 3, 4, 5}, {0, 3, 1, 5, 2, 4}, {0, 1, 2, 3, 4, 5}};
    const uint8_t *o = ORDER[e->p[LP_VOICE_ORDER]];
    uint32_t i, best = LOSSY_VOICES, from = e->p[LP_VOICE_ORDER] == LO_FIRST_FREE ? 0u : e->next;
    for (i = 0; i < LOSSY_VOICES; i++)           /* the same key again while it is down: its own voice */
        if (e->v[i].gate && e->v[i].note == note)
            return i;
    for (i = 0; i < LOSSY_VOICES; i++) {
        uint32_t k = from + i >= LOSSY_VOICES ? from + i - LOSSY_VOICES : from + i;
        if (e->v[o[k]].as == LE_IDLE) {
            e->next = k + 1u >= LOSSY_VOICES ? 0u : k + 1u;
            return o[k];
        }
    }
    for (i = 0; i < LOSSY_VOICES; i++)           /* none free: the oldest let go, else the oldest */
        if (!e->v[i].gate && (best == LOSSY_VOICES || e->clock - e->v[i].age > e->clock - e->v[best].age))
            best = i;
    for (i = 0; best == LOSSY_VOICES && i < LOSSY_VOICES; i++) {
        uint32_t k, old = 0;
        for (k = 1; k < LOSSY_VOICES; k++)
            if (e->clock - e->v[k].age > e->clock - e->v[old].age)
                old = k;
        best = old;
    }
    return best;
}
static void stack_remove(lossy_t *e, int32_t note)
{
    uint32_t i, j = 0;
    for (i = 0; i < e->nstack; i++)
        if (e->stack[i] != note)
            e->stack[j++] = e->stack[i];
    e->nstack = j;
}
void lossy_note_on(lossy_t *e, int32_t note, int32_t vel)
{
    uint32_t i, n = e->p[LP_PLAY] == LM_UNISON ? LOSSY_VOICES : 1u;
    if (vel <= 0) {
        lossy_note_off(e, note);
        return;
    }
    /* the keys down, whichever way it plays: POLY, MONO and UNISON may change under a held key */
    stack_remove(e, note);
    if (e->nstack >= sizeof e->stack)
        stack_remove(e, e->stack[0]);
    e->stack[e->nstack++] = (int8_t)note;
    if (e->p[LP_PLAY] == LM_POLY) {
        voice_start(e, voice_pick(e, note), note, vel, 1);
        e->last_pitch = (float)note;
        return;
    }
    for (i = 0; i < LOSSY_VOICES; i++)
        if (i < n)
            voice_start(e, i, note, vel, e->nstack > 1u);
        else if (e->v[i].gate)
            voice_let_go(&e->v[i]);              /* (left over from a chord) */
    e->last_pitch = (float)note;
}
void lossy_note_off(lossy_t *e, int32_t note)
{
    uint32_t i;
    stack_remove(e, note);
    if (e->p[LP_PLAY] != LM_POLY) {
        int32_t back;
        if (e->nstack) {
            back = e->stack[e->nstack - 1u];
            for (i = 0; i < LOSSY_VOICES; i++)
                if (e->v[i].gate && e->v[i].note != back) {
                    e->v[i].note = (int8_t)back;
                    e->v[i].target = (float)back;
                    if (!e->p[LP_GLIDE])
                        e->v[i].pitch = (float)back;
                }
            e->last_pitch = (float)back;
            return;
        }
    }
    for (i = 0; i < LOSSY_VOICES; i++)
        if (e->v[i].gate && (e->v[i].note == note || !e->nstack))       /* (no key down: nothing may be held) */
            voice_let_go(&e->v[i]);
}
void lossy_all_off(lossy_t *e)
{
    uint32_t i;
    for (i = 0; i < LOSSY_VOICES; i++)
        voice_let_go(&e->v[i]);
    e->nstack = 0;
}

/* ------------------------------------------------------------- slow things --- */
static void drift_step(lossy_t *e)       /* ten times a second */
{
    const float tau = 20.0f, a = fm_expf(-0.1f / tau), s = 1.7320508f * fm_sqrtf(1.0f - a * a);
    uint32_t i;
    for (i = 0; i < NDR; i++) {
        if (e->p[LP_DRIFT_MODE] == LDR_WANDER)
            e->dr[i] = a * e->dr[i] + s * rnd1(&e->rng);       /* its size 1 whatever tau is */
        else {
            e->dr_left[i] -= 0.1f;
            if (e->dr_left[i] <= 0.0f) {
                e->dr_left[i] = 6.0f + 4.0f * rnd1(&e->rng);   /* 2 to 10 s */
                e->dr_to[i] = 2.0f * rnd1(&e->rng);
            }
            e->dr[i] += (e->dr_to[i] - e->dr[i]) * 0.05f;
        }
        e->dr[i] = fm_clampf(e->dr[i], -2.7f, 2.7f);
    }
    if (e->tuned > 0.0f)
        e->tuned = fm_maxf(0.0f, e->tuned - 0.1f / 240.0f);    /* four minutes back to its old self */
}

static float turns(float x) { return x - fm_floorf(x); }

/* singing by itself, the ladder is a little flat down low and sharp up high, its first stages bent by its own tone:
 * measured (tests/engine) and taken back here, as a factor on g */
static float sing_trim(float k, float g) { return k > 4.0f ? 1.0f + 0.00144f * (k - 4.0f) * (28.0f - 45.0f * g / (0.15f + g)) : 1.0f; }

/* ----------------------------------------------------------------- control --- */
static void take_notes(lossy_t *e)
{
    while (e->q_r != e->q_w) {
        uint32_t r = e->q_r % LOSSY_QLEN;
        lossy_note_on(e, e->q_note[r], e->q_vel[r]);
        e->q_r++;
    }
    if (e->shed) {                       /* overload: the oldest voice goes; the effects stay */
        uint32_t i, old = LOSSY_VOICES;
        e->shed = 0;
        for (i = 0; i < LOSSY_VOICES; i++)
            if (e->v[i].as != LE_IDLE && (old == LOSSY_VOICES || e->clock - e->v[i].age > e->clock - e->v[old].age))
                old = i;
        if (old < LOSSY_VOICES) {
            e->v[old].gate = 0;
            e->v[old].as = e->v[old].fs = LE_IDLE;
            e->v[old].aenv = 0.0f;
        }
    }
}

void lossy_control(lossy_t *e)
{
    static const float LEVELS[2][4] = {{1.0f, 1.0f, 1.0f, 0.85f}, {0.5f, 0.5f, 1.0f, 1.37f}};      /* sine, triangle, saw, pulse */
    static const float PLACE[4] = {(float)LW_SINE, (float)LW_TRI, (float)LW_SAW, (float)LW_PULSE};
    float wave[2];
    const lossy_mesh_t *m = &e->mesh[e->mesh_at];
    float cond, prox, rail, bias, lfo, depth, own, base_oct, env_oct, kt, res, drive, comp, glide, pw, mix, hum = 0.0f, play_by, wheel_cut;
    float volts, osc, chip, warm_mean = 0.0f, load = 0.0f, edge, head, uni = e->p[LP_PLAY] == LM_UNISON ? 1.0f : 0.0f;
    uint32_t i, u;

    if (e->reseed) {
        e->reseed = 0;
        make_parts(e, e->new_seed);
    }
    if (e->tune_now) {
        e->tune_now = 0;
        e->tuned = 1.0f;
        e->chip_ref = e->chip_now;
    }
    take_notes(e);
    slide(e, !lossy_active(e) || !e->clock);
    if (!e->clock)
        e->lev = e->sm[LP_LEVEL] = unit(e, LP_LEVEL);
    e->clock++;
    e->edge_w ^= 1u;
    e->slow_t += e->step_s;
    if (e->slow_t >= 0.1f) {
        e->slow_t -= 0.1f;
        drift_step(e);
    }
    /* the macros */
    cond = square(slid(e, LP_CONDITION));
    prox = square(slid(e, LP_PROXIMITY));
    rail = slid(e, LP_RAIL);
    bias = slid(e, LP_BIAS);
    own = 1.0f - e->tuned;                                     /* how much of its own tuning it has back */
    e->env_at = e->env_at + 1u >= LOSSY_VOICES ? 0u : e->env_at + 1u;   /* (not a %: by 6 that is a 64-bit product, which an
                                                                * FM-1 can get wrong: felucca-bsp docs/CPU.md) */
    voice_envs(e, e->env_at, cond);                            /* a voice a step: the exponentials are dear */

    /* supply: what the last step drew. Down in 5 ms, back in 15 .. 80 */
    for (i = 0; i < LOSSY_VOICES; i++)
        load += e->v[i].again;
    load = load * (1.0f / (4.0f * VOICE_GAIN)) * (1.0f + 0.5f * slid(e, LP_DRIVE));
    volts = e->p[LP_RAIL_MODE] == LR_12V ? 1.25f : 1.0f;
    {
        float to = fm_minf(rail * load * volts, 1.25f), k = to > e->sag ? 0.005f : 0.015f + 0.065f * rail;
        e->sag += (to - e->sag) * fm_minf(1.0f, e->step_s / k);
    }
    if (e->p[LP_HUM]) {                                        /* ripple: twice the mains */
        e->hum_ph = turns(e->hum_ph + (e->p[LP_HUM] == 1 ? 100.0f : 120.0f) * e->step_s);
        hum = 1.0f - 2.0f * e->hum_ph;
    }

    /* heat: each VCA warms with what it passes, over seconds, and warms what is near */
    for (i = 0; i < LOSSY_VOICES; i++)
        e->heat[i] += (e->v[i].again * (1.0f / VOICE_GAIN) - e->heat[i]) * (e->step_s / 6.0f);
    e->psu_warm += (fm_minf(load, 1.5f) - e->psu_warm) * (e->step_s / 20.0f);
    for (i = 0; i < LOSSY_VOICES; i++) {
        float t = 0.6f * m->psu_heat[i] * e->psu_warm;
        for (u = 0; u < LOSSY_VOICES; u++)
            t += m->heat[i][u] * e->heat[u];
        e->warm[i] = t;
        warm_mean += t * (1.0f / (float)LOSSY_VOICES);
    }
    /* the FM-1's own heat, if it is let in: a reading is coarse, so it is taken slowly. In tens of degrees since TUNE */
    if (e->chip_told == 1u)              /* the first since it was switched on: at once, no slide */
        e->chip_told = 3u, e->chip_now = e->chip;
    e->chip_now += (e->chip - e->chip_now) * (e->step_s / 5.0f);
    /* (with CONDITION itself, not its square: at the middle of the knob it is to be heard too) */
    chip = e->p[LP_CHIP_HEAT] ? slid(e, LP_CONDITION) * 0.1f * (e->chip_now - e->chip_ref) : 0.0f;
    for (i = 0; i < NDR; i++)
        e->dr_now[i] += (e->dr[i] - e->dr_now[i]) * (e->step_s / 0.3f);

    /* shared by the voices */
    e->lfo_ph = turns(e->lfo_ph + 0.1f * fm_exp2f((float)e->p[LP_LFO_RATE] * (7.6438562f / 127.0f)) * e->step_s);
    lfo = 1.0f - 4.0f * fm_fabsf(turns(e->lfo_ph + 0.25f) - 0.5f);
    e->bend_now += (e->bend * e->bend_range - e->bend_now) * 0.25f;          /* 3 ms: a wheel's steps are not heard */
    e->wheel_now += (e->wheel - e->wheel_now) * 0.05f;
    depth = (e->wheel_to == 2u ? fm_minf(1.0f, slid(e, LP_LFO_DEPTH) + e->wheel_now) : slid(e, LP_LFO_DEPTH)) * lfo;
    wheel_cut = e->wheel_to == 1u ? 3.0f * e->wheel_now : 0.0f;              /* octaves */
    play_by = e->bend_now;
    if (e->wheel_to == 0u) {                                                 /* half a semitone each way, 5.5 times a second */
        e->vib_ph = turns(e->vib_ph + 5.5f * e->step_s);
        play_by += 0.5f * e->wheel_now * (1.0f - 4.0f * fm_fabsf(turns(e->vib_ph + 0.25f) - 0.5f));
    }
    glide = unit(e, LP_GLIDE);
    glide = e->p[LP_GLIDE] ? 1.0f - fm_expf(-e->step_s * 4.6f / (0.002f + 0.5f * glide * glide * glide)) : 1.0f;
    base_oct = 4.3219281f + slid(e, LP_CUTOFF) * 9.9657842f + (e->p[LP_LFO_DEST] == LD_CUTOFF ? depth * 3.0f : 0.0f);
    env_oct = slid(e, LP_ENV_AMT) * (6.0f * 127.0f / 64.0f);
    kt = slid(e, LP_KEYTRACK);
    res = slid(e, LP_RES) * K_MAX;
    if (e->ease || e->ease_now > 0.0f) {         /* over a tenth of a second, either way */
        e->ease_now = e->ease ? fm_minf(1.0f, e->ease_now + e->step_s * 10.0f) : fm_maxf(0.0f, e->ease_now - e->step_s * 10.0f);
        res = fm_minf(res, K_MAX * (1.0f - 0.2f * e->ease_now));
    }
    drive = fm_exp2f(slid(e, LP_DRIVE) * 4.0f);                /* to 24 dB */
    comp = e->p[LP_RES_COMP] == LC_NONE ? 0.0f : 0.45f;
    pw = 0.5f + 0.45f * slid(e, LP_PW) + (e->p[LP_LFO_DEST] == LD_PW ? depth * 0.4f : 0.0f);
    mix = slid(e, LP_MIX);
    osc = slid(e, LP_OSC_LEVEL) * 1.27f;
    for (i = 0; i < 2u; i++) {                                 /* the waves' places, in 10 ms; on a named one, exactly that wave */
        const float *lv = LEVELS[e->p[LP_WAVE_LEVELS] != 0];
        const float to = fm_clampf((float)e->p[LP_WAVE1 + i] + (e->p[LP_LFO_DEST] == LD_MORPH ? depth * 42.0f : 0.0f), 0.0f, 127.0f);
        const float gap = to - e->morph[i];
        e->morph[i] = gap < 0.05f && gap > -0.05f ? to : e->morph[i] + gap * 0.07f;
        u = e->morph[i] >= PLACE[2] ? 2u : e->morph[i] >= PLACE[1] ? 1u : 0u;
        e->part[i] = (uint8_t)u;
        e->blend[i] = (e->morph[i] - PLACE[u]) * (u == 1u ? 1.0f / 43.0f : 1.0f / 42.0f);
        wave[i] = lv[u] + (lv[u + 1u] - lv[u]) * e->blend[i];
    }
    edge = 2.0f * bias;
    head = (0.9f - 0.55f * bias) / (volts == 1.0f ? 1.0f : 1.25f);

    for (i = 0; i < LOSSY_VOICES; i++) {
        lossy_voice_t *v = &e->v[i];
        const lossy_tol_t *t = &e->tol[i];
        float room, d1, d2, sag, cents, f1, f2, r, cut, k, cb, b, wide, warm, aenv[4], fenv[4];
        v->live = v->as != LE_IDLE || v->again > 0.0f;
        if (!v->live) {                  /* silent, but its oscillators run on, as they do in a circuit */
            v->ph1 = turns(v->ph1 + v->inc1 * (float)LOSSY_STEP);
            v->ph2 = turns(v->ph2 + v->inc2 * (float)LOSSY_STEP);
            v->phs = turns(v->phs + 0.5f * v->inc1 * (float)LOSSY_STEP);
            v->amp = 0.0f;
            continue;
        }
        v->pitch += (v->target - v->pitch) * glide;
        v->parts = v->fresh ? 4u : 1u;
        v->fresh -= v->fresh ? 1u : 0u;
        for (u = 0; u < v->parts; u++) {
            aenv[u] = v->aenv = env_step(v->aenv, &v->as, &v->ae, v->parts == 4u);
            fenv[u] = v->fenv = env_step(v->fenv, &v->fs, &v->fe, v->parts == 4u);
        }
        /* what is wrong with this voice just now, in cents */
        room = 0.714f * e->dr_now[ROOM];
        d1 = fm_clampf(3.0f * (room + 0.7f * e->dr_now[i * 2u]), -8.0f, 8.0f);
        d2 = fm_clampf(3.0f * (room + 0.42f * e->dr_now[i * 2u] + 0.56f * e->dr_now[i * 2u + 1u]), -8.0f, 8.0f);
        warm = prox * (e->warm[i] - 0.15f * warm_mean) * (1.0f + t->tempco);
        sag = e->sag * (1.0f + 0.8f * prox * m->rail[i]);
        if (hum != 0.0f)
            sag += hum * (0.25f * e->sag + 0.3f * prox * m->hum[i]);
        cents = cond * own * (14.0f * t->pitch + (3.0f / 127.0f) * (float)e->key_tol[v->note & 0x7F]
                              + 6.0f * t->scale * (v->pitch - 60.0f) * (1.0f / 12.0f)) - 8.0f * sag - 25.0f * warm
                - 17.0f * chip * (1.0f + 2.0f * t->tempco);      /* each voice by its own amount: a chord spreads as it warms */
        f1 = v->pitch - 69.0f + e->tune + play_by + (cents + cond * own * d1) * 0.01f + (e->p[LP_LFO_DEST] == LD_PITCH ? depth * 2.0f : 0.0f);
        f2 = f1 + (float)e->p[LP_SEMI] + 0.01f * ((float)e->p[LP_DETUNE] + cond * own * (9.0f * t->pitch2 + d2 - d1));
        if (uni > 0.0f) {                                      /* six on one key: a little apart even when mint */
            f1 += ((float)i - 2.5f) * 0.02f;
            f2 += ((float)i - 2.5f) * 0.02f;
        }
        f1 = 440.0f * fm_exp2f(f1 * (1.0f / 12.0f));
        f2 = 440.0f * fm_exp2f(f2 * (1.0f / 12.0f));
        f1 *= 1.0f - cond * own * 1.5e-6f * t->trim * f1;              /* the high end trimmed not quite right */
        f2 *= 1.0f - cond * own * 1.5e-6f * t->trim * f2;
        /* oscillators in step pull at each other: this voice's two, and the ones near it an octave or none away */
        if (prox > 0.0f) {
            float near_f = 0.0f;
            if (e->p[LP_SEMI] == 0) {
                float s = fm_sin_turns(v->ph1 - v->ph2) * prox * 0.4f;
                f1 -= s;
                f2 += s;
            }
            for (u = 0; u < LOSSY_VOICES; u++) {
                const lossy_voice_t *o = &e->v[u];
                float gap = o->pitch - v->pitch;
                if (u == i || !o->live || m->pull[i][u] < 0.02f)
                    continue;
                if (gap > -0.3f && gap < 0.3f)
                    near_f += m->pull[i][u] * fm_sin_turns(o->ph1 - v->ph1);
                else if (gap > 11.7f && gap < 12.3f)
                    near_f += m->pull[i][u] * fm_sin_turns(o->ph1 - turns(2.0f * v->ph1));
                else if (gap < -11.7f && gap > -12.3f)
                    near_f += m->pull[i][u] * fm_sin_turns(turns(2.0f * o->ph1) - v->ph1);
            }
            f1 += prox * near_f;
        }
        v->inc1 = fm_minf(f1 / e->sr, 0.45f);
        v->inc2 = fm_minf(f2 / e->sr, 0.45f);
        /* a saw takes time to fall back: a step's width as fitted to a Minimoog Voyager's (build doc, source 2) */
        v->w1 = fm_minf(fm_maxf(v->inc1, edge * (0.0076f + 0.0000215f * f1)), 0.45f);
        v->w2 = fm_minf(fm_maxf(v->inc2, edge * (0.0076f + 0.0000215f * f2)), 0.45f);
        v->rw1 = 1.0f / v->w1;
        v->rw2 = 1.0f / v->w2;
        v->wsub = fm_maxf(0.5f * v->inc1, 0.5f * v->w1);
        v->rwsub = 1.0f / v->wsub;
        v->pw1 = fm_clampf(pw + cond * 0.06f * t->pw, 0.04f, 0.96f);
        v->m1 = osc * (1.0f - mix) * wave[0];
        v->m2 = osc * mix * wave[1];
        v->msub = osc * 0.8f * slid(e, LP_SUB);
        v->mnoise = (slid(e, LP_NOISE) + 0.002f * cond + 2e-6f) * (1.0f / 2147483648.0f);
        /* filter */
        k = res * (1.0f + cond * 0.18f * t->res);
        cb = 1.0f + comp * k;
        cut = base_oct + kt * (1.0f + cond * 0.06f * t->track) * (v->pitch - 60.0f) * (1.0f / 12.0f)
              + cond * (0.17f * t->cut + 0.02f * e->dr_now[i * 2u + 1u]) - 0.05f * sag - 0.08f * warm - 0.09f * chip + v->bright + wheel_cut;
        for (u = 0; u < v->parts; u++) {
            const float g = fm_tanf(PI_F * fm_clampf(fm_exp2f(cut + env_oct * fenv[u]), 16.0f, 0.42f * e->sr) / e->sr);
            v->gs[u] = g * sing_trim(k, g);
        }
        v->k = k;
        v->in_gain = IN_LEVEL * drive * (e->p[LP_RES_COMP] == LC_FILTER ? cb : 1.0f);
        r = e->p[LP_RES_COMP] == LC_VCA ? cb : 1.0f;
        v->out_gain = r / (IN_LEVEL * fm_exp2f(slid(e, LP_DRIVE) * 2.4f));
        b = 0.5f * bias * (1.0f + cond * (0.6f * t->bias + 0.05f * e->dr_now[i * 2u]));
        v->bias = b;
        v->dc = bend(b);
        /* VCA */
        wide = head * (1.0f - 0.16f * sag);
        v->rhead = 1.0f / wide;
        v->head = wide / bend_slope(b);
        r = v->vel * VOICE_GAIN * (1.0f - 0.16f * sag) * (uni > 0.0f ? 0.65f : e->p[LP_PLAY] == LM_MONO ? 1.4f : 1.0f);
        v->gain1 = v->aenv * r;
        for (u = 0; u < v->parts; u++)
            v->amps[u] = aenv[u] * r * v->out_gain * v->rhead;
        v->thump0 = v->thump1;
        v->thump1 = cond * 0.012f * VOICE_GAIN * t->thump * v->aenv * 3.0f;
        /* the neighbours' edges */
        v->nb[0] = m->near[i][0];
        v->nb[1] = m->near[i][1];
        v->bl[0] = prox * m->bleed[i][0];
        v->bl[1] = prox * m->bleed[i][1];
    }
    /* the output stage they all pass through together: BIAS drives it, a sagging supply brings its ceiling down */
    e->bus_k = bias * (2.2f + 3.8f * bias * bias) * (1.0f + 0.25f * e->sag);   /* gentle for most of the knob, hard at the top: both
                                                                * liked by ear, 25 December (listening/AB_2026-12-25, 4: B and C) */
    e->bus_b = 0.25f * bias;
    e->bus_m = 1.0f + 0.16f * bias * bias * bias;              /* and its level made up */
}

/* ------------------------------------------------------------------ voices --- */
HOT float blep(float t, float w, float rw)     /* a step's rounding, w to each side of t = 0 */
{
    if (t < w) {
        t *= rw;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - w) {
        t = (t - 1.0f) * rw;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
HOT float wrap(float p) { return p >= 1.0f ? p - 1.0f : p; }

/* the waves, all rising and falling together (each one's fundamental is -sin), so a blend never cancels */
HOT float w_tri(float ph)
{
    float y = ph + 0.75f;
    y = (y >= 1.0f ? y - 1.0f : y) - 0.5f;
    return 1.0f - 4.0f * (y < 0.0f ? -y : y);
}
HOT float w_round(float t) { const float q = t * t; return t * (1.5707288f - q * (0.6432292f - 0.0727102f * q)); }   /* a triangle bent into a sine */
HOT float w_saw(float ph, float w, float rw) { return ph + ph - 1.0f - blep(ph, w, rw); }
HOT float w_pulse(float ph, float w, float rw, float pw, float back, float mean)
{
    return mean - (ph < pw ? 1.0f : -1.0f) - blep(ph, w, rw) + blep(wrap(ph + back), w, rw);
}

/* one oscillator, a step long, added into x: part 0 sine to triangle, 1 triangle to saw, 2 saw to pulse, m of the way;
 * on a named wave only that one is worked out. sync: the master's phase, 0 none */
RAM_CODE static float osc_run(float *restrict x, uint32_t part, float m, float ph, float inc, float w, float rw, float pw, float amp,
                              int sync, float pm, float im)
{
    uint32_t i;
    const float back = 1.0f - pw, mean = pw + pw - 1.0f, fix = sync ? inc / im : 0.0f;
    if (amp == 0.0f && !sync) {          /* unheard, but it runs on */
        ph += inc * (float)LOSSY_STEP;
        return ph - (float)(int32_t)ph;
    }
    for (i = 0; i < LOSSY_STEP; i++) {
        float y;
        if (part == 0u) {
            const float t = w_tri(ph);
            y = w_round(t);
            y += m * (t - y);
        } else if (part == 1u) {
            y = w_tri(ph);
            if (m > 0.0f)
                y += m * (w_saw(ph, w, rw) - y);
        } else if (m >= 1.0f)
            y = w_pulse(ph, w, rw, pw, back, mean);
        else {
            y = w_saw(ph, w, rw);
            if (m > 0.0f)
                y += m * (w_pulse(ph, w, rw, pw, back, mean) - y);
        }
        x[i] += amp * y;
        ph = wrap(ph + inc);
        if (sync) {
            pm += im;
            if (pm >= 1.0f) {
                pm -= 1.0f;
                ph = pm * fix;
                ph -= (float)(int32_t)ph;
            }
        }
    }
    return ph;
}

/* ladder and VCA. Four poles, zero-delay feedback. Stages 1 and 2 and the feedback bend: each one's gain comes from
 * the sample before, as a fraction n / d, so one divide serves both stages and one the loop */
RAM_CODE static void filter_run(lossy_voice_t *restrict v, const float *x, float *acc, uint32_t two)
{
    float s0 = v->s[0], s1 = v->s[1], s2 = v->s[2], s3 = v->s[3], p0 = v->p0, p1 = v->p1, fb = v->fb;
    float amp = v->amp, th = v->thump0;
    const float n1 = 1.0f / (float)LOSSY_STEP, k = v->k;
    const int first = !(amp > 0.0f);     /* from silence: BIAS where it is; else it slides across the step */
    float b = first ? v->bias : v->b0, dc = first ? v->dc : v->dc0, head = first ? v->head : v->head0;
    const float db = (v->bias - b) * n1, ddc = (v->dc - dc) * n1, dhd = (v->head - head) * n1;
    const float dt = (v->thump1 - th) * (1.0f / (float)LOSSY_STEP);
    const uint32_t len = v->parts == 4u ? LOSSY_STEP / 4u : LOSSY_STEP;
    uint32_t i, at;
    for (at = 0; at < v->parts; at++, x += len, acc += len) {
    const float g = v->gs[at], h = 1.0f / (1.0f + g), gg = g * h, da = (v->amps[at] - amp) * (v->parts == 4u ? 4.0f / (float)LOSSY_STEP : 1.0f / (float)LOSSY_STEP);
    for (i = 0; i < len; i++) {
        float q0 = fm_minf((p0 + b) * (p0 + b), 9.0f), q1 = fm_minf((p1 + b) * (p1 + b), 9.0f), qf = fm_minf(fb * fb, 9.0f);
        float n0 = g * (27.0f + q0), d0 = 27.0f + 9.0f * q0, n1 = g * (27.0f + q1), d1 = 27.0f + 9.0f * q1;
        float m0 = n0 + d0, m1 = n1 + d1, r = 1.0f / (m0 * m1), h0 = r * m1, h1 = r * m0;
        float g0 = n0 * h0, g1 = n1 * h1, c0 = d0 * h0, c1 = d1 * h1, kn = k * (27.0f + qf), kd = 27.0f + 9.0f * qf;
        float t = g0 * g1 * gg * gg, s = gg * (gg * (g1 * (s0 * c0) + s1 * c1) + s2 * h) + s3 * h;
        float y = (t * x[i] + s) / (kd + kn * t), in = x[i] - kn * y, a, c, d, z;
        a = g0 * in + s0 * c0;
        c = g1 * a + s1 * c1;
        d = gg * c + s2 * h;
        y = gg * d + s3 * h;
        s0 = a + a - s0;
        s1 = c + c - s1;
        s2 = d + d - s2;
        s3 = y + y - s3;
        p0 = in - a;
        p1 = a - c;
        fb = k * y;
        amp += da;
        b += db;
        dc += ddc;
        head += dhd;
        th += dt;
        z = two ? c : y;
        acc[i] += head * (bend(z * amp + b) - dc) + th;
    }
    amp = v->amps[at];
    }
    v->amp = amp;
    v->b0 = v->bias;
    v->dc0 = v->dc;
    v->head0 = v->head;
    v->s[0] = fm_flush(s0);
    v->s[1] = fm_flush(s1);
    v->s[2] = fm_flush(s2);
    v->s[3] = fm_flush(s3);
    v->p0 = fm_flush(p0);
    v->p1 = fm_flush(p1);
    v->fb = fm_flush(fb);
}

RAM_CODE static void voice_run(lossy_t *restrict e, uint32_t n, float *restrict acc)
{
    lossy_voice_t *v = &e->v[n];
    float x[LOSSY_STEP], last = v->last, pm = v->ph1;
    float *restrict edge = e->edge[e->edge_w][n];
    uint32_t i, k, r = v->rng, wr = e->edge_w ^ 1u;
    const float ng = v->mnoise, di = (v->in_gain - v->ig) * (1.0f / (float)LOSSY_STEP);
    float ig = v->amp > 0.0f ? v->ig : v->in_gain;
    const float ds = v->amp > 0.0f ? di : 0.0f;
    for (i = 0; i < LOSSY_STEP; i++)
        x[i] = 0.0f;
    v->ph1 = osc_run(x, e->part[0], e->blend[0], v->ph1, v->inc1, v->w1, v->rw1, v->pw1, v->m1, 0, 0.0f, 1.0f);
    v->ph2 = osc_run(x, e->part[1], e->blend[1], v->ph2, v->inc2, v->w2, v->rw2, v->pw1, v->m2, e->p[LP_SYNC], pm, v->inc1);
    v->phs = osc_run(x, 2u, 1.0f, v->phs, 0.5f * v->inc1, v->wsub, v->rwsub, 0.5f, v->msub, 0, 0.0f, 1.0f);
    for (i = 0; i < LOSSY_STEP; i++) {
        last += 0.1328f * (x[i] - last);
        edge[i] = x[i] - last;           /* what leaks is what moves fast: from about 1 kHz up */
    }
    v->last = last;
    e->edge_on[e->edge_w][n] = 1;
    for (k = 0; k < 2u; k++)
        if (v->bl[k] > 0.0f && e->edge_on[wr][v->nb[k]]) {
            const float *restrict o = e->edge[wr][v->nb[k]], bl = v->bl[k];
            for (i = 0; i < LOSSY_STEP; i++)
                x[i] += bl * o[i];
        }
    for (i = 0; i < LOSSY_STEP; i++) {
        r = r * 1664525u + 1013904223u;
        ig += ds;
        x[i] = (x[i] + (float)(int32_t)r * ng) * ig;
    }
    v->rng = r;
    v->ig = v->in_gain;
    filter_run(v, x, acc, e->p[LP_SLOPE] != 0);
    v->again = v->gain1;
    if (v->as == LE_IDLE && v->gain1 <= 0.0f) {
        v->again = 0.0f;
        v->note = -1;
        v->thump1 = 0.0f;
    }
}

RAM_CODE void lossy_voices(lossy_t *e, uint32_t first, uint32_t last, float *acc)
{
    uint32_t i;
    for (i = 0; i < LOSSY_STEP; i++)
        acc[i] = 0.0f;
    for (i = first; i < last; i++)
        if (e->v[i].live)
            voice_run(e, i, acc);
        else
            e->edge_on[e->edge_w][i] = 0;
}

/* -------------------------------------------------------------------- out --- */
void lossy_finish(lossy_t *e, const float *a, const float *b, float *l, float *r)
{
    const float pole = 1.0f - 2.0f * PI_F * 10.0f / e->sr;        /* the coupling capacitor: 10 Hz */
    float x1 = e->dc_x, y1 = e->dc_y, gain = e->lev, dl, pk = e->level * 0.98f, floor;
    float ph = e->hum_ph, hum0, dhum;
    const float hinc = (e->p[LP_HUM] == 1 ? 100.0f : 120.0f) / e->sr;
    float want = square(unit(e, LP_CONDITION)) * 5e-4f;           /* one noise floor for them all, -66 dBFS at worst */
    uint32_t i, s = e->rng;
    if (lossy_active(e)) {
        e->quiet_s = 0.0f;
        e->floor += (want - e->floor) * (e->step_s / 0.05f);
    } else {
        e->quiet_s += e->step_s;                                  /* two seconds after the last note it fades: silence */
        if (e->quiet_s > 2.0f)
            e->floor = fm_maxf(0.0f, e->floor - e->step_s * 5e-4f);
    }
    floor = e->floor * (1.0f / 2147483648.0f);
    {                                    /* ripple in the sound itself, more as the supply is worked; gone with the noise */
        const float to = e->p[LP_HUM] && e->quiet_s <= 2.0f ? 0.002f + 0.03f * e->sag + 0.012f * unit(e, LP_PROXIMITY) : 0.0f;
        hum0 = e->hum_lv;
        e->hum_lv += (to - e->hum_lv) * (e->step_s / 0.05f);
        if (to <= 0.0f && e->hum_lv < 1e-6f)
            e->hum_lv = 0.0f;
        dhum = (e->hum_lv - hum0) * (1.0f / (float)LOSSY_STEP);
    }
    for (i = 0; i < LOSSY_STEP; i++)
        l[i] = a[i] + b[i];
    if (e->bus_k > 0.01f || e->bus_k0 > 0.01f) {   /* the shared stage: chords bend as one, so their notes make new ones between them */
        const float k = fm_maxf(e->bus_k, 0.01f), c = e->bus_b, rest = bend(c), un = e->bus_m / (k * bend_slope(c));
        const float k0 = fm_maxf(e->bus_k0, 0.01f), c0 = e->bus_b0;
        if (k == k0 && c == c0)
            for (i = 0; i < LOSSY_STEP; i++)
                l[i] = un * (bend(l[i] * k + c) - rest);
        else {                           /* being turned: from the last setting to this one across the step */
            const float rest0 = bend(c0), un0 = e->bus_m0 / (k0 * bend_slope(c0));
            for (i = 0; i < LOSSY_STEP; i++) {
                const float y0 = un0 * (bend(l[i] * k0 + c0) - rest0), y1 = un * (bend(l[i] * k + c) - rest);
                l[i] = y0 + (y1 - y0) * (float)(i + 1u) * (1.0f / (float)LOSSY_STEP);
            }
        }
    }
    e->bus_k0 = e->bus_k;
    e->bus_b0 = e->bus_b;
    e->bus_m0 = e->bus_m;
    if (hum0 > 0.0f || dhum > 0.0f)
        for (i = 0; i < LOSSY_STEP; i++) {       /* the shape left on a capacitor: a hump, twice a mains cycle */
            l[i] += hum0 * (4.0f * ph * (1.0f - ph) - 0.6666667f);
            hum0 += dhum;
            ph += hinc;
            if (ph >= 1.0f)
                ph -= 1.0f;
        }
    for (i = 0; i < LOSSY_STEP; i++) {
        float x = l[i], y;
        s = s * 1664525u + 1013904223u;
        x += (float)(int32_t)s * floor;
        y = x - x1 + pole * y1;
        x1 = x;
        y1 = y;
        l[i] = y;
    }
    e->rng = s ? s : 1u;
    e->dc_x = fm_flush(x1);
    e->dc_y = fm_flush(y1);
    lossy_fx(e, l, r);
    e->lev = 1.6f * square(e->sm[LP_LEVEL]);
    if (e->clock <= 1u)
        gain = e->lev;
    dl = (e->lev - gain) * (1.0f / (float)LOSSY_STEP);
    if (e->ease_now > 0.0f) {            /* ear comfort: 6 dB an octave off above 6 kHz, 3 dB down, a knee from -8.5 dBFS */
        const float a = e->ease_now, c = 0.575f, th = 0.75f - 0.375f * a, top = 1.0f - 0.25f * a;
        for (i = 0; i < LOSSY_STEP; i++) {
            float *o[2] = {l, r}, *z[2] = {&e->ease_l, &e->ease_r};
            uint32_t k;
            gain += dl;
            for (k = 0; k < 2u; k++) {
                float q;
                *z[k] += c * (o[k][i] - *z[k]);
                o[k][i] += a * (0.708f * *z[k] - o[k][i]);
                q = fm_fabsf(o[k][i] * gain);
                if (q > th) {
                    const float u = (q - th) / (top - th);
                    q = th + (top - th) * u / (1.0f + u);
                }
                pk = fm_maxf(pk, q);
                o[k][i] = o[k][i] < 0.0f ? -q : q;
            }
        }
        e->ease_l = fm_flush(e->ease_l), e->ease_r = fm_flush(e->ease_r);
        e->level = pk < 1e-9f ? 0.0f : pk;
        return;
    }
    for (i = 0; i < LOSSY_STEP; i++) {                            /* a soft knee over -2.5 dBFS: never past full */
        float *o[2], q;
        uint32_t c;
        o[0] = l, o[1] = r;
        gain += dl;
        for (c = 0; c < 2u; c++) {
            q = fm_fabsf(o[c][i] * gain);
            if (q > 0.75f) {
                float u = (q - 0.75f) * 4.0f;
                q = 0.75f + 0.25f * u / (1.0f + u);
            }
            pk = fm_maxf(pk, q);
            o[c][i] = o[c][i] < 0.0f ? -q : q;
        }
    }
    e->level = pk < 1e-9f ? 0.0f : pk;
}

void lossy_render(lossy_t *e, float *l, float *r, uint32_t n)
{
    float a[LOSSY_STEP], b[LOSSY_STEP];
    uint32_t at;
    for (at = 0; at + LOSSY_STEP <= n; at += LOSSY_STEP) {
        lossy_control(e);
        lossy_voices(e, 0u, LOSSY_SPLIT, a);
        lossy_voices(e, LOSSY_SPLIT, LOSSY_VOICES, b);
        lossy_finish(e, a, b, l + at, r + at);
    }
}
