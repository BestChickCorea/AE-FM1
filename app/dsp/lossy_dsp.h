/* SPDX-License-Identifier: MPL-2.0 */
/* AE FM1's engine, "lossy": an analog-behaving subtractive engine for the M-VAVE FM-1. Portable C99, single-precision float, no
 * allocation, no platform calls. Inspired by Mark Barton's "Why Modern Digital Synthesis Is More Analog Than Analog"
 * (Cherry Audio, 2019); the lossy inversion is this project's own. Design: AE_FM1_Build_Doc.md.
 *
 * THE FOUR MACROS (0..127 each; all four at 0 is a clean, in-tune synth)
 *   LP_CONDITION   how worn the parts are: pitch, octave scale, cutoff, resonance, envelope and pulse-width errors,
 *                  drift, noise floor, key-press thump, chorus noise. Depth follows the square of the knob.
 *   LP_RAIL        how weak the supply is: the load of the notes pulls down pitch, cutoff and the VCA's ceiling.
 *   LP_BIAS        how hard the parts are pushed: even harmonics in filter and VCA, rounder saw edges, dirtier echoes.
 *   LP_PROXIMITY   how crowded the board is: heat, stray signal, supply position and phase pull between voices. The
 *                  board (lossy_board_t) sets the pattern, this knob the amount. Depth follows its square.
 * SECOND PAGE: LP_BOARD, LP_RAIL_MODE, LP_DRIFT_MODE, LP_HUM, LP_RES_COMP, LP_WAVE_LEVELS, LP_VOICE_ORDER, LP_CHIP_HEAT, and the
 *   actions lossy_reseed (REROLL) and lossy_tune (TUNE).
 *
 * THREADS. The main loop calls only lossy_set_param, lossy_set_board, lossy_post_note, lossy_reseed and lossy_tune.
 * The audio interrupt calls, for each step of LOSSY_STEP frames:
 *   lossy_control(e);                              first core
 *   lossy_voices(e, 0, LOSSY_SPLIT, a);             first core: fewer voices, because it has the effects too
 *   lossy_voices(e, LOSSY_SPLIT, LOSSY_VOICES, b);  second core, or the first one after that: the same samples
 *   lossy_finish(e, a, b, l, r);                   first core, after both
 * A voice reads its neighbours' sound from the step before, so the two cores never wait for each other. */
#pragma once
#include <stdint.h>

#define LOSSY_VOICES 6u
#define LOSSY_SPLIT 2u                   /* voices the first core plays; the second takes the rest */
#ifndef LOSSY_STEP                        /* (the tests build it finer too: tests/engine/fine.c) */
#define LOSSY_STEP 32u
#endif
                                        /* frames in a control step: 0.73 ms */
#define LOSSY_QLEN 64u
#define LOSSY_DLY_LEN 22064u            /* 500 ms a side */
#define LOSSY_RV_POOL 12160u
#define LOSSY_CH_LEN 1024u              /* 23 ms; a power of two */

/* ------------------------------------------------------------ parameters --- */
enum {
    LP_WAVE1, LP_WAVE2, LP_PW, LP_MIX, LP_SEMI, LP_DETUNE, LP_SYNC, LP_SUB, LP_NOISE, LP_OSC_LEVEL,
    LP_CUTOFF, LP_RES, LP_ENV_AMT, LP_KEYTRACK, LP_DRIVE, LP_SLOPE,
    LP_AMP_A, LP_AMP_D, LP_AMP_S, LP_AMP_R, LP_FLT_A, LP_FLT_D, LP_FLT_S, LP_FLT_R,
    LP_LFO_RATE, LP_LFO_DEPTH, LP_LFO_DEST, LP_PLAY, LP_GLIDE, LP_VEL,
    LP_CHORUS, LP_DLY_TIME, LP_DLY_FB, LP_DLY_MIX, LP_REV_SIZE, LP_REV_MIX, LP_LEVEL,
    LP_CONDITION, LP_RAIL, LP_BIAS, LP_PROXIMITY,
    LP_BOARD, LP_RAIL_MODE, LP_DRIFT_MODE, LP_HUM, LP_RES_COMP, LP_WAVE_LEVELS, LP_VOICE_ORDER, LP_CHIP_HEAT, LP_START,
    LP_N                                /* append only: patches store them in this order */
};
enum { LW_SINE = 0, LW_TRI = 42, LW_SAW = 85, LW_PULSE = 127 };      /* places on a wave's morph, 0..127; a blend between */
enum { LD_PITCH, LD_CUTOFF, LD_PW, LD_MORPH };                    /* LFO destination */
enum { LM_POLY, LM_MONO, LM_UNISON };                   /* LP_PLAY */
enum { LR_15V, LR_12V };
enum { LDR_WANDER, LDR_GLIDE };
enum { LC_NONE, LC_FILTER, LC_VCA };                    /* the bass lost to resonance: left, made up before or after */
enum { LO_NEIGHBORS, LO_SPREAD, LO_FIRST_FREE };        /* which voice the next note takes */

