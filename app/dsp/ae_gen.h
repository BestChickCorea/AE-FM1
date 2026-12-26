/* SPDX-License-Identifier: MPL-2.0 */
/* What PLAY plays: five ways for the synth to go by itself, so both hands are free for the knobs.
 *   ARP      the chord's notes, one after another          CHORDS   a progression, in the key you press
 *   EUCLID   hits spread as evenly as they go              TURING   a melody that loops, and slowly changes
 *   HOLD     the chord, held
 * It only starts and ends notes. Its clock counts the samples rendered: a step begins with the control step it falls in,
 * and what is left over is carried, so the tempo never drifts. All of it but gen_t.want, the settings and the pictures
 * belongs to the audio interrupt. Portable C99. From FM 101's fm_gen (MPL-2.0, same author), itself from Subtract 101's. */
#pragma once
#include <stdint.h>
#include "lossy_dsp.h"

enum { GEN_ARP, GEN_CHORDS, GEN_EUCLID, GEN_TURING, GEN_HOLD, GEN_MODES };
enum {                                   /* its settings, a byte each. Append only: they are kept in this order */
    GEN_MODE, GEN_TEMPO,
    GA_PAT, GA_RATE, GA_OCT, GA_GATE,
    GC_PROG, GC_VOICE, GC_RHY, GC_KEY,
    GE_STEPS, GE_HITS, GE_ROT, GE_RATE,
    GT_LEN, GT_CHANGE, GT_RANGE, GT_RATE,
    GEN_NP
};
#define GEN_LIST 32u
typedef struct {
    volatile uint8_t want;               /* the main loop: 1 play, 2 play six notes, held (the LOAD page), 0 stop */
    uint8_t run, was;                    /* was: the mode a step ago */
    volatile uint8_t held[LOSSY_VOICES], nheld, root;          /* the chord, in the order played; the last key */
    volatile uint8_t moved;              /* a key set GC_KEY */
    uint32_t down[4];                    /* the player's keys: a bit a note */
    int32_t due;                         /* to the next step, in 256ths of a sample */
    uint32_t step, clock, rng;
    uint16_t reg;                        /* Turing's loop, a bit a step */
    uint8_t on[LOSSY_VOICES], non, last;
    uint32_t off_at[LOSSY_VOICES];
    volatile uint32_t notes;             /* begun, ever: for the tests */
    /* the sustain pedal: keys let go while it is down, still sounding */
    uint32_t sus[4];
    volatile uint8_t pedal;
    /* a clock from outside (gen_clock). Positions are in 2^20ths of a beat */
    volatile uint8_t follow;             /* 0 its own tempo, 1 the clock's, stopping with it, 2 and starting with it too */
    volatile uint8_t ext;                /* a clock is there, and followed */
    uint8_t fresh, resume;               /* Start came: the next tick is the first; stopped by Stop, so Start brings it back */
    uint32_t t[25], nt, ticks, pos, next, len;
    int32_t idle, wait;                  /* samples: since the last tick; left to wait for the first */
    volatile float beat;                 /* samples to a beat, as the clock has it; 0 not known */
} gen_t;

extern const lossy_param_t GEN_PARAM[GEN_NP];
void gen_init(gen_t *g, uint8_t *p);     /* and its settings, at their defaults */
int gen_valid(const uint8_t *p);
void gen_text(uint32_t k, int32_t v, char *out);                     /* a number as the screen writes it: at most 11 characters */
/* the audio interrupt */
void gen_note(gen_t *g, lossy_t *e, uint8_t *p, int32_t note, int32_t vel);  /* a key: sounded, or taken for the pattern */
void gen_step(gen_t *g, lossy_t *e, const uint8_t *p, uint32_t frames);      /* before each control step */
void gen_clock(gen_t *g, const lossy_t *e, uint32_t st, uint32_t t24);        /* F8 tick, FA Start, FB Continue, FC Stop; and when, 24 MHz */
void gen_pedal(gen_t *g, lossy_t *e, int down);
void gen_forget(gen_t *g);               /* every key up, and the pedal (the engine's notes are the caller's) */
float gen_tempo(const gen_t *g, const lossy_t *e);                           /* the clock's BPM, 0 without one */
/* for the pictures and the tests */
uint32_t gen_arp_list(const gen_t *g, const uint8_t *p, uint8_t out[GEN_LIST]);
int gen_euclid_hit(uint32_t i, uint32_t steps, uint32_t hits, uint32_t rot);
uint32_t gen_prog_len(const uint8_t *p);
void gen_chord_name(const uint8_t *p, uint32_t c, char out[8]);
uint32_t gen_chord_notes(const uint8_t *p, uint32_t c, uint8_t out[4]);
int gen_rhythm_hit(const uint8_t *p, uint32_t eighth);
int32_t gen_turing_note(const gen_t *g, const uint8_t *p, uint16_t reg);