typedef struct {
    const char *key, *label, *what;     /* the name over USB, on the screen, and in plain words */
    int16_t lo, hi, def;
    const char *choices;                /* "A|B|C", or 0 for a number */
} lossy_param_t;
extern const lossy_param_t LOSSY_PARAM[LP_N];

/* ------------------------------------------------------------- the board --- */
/* Every part has a place, in millimetres. Distance decides who heats whom, whose signal leaks into whose filter,
 * which oscillators pull at each other, and how far down the supply trace a voice sits. */
enum { LB_OSC, LB_FILT, LB_VCA, LB_PER_VOICE };
#define LB_PART(voice, what) ((voice) * LB_PER_VOICE + (what))
#define LB_PSU (LOSSY_VOICES * LB_PER_VOICE)
#define LB_PARTS (LB_PSU + 1u)
typedef struct {
    uint8_t at[LB_PARTS][2];            /* x, y */
    uint8_t star;                       /* 1: each voice has its own supply feed; 0: one trace, voice to voice */
    uint8_t shield;                     /* 0..100: how much of the stray signal, heat and pull between voices is kept out */
} lossy_board_t;
enum { LBD_CARDS, LBD_BIG, LBD_CRAMPED, LBD_HOT, LBD_CUSTOM, LBD_N };
#define LOSSY_BOARDS LBD_CUSTOM          /* the ready-made ones */
extern const lossy_board_t LOSSY_BOARD[LOSSY_BOARDS];

typedef struct {                         /* what a board comes to: worked out once, when it changes */
    float heat[LOSSY_VOICES][LOSSY_VOICES];   /* heat[v][u]: how much u's VCA warms v's oscillators; a row sums to <= 1 */
    float psu_heat[LOSSY_VOICES];
    float pull[LOSSY_VOICES][LOSSY_VOICES];   /* oscillator to oscillator; a row sums to <= 1 */
    uint8_t near[LOSSY_VOICES][2];       /* the two voices whose oscillators are nearest v's filter */
    float bleed[LOSSY_VOICES][2];        /* and how strongly each leaks in; the pair sums to <= 1 */
    float rail[LOSSY_VOICES];            /* place along the supply, -1 (best fed) .. +1 (worst), mean 0 */
    float hum[LOSSY_VOICES];             /* 0..1, from the power supply to the filter */
} lossy_mesh_t;
void lossy_mesh(lossy_mesh_t *m, const lossy_board_t *b);

/* ------------------------------------------------------------- the state --- */
enum { LE_IDLE, LE_ATTACK, LE_DECAY, LE_RELEASE };
typedef struct { float att, dec, rel, sus, att4, dec4; } lossy_env_t;      /* 4: for a quarter of a step */

typedef struct {                         /* one voice's parts, fixed by the seed: each -1..1, mostly small */
    float pitch, pitch2, scale, trim;    /* oscillators: tuning, the second one's, volts per octave, high-end trim */
    float cut, track, res;               /* filter */
    float env, envf, pw, thump, bias, tempco;
} lossy_tol_t;

typedef struct {
    /* set by control */
    int8_t note;
    uint8_t gate, as, fs, live;          /* live: rendered this step */
    uint32_t age;
    float vel, bright, pitch, target, aenv, fenv;      /* bright: the cutoff's move for how hard it was hit, octaves */
    lossy_env_t ae, fe;
    float inc1, inc2, w1, w2, rw1, rw2, wsub, rwsub, pw1, m1, m2, msub, mnoise, dc;
    float k, in_gain, out_gain, bias, again, gain1, thump0, thump1, head, rhead;
    float gs[4], amps[4];                /* a note just begun: its filter and level four times a step; else one of each */
    uint8_t parts, fresh;                /* 4 or 1; the steps left to do so */
    float bl[2];
    uint8_t nb[2];
    /* kept by the audio loop */
    float ph1, ph2, phs, s[4], p0, p1, fb, amp, ig, b0, dc0, head0, last;       /* last: what is slow in x, taken off the edges that leak */
    uint32_t rng;
} lossy_voice_t;

typedef struct { int16_t dl[LOSSY_DLY_LEN], dr[LOSSY_DLY_LEN], rv[LOSSY_RV_POOL]; float ch[LOSSY_CH_LEN]; } lossy_fxmem_t;
typedef struct {
    lossy_fxmem_t *m;
    uint32_t dly_w, ch_w, rng, rv_len[12], rv_pos[12], rv_base[12];
    float dly_t, damp_l, damp_r, ch_ph, ch_in, ch_l, ch_r, rv_filt[8], lift;
    uint8_t dly_stale, rv_stale;
} lossy_fx_t;

typedef struct {
    volatile uint8_t ease;               /* ear comfort: a softer top, no whistling, lower and rounder peaks */
    float ease_now, ease_l, ease_r;
    volatile uint8_t touch;              /* how hard a note is hit counts, for loudness and brightness, whatever LP_VEL */
    volatile float tune;                 /* the whole synth, in semitones */
    float sr, step_s;                    /* step_s: seconds in a step */
    volatile int16_t p[LP_N];
    float sm[LP_N];                      /* the knobs that slide, 0..1 (or their own size), a few ms behind the hand */
    lossy_voice_t v[LOSSY_VOICES];
    /* the parts */
    uint32_t seed;
    lossy_tol_t tol[LOSSY_VOICES];
    int8_t key_tol[128];
    volatile uint8_t reseed;
    volatile uint32_t new_seed;
    /* slow things */
    float dr[LOSSY_VOICES * 2u + 1u], dr_to[LOSSY_VOICES * 2u + 1u], dr_now[LOSSY_VOICES * 2u + 1u];  /* last: the room */
    float dr_left[LOSSY_VOICES * 2u + 1u];
    float heat[LOSSY_VOICES], warm[LOSSY_VOICES], psu_warm;   /* each VCA's heat; what reaches each voice */
    volatile float chip;                 /* the FM-1's own temperature, as lossy_chip_heat was told */
    volatile uint8_t chip_told;          /* 1 told, 3 and taken */
    float chip_now, chip_ref;            /* smoothed; and what it was at the last TUNE */
    float slow_t, tuned;                 /* tuned: 1 just after TUNE, back to 0 over minutes */
    volatile uint8_t tune_now;
    float sag, load, hum_ph;
    /* the board */
    lossy_mesh_t mesh[2];
    volatile uint8_t mesh_at;
    float edge[2][LOSSY_VOICES][LOSSY_STEP];   /* each voice's edges, this step's and the one before's */
    uint8_t edge_on[2][LOSSY_VOICES], edge_w;
    /* notes */
    uint8_t q_note[LOSSY_QLEN], q_vel[LOSSY_QLEN];
    volatile uint32_t q_w, q_r;
    int8_t stack[16];
    uint32_t nstack, next, clock, env_at, rng;
    /* a player's wheels, from outside: bend -1 .. 1 and its range in semitones; wheel 0 .. 1 and what it moves */
    volatile float bend, bend_range, wheel;
    volatile uint8_t wheel_to;           /* 0 vibrato, 1 the filter opens, 2 more of the sound's own LFO */
    float bend_now, wheel_now, vib_ph;
    float last_pitch, lfo_ph;
    float morph[2], blend[2];            /* the two waves' places, gliding; how far between the two of its part */
    uint8_t part[2];                     /* 0 sine to triangle, 1 triangle to saw, 2 saw to pulse */
    volatile uint8_t shed;
    /* out */
    float bus_k, bus_b, bus_k0, bus_b0, bus_m, bus_m0, lev;             /* the shared output stage: how hard, how lopsided; the level now */
    float floor, quiet_s, dc_x, dc_y, level, hum_lv;                    /* hum_lv: the ripple that gets into the sound itself */
    lossy_fx_t fx;
} lossy_t;

/* ------------------------------------------------------------------ calls --- */
void lossy_init(lossy_t *e, lossy_fxmem_t *mem, float sr, uint32_t unit_seed);
/* main loop */
void lossy_set_param(lossy_t *e, uint32_t id, int32_t v);     /* clamped; LP_BOARD also loads that board */
void lossy_set_board(lossy_t *e, const lossy_board_t *b);     /* any layout: the board editor */
void lossy_post_note(lossy_t *e, int32_t note, int32_t vel);  /* vel 0: off */
void lossy_reseed(lossy_t *e, uint32_t unit_seed);            /* REROLL, or a restored backup */
void lossy_chip_heat(lossy_t *e, float degrees);              /* LP_CHIP_HEAT: the chip's warmth over its usual, about
                                                               * once a second. No sensor (a computer): never called */
void lossy_tune(lossy_t *e);                                  /* TUNE: in tune now, wandering off again in minutes */
/* audio interrupt */
void lossy_note_on(lossy_t *e, int32_t note, int32_t vel);
void lossy_note_off(lossy_t *e, int32_t note);
void lossy_all_off(lossy_t *e);
void lossy_control(lossy_t *e);
void lossy_voices(lossy_t *e, uint32_t first, uint32_t last, float *acc);   /* acc: LOSSY_STEP, overwritten */
void lossy_finish(lossy_t *e, const float *a, const float *b, float *l, float *r);
void lossy_render(lossy_t *e, float *l, float *r, uint32_t n);              /* all of it on one core; n: whole steps */
/* either */
uint32_t lossy_active(const lossy_t *e);
int lossy_quiet(const lossy_t *e);       /* 1: true silence, the time to write flash */

void lossy_fx_init(lossy_fx_t *fx, lossy_fxmem_t *mem, float sr);
void lossy_fx(lossy_t *e, float *l, float *r);                /* mono in l; stereo out */
