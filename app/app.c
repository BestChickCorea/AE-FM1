/* SPDX-License-Identifier: MPL-2.0 */
/* AE FM1 on fm1-base: the panel, the screen, the sounds, what is saved. A first cut, to play the engine with.
 * EDIT oscillators, ENV filter then its envelope then the amp's, LFO, SEQ voices, FX effects, GLO the board and the
 * second page, HOME the four macros over a picture of the board. The four knobs are what the screen says.
 * SELECT the sound, PRESETS the board, ALGORITHM which voice a note takes. ARP the patterns, PLAY starts the one shown last
 * (SEL + PLAY, tapped: the tempo). SEL + FX compares an edit with the sound as saved, SEL + SEQ poly, mono, unison,
 * SEL + GLO the settings, SEL + HOME silence; SEL tapped twice stays on.
 * REC tunes the voices, SEL + REC fits new parts (REROLL). SAVE, SELECT a place, SAVE. GLO held: large print. */
#include "fastmath.h"
#include "lossy_dsp.h"
#include "ae_gen.h"
#include "sounds.inc"
#include "ae_glyph.h"
#include "look.inc"

#define SR 44117.647f
#define NUSER 12u
#define NSLOTS (NSOUNDS + NUSER)
#define MAGIC 0x3159534Cu                /* "LSY1" */

/* a sound as it is kept: every parameter in order, how many there were, and its own board */
typedef struct {
    uint32_t magic;
    char name[16];
    uint8_t n, waves, rsv[2];            /* waves: 1, a wave is a place on the morph; 0, a choice of three (the first build) */
    int16_t p[64];
    lossy_board_t board;
    uint8_t pad[3];
} patch_t;
typedef struct {                         /* up to 0.6 */
    uint32_t magic, seed;
    uint8_t slot;
    int8_t octave;
    uint8_t was_how, nsounds;
} settings_v1_t;
#define SET_MAGIC 0x3259534Cu            /* "LSY2" */
typedef struct {
    uint32_t magic, seed, old_seed;      /* old_seed: the parts before the last REROLL */
    uint8_t version, nsounds, slot;      /* nsounds: the built-in sounds there were, so slot stays yours */
    int8_t octave;
    int8_t s8[8];                        /* look.inc's: the first 8; the ninth is t9 (SET_V), so an older version still reads this */
    uint16_t warm;                       /* the chip's sensor once this FM-1 has warmed up, tenths; 0 not learned (chip_step) */
    int8_t t9;
    uint8_t soft[2], hard[2];            /* the player's touch, taught (touch_teach): the lower 20 keys, the top 7; 0 not */
    int8_t m10;                          /* the tenth setting. (Up to 0.9 it ended here: 32 bytes, still read) */
    uint8_t soft7[7], hard7[7];          /* each of the top 7 keys for itself; 0 not taught */
    int8_t m11[2];                       /* the eleventh and twelfth. The last three are version 2's: 0 before */
    int8_t m13[16];                      /* those after it: 0 is OFF for every one. (Up to 0.10 it ended before them: 48 bytes) */
} settings_t;
#define SET_OLD 32
#define SET_OLD2 48
_Static_assert(sizeof(settings_t) == 64u && sizeof(settings_v1_t) != SET_OLD && sizeof(settings_v1_t) != SET_OLD2 && sizeof(patch_t) % 4u == 0u, "stored sizes: a change needs a new version");

#define GEN_MAGIC 0x31474541u            /* "AEG1" */
typedef struct { uint32_t magic; uint8_t n, p[GEN_NP], rsv[1]; } gen_kept_t;      /* what PLAY plays, kept by itself */

static PLAT_POOL lossy_fxmem_t fxmem;
static PLAT_POOL lossy_t eng;
static PLAT_POOL patch_t user[NUSER];
static settings_t set;
static int8_t *set_v(uint32_t i) { return i < 8u ? &set.s8[i] : i == 8u ? &set.t9 : i == 9u ? &set.m10 : i < 12u ? &set.m11[i - 10u] : &set.m13[i - 12u]; }
#define SET_V(i) (*set_v(i))
#include "cue.inc"
static int heat_stays(void);              /* screen.inc */
static void touch_teach(void);
static char name[16];
static lossy_board_t board;              /* as it is now, ready-made or your own */
static int two_cores;

/* ------------------------------------------------------------------ audio --- */
/* What PLAY plays runs in the render (dsp/ae_gen.h). Notes from the keys and from a computer wait here for it, so only
 * the render ever touches the pattern */
static gen_t gen;
static uint8_t gen_p[GEN_NP];
#define NQ 64u
static volatile uint8_t nq_note[NQ], nq_vel[NQ];
static volatile uint32_t nq_w, nq_r;
static void note_in(int32_t note, int32_t vel)       /* the main loop's */
{
    if (nq_w - nq_r >= NQ)
        return;
    nq_note[nq_w % NQ] = (uint8_t)(note & 127), nq_vel[nq_w % NQ] = (uint8_t)(vel & 127);
    nq_w = nq_w + 1u;
}

#ifdef PLAT_HOST                         /* (the simulator stamps MIDI by the wall clock, but runs by its own) */
static uint32_t rendered;
static uint32_t midi_when(void) { return (uint32_t)((uint64_t)rendered * 24000000u / 44118u); }
#else
static uint32_t midi_when(void) { return plat_midi_in_t24(); }
#endif
static volatile uint8_t let_go;          /* the render lets every held key go */
static volatile uint8_t wheels_home;     /* and the wheels and the pedal back at rest */
static volatile uint8_t midi_ch;         /* 0: every channel; the settings' */
static float mix_b[LOSSY_STEP];
static void cpu1_job(uint32_t arg) { (void)arg; PLAT_FAR(lossy_voices)(&eng, LOSSY_SPLIT, LOSSY_VOICES, mix_b); }

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float now;
    const float gain = (float)master_q12 * (1.0f / 4096.0f) * 8300000.0f;
    float a[LOSSY_STEP], l[LOSSY_STEP], r[LOSSY_STEP];
    uint32_t pkt, i, at;
    int port;
#ifdef PLAT_HOST
    rendered += n;
#endif
    while (plat_midi_in(&pkt, &port)) {
        const uint32_t ch = midi_ch, st = pkt >> 8 & 0xF0u, d1 = pkt >> 16 & 0x7Fu, d2 = pkt >> 24 & 0x7Fu;
        if (st == 0xF0u) {               /* the clock belongs to no channel */
            gen_clock(&gen, &eng, pkt >> 8 & 0xFFu, midi_when());
            continue;
        }
        if (ch && (pkt >> 8 & 15u) != ch - 1u)
            continue;
        if (st == 0x90u && d2)
            gen_note(&gen, &eng, gen_p, (int32_t)d1, (int32_t)d2);
        else if (st == 0x80u || st == 0x90u)
            gen_note(&gen, &eng, gen_p, (int32_t)d1, 0);
        else if (st == 0xE0u)
            eng.bend = (float)((int32_t)(d2 << 7 | d1) - 8192) * (d2 >= 64u ? 1.0f / 8191.0f : 1.0f / 8192.0f);
        else if (st == 0xB0u && d1 == 1u)
            eng.wheel = (float)d2 * (1.0f / 127.0f);
        else if (st == 0xB0u && d1 == 64u)
            gen_pedal(&gen, &eng, d2 >= 64u);
        else if (st == 0xB0u && d1 == 121u)
            wheels_home = 1;
        else if (st == 0xB0u && (d1 == 120u || d1 == 123u)) {
            gen_forget(&gen);
            lossy_all_off(&eng);
        }
    }
    if (wheels_home || let_go)           /* another computer, another channel: no one is left to bring them back */
        wheels_home = 0, eng.bend = 0.0f, eng.wheel = 0.0f, gen_pedal(&gen, &eng, 0);
    if (let_go) {
        let_go = 0;
        for (i = 0; i < 128u; i++)
            if (gen.down[i >> 5] >> (i & 31u) & 1u)
                gen_note(&gen, &eng, gen_p, (int32_t)i, 0);
    }
    while (nq_r != nq_w) {
        gen_note(&gen, &eng, gen_p, nq_note[nq_r % NQ], nq_vel[nq_r % NQ]);
        nq_r = nq_r + 1u;
    }
    for (at = 0; at + LOSSY_STEP <= n; at += LOSSY_STEP) {
        int handed;
        gen_step(&gen, &eng, gen_p, LOSSY_STEP);
        lossy_control(&eng);
        handed = two_cores && plat_cpu2_run(cpu1_job, 0);
        PLAT_FAR(lossy_voices)(&eng, 0, LOSSY_SPLIT, a);
        if (!handed || plat_cpu2_wait() != 0)
            cpu1_job(0);
        lossy_finish(&eng, a, mix_b, l, r);
        cue_mix(l, r, LOSSY_STEP);
        for (i = 0; i < LOSSY_STEP; i++) {
            now += (gain - now) * 0.004f;
            lr[2u * (at + i)] = (int32_t)(l[i] * now);
            lr[2u * (at + i) + 1u] = (int32_t)(r[i] * now);
        }
    }
}
/* A block took over 90 % of its time. A voice goes; if it goes on and on, everything does, so the keys, the screen and the
 * watchdog get their turn. In the interrupt: an overloaded main loop never runs. (Pleroma's way) */
static volatile uint32_t late;           /* how often, for the LOAD page */
void app_overload(void)
{
    static uint32_t at, n;
    n = eng.clock - at <= 16u ? n + 1u : 1u;
    at = eng.clock;
    late++;
    if (n >= 8u)
        gen.want = 0, lossy_all_off(&eng), eng.shed = 1, n = 0;
    else if (n & 1u)
        eng.shed = 1;
}
void app_panic(void) { gen.want = 0, gen.resume = 0; gen_forget(&gen); wheels_home = 1; lossy_all_off(&eng); }

/* ----------------------------------------------------------------- sounds --- */
static void copy_name(char *to, const char *from)
{
    uint32_t i;
    for (i = 0; i < 15u && from[i]; i++)
        to[i] = from[i];
    for (; i < 16u; i++)
        to[i] = 0;
}
static void set_board(const lossy_board_t *b)
{
    board = *b;
    lossy_set_board(&eng, b);
}
/* how long since t. A stamp taken now (or | 1u, to keep it from 0) can be a little ahead of the frame's now: unsigned,
 * now - t then comes out as weeks. Here it is 0 */
static uint32_t ms_since(uint32_t now, uint32_t t)
{
    const int32_t d = (int32_t)(now - t);
    return d > 0 ? (uint32_t)d : 0u;
}

/* ---- the saver ---- (Pleroma's and FM 101's) A flash write stops the whole chip for a moment: a click, and a flash of
 * the lights. So nothing here writes when it is asked to. It is marked, and written when no key is held, nothing sounds
 * and the panel has been still, with the lights put out first. What was saved already plays from memory. */
#define SAVE_STILL 700u                  /* a sound of yours */
#define KEEP_STILL 3000u                 /* where you are, and the settings: not at every click of a knob */
#define SAVE_DARK 12u
static struct { uint8_t want, held, tell; uint32_t dark_at, touched, retry, done; } sv;
static void save_ask(uint32_t obj)       /* (whoever asked, a hand or a computer: the wait begins again) */
{
    sv.want |= (uint8_t)(1u << obj);
    sv.touched = plat_ms(), sv.dark_at = 0;
}
static int store_obj(uint32_t obj)
{
    if (obj == OBJ_GEN) {
        gen_kept_t k;
        memset(&k, 0, sizeof k);
        k.magic = GEN_MAGIC, k.n = GEN_NP;
        memcpy(k.p, gen_p, sizeof k.p);
        return plat_store_save(OBJ_GEN, &k, sizeof k);
    }
    return obj == OBJ_USER ? plat_store_save(obj, user, sizeof user) : plat_store_save(obj, &set, sizeof set);
}
static void save_tick(uint32_t now)
{
    uint32_t obj;
    if (!sv.want || sv.held || plat_keys() || plat_buttons() || gen.want || !lossy_quiet(&eng) || !cue_quiet()
        || ms_since(now, sv.touched) < (sv.want >> OBJ_USER & 1u ? SAVE_STILL : KEEP_STILL) || (sv.retry && (int32_t)(now - sv.retry) < 0)) {
        sv.dark_at = 0;
        return;
    }
    if (!sv.dark_at) {
        sv.dark_at = now | 1u;
        plat_lights(0, 0, 0, 0, 0);
        return;
    }
    if (ms_since(now, sv.dark_at) < SAVE_DARK)
        return;
    obj = sv.want >> OBJ_USER & 1u ? OBJ_USER : sv.want >> OBJ_SETTINGS & 1u ? OBJ_SETTINGS : OBJ_GEN;     /* one, then look again: a key may be down by now */
    if (store_obj(obj)) {
        sv.retry = (now + 5000u) | 1u;
        app_say("NOT SAVED YET", "TRYING AGAIN SOON"), cue(CUE_NO, 0);
        return;
    }
    sv.retry = 0;
    sv.want &= (uint8_t)~(1u << obj);
    sv.done++;
    if (obj == OBJ_USER && sv.tell) {
        sv.tell = 0;
        app_say("SAVED", "SAFE TO SWITCH OFF"), cue(CUE_DONE, 0);
    }
}

/* the panel's speed. AUTO: M-VAVE's own 12 MHz on FM-1s with the newer flash, fast elsewhere (fm1-base's lcd_slow_newer).
 * SAFE: 12 MHz on any. FAST: 60 (as Pleroma's: felucca-bsp's own call, because plat.h has none) */
static void screen_speed(void)
{
#if defined(FM1B_LCD_SLOW_NEWER) && FM1B_LCD_SLOW_NEWER && !defined(PLAT_HOST)
    static uint32_t at_boot = 0xFFFFFFFFu;
    if (at_boot == 0xFFFFFFFFu)
        at_boot = lcd_baud_run;
    lcd_sync();
    lcd_baud_run = SET_V(S_SCREEN) == 1 ? LCD_BAUD_NEWER : SET_V(S_SCREEN) == 2 ? LCD_BAUD : at_boot;
    fm1_lcd_baud(lcd_baud_run);          /* (nothing is being sent) */
#endif
}

static void setup_apply(void)
{
    midi_ch = (uint8_t)SET_V(S_CH);
    eng.tune = (float)SET_V(S_TUNE) * 0.01f;
    eng.touch = SET_V(S_TOUCH) != 0;
    eng.ease = SET_V(S_EARS) != 0;
    eng.bend_range = (float)SET_V(S_BEND), eng.wheel_to = (uint8_t)SET_V(S_WHEEL);
    gen.follow = (uint8_t)SET_V(S_CLOCK);
    theme_set((uint32_t)SET_V(S_THEME));
}

/* every control by one number: the sound's, then the pattern's, then the FM-1's own */
#define NCTL (LP_N + GEN_NP + SET_NP)
#define S(k) (LP_N + GEN_NP + (k))
static const lossy_param_t *ctl(uint32_t id) { return id < LP_N ? &LOSSY_PARAM[id] : id < S(0) ? &GEN_PARAM[id - LP_N] : &SET_PARAM[id - S(0)]; }
static int32_t val(uint32_t id) { return id < LP_N ? eng.p[id] : id < S(0) ? gen_p[id - LP_N] : SET_V(id - S(0)); }
static void param(uint32_t id, int32_t v)
{
    if (id >= LP_N) {
        v = clamp(v, ctl(id)->lo, ctl(id)->hi);
        if (v == val(id))
            return;
        if (id < S(0)) {
            gen_p[id - LP_N] = (uint8_t)v;
            save_ask(OBJ_GEN);
        } else {
            SET_V(id - S(0)) = (int8_t)v;
            save_ask(OBJ_SETTINGS);
            setup_apply();
            if (id == S(S_SCREEN))
                screen_speed();
            if (id == S(S_CH))
                let_go = 1;              /* what was held on the old channel */
        }
        return;
    }
    lossy_set_param(&eng, id, v);
    if (id == LP_BOARD && eng.p[id] < (int16_t)LOSSY_BOARDS)
        board = LOSSY_BOARD[eng.p[id]];
}
static int user_ok(uint32_t u) { return user[u].magic == MAGIC && user[u].n <= 64u; }
static const char *slot_name(uint32_t s) { return s < NSOUNDS ? SOUNDS[s].name : user_ok(s - NSOUNDS) ? user[s - NSOUNDS].name : "EMPTY"; }
static void slot_tag(uint32_t s, char *t)            /* F01, U01 */
{
    const uint32_t k = s < NSOUNDS ? s + 1u : s - NSOUNDS + 1u;
    t[0] = s < NSOUNDS ? 'F' : 'U', t[1] = (char)('0' + k / 10u), t[2] = (char)('0' + k % 10u), t[3] = 0;
}
static void old_waves(void)              /* sounds kept by the first build: saw, triangle, pulse */
{
    static const int16_t AT[3] = {LW_SAW, LW_TRI, LW_PULSE};
    uint32_t u;
    for (u = 0; u < NUSER; u++)
        if (user[u].magic == MAGIC && !user[u].waves) {
            user[u].p[LP_WAVE1] = AT[clamp(user[u].p[LP_WAVE1], 0, 2)];
            user[u].p[LP_WAVE2] = AT[clamp(user[u].p[LP_WAVE2], 0, 2)];
            user[u].waves = 1;
        }
}
/* the sound as it was loaded or saved, to tell an edit by and to compare with; your edit, while you compare; and the edit
 * you left last, which waits at its sound until you are back */
typedef struct { int16_t p[LP_N]; lossy_board_t board; } snap_t;
static snap_t kept_, mine, waits;
static uint8_t loaded, comparing, waiting;       /* loaded: whose sound plays (an EMPTY place plays the one before it) */
static uint8_t waits_at;
static void snap(snap_t *t)
{
    uint32_t i;
    for (i = 0; i < LP_N; i++)
        t->p[i] = eng.p[i];
    t->board = board;
}
static void unsnap(const snap_t *t)
{
    uint32_t i;
    for (i = 0; i < LP_N; i++)
        param(i, t->p[i]);
    if (t->p[LP_BOARD] == LBD_CUSTOM)
        set_board(&t->board);
}
static int edited(void)
{
    uint32_t i;
    if (comparing)
        return 1;
    for (i = 0; i < LP_N; i++)
        if (eng.p[i] != kept_.p[i])
            return 1;
    if (eng.p[LP_BOARD] == LBD_CUSTOM)
        for (i = 0; i < sizeof board; i++)
            if (((const uint8_t *)&board)[i] != ((const uint8_t *)&kept_.board)[i])
                return 1;
    return 0;
}
static void compare_off(void) { if (comparing) comparing = 0, unsnap(&mine); }
static void load(uint32_t s)
{
    uint32_t i;
    comparing = 0;
    if (set.slot != s)
        set.slot = (uint8_t)s, save_ask(OBJ_SETTINGS);
    if (s >= NSOUNDS && !user_ok(s - NSOUNDS)) {
        copy_name(name, "EMPTY");
        return;                          /* (what plays stays: a place to save it) */
    }
    for (i = 0; i < LP_N; i++)
        param(i, LOSSY_PARAM[i].def);
    if (s < NSOUNDS) {
        const int16_t *q = SOUNDS[s].set;
        for (i = 0; q[i] != END && i < 58u; i += 2u)
            param((uint32_t)q[i], q[i + 1u]);
    } else {
        const patch_t *u = &user[s - NSOUNDS];
        for (i = 0; i < LP_N && i < u->n; i++)
            param(i, u->p[i]);
        if (eng.p[LP_BOARD] == LBD_CUSTOM)
            set_board(&u->board);
    }
    copy_name(name, slot_name(s));
    loaded = (uint8_t)s;
    snap(&kept_);
}
static void save_to(uint32_t u, const char *nm)
{
    patch_t *t = &user[u];
    uint32_t i;
    compare_off();
    copy_name(t->name, nm);
    t->magic = MAGIC, t->n = LP_N, t->waves = 1;
    for (i = 0; i < 64u; i++)
        t->p[i] = i < LP_N ? eng.p[i] : 0;
    t->board = board;
    set.slot = (uint8_t)(NSOUNDS + u);
    copy_name(name, nm);
    if (waiting && (waits_at == loaded || waits_at == set.slot))
        waiting = 0;
    loaded = set.slot;
    snap(&kept_);
    save_ask(OBJ_USER), save_ask(OBJ_SETTINGS);      /* (it plays from memory; the flash waits for silence) */
    sv.tell = 1;
}

static void storage_load(void)
{
    union { settings_t v2; settings_v1_t v1; } k;
    const int n = plat_store_load(OBJ_SETTINGS, &k, sizeof k);
    uint32_t i;
    memset(&set, 0, sizeof set);
    if (n == SET_OLD || n == SET_OLD2)
        memset((uint8_t *)&k + n, 0, sizeof k - (uint32_t)n);
    if ((n == (int)sizeof k.v2 || n == SET_OLD || n == SET_OLD2) && k.v2.magic == SET_MAGIC && (k.v2.version == 1u || k.v2.version == 2u)) {
        set = k.v2;
        if (set.version == 1u)
            for (i = S_BEND; i <= S_CLOCK; i++)
                SET_V(i) = (int8_t)SET_PARAM[i].def;
    } else {
        const int id = plat_dev_id();
        set.seed = set.old_seed = id < 0 ? 0xF311u : 65536u + (uint32_t)id;     /* this FM-1's own parts */
        set.slot = 1;
        set.nsounds = (uint8_t)NSOUNDS;
        for (i = 0; i < SET_NP; i++)
            SET_V(i) = (int8_t)SET_PARAM[i].def;
        if (n == (int)sizeof k.v1 && k.v1.magic == MAGIC)           /* up to 0.6 */
            set.seed = set.old_seed = k.v1.seed, set.slot = k.v1.slot, set.octave = k.v1.octave, set.nsounds = k.v1.nsounds ? k.v1.nsounds : 12u;
    }
    set.magic = SET_MAGIC, set.version = 2;
    for (i = 0; i < SET_NP; i++)
        if (SET_V(i) < SET_PARAM[i].lo || SET_V(i) > SET_PARAM[i].hi)
            SET_V(i) = (int8_t)SET_PARAM[i].def;
    if (set.octave < -2 || set.octave > 2)
        set.octave = 0;
    if (set.nsounds != NSOUNDS) {        /* more built-in sounds than when this was kept */
        if (set.slot >= set.nsounds)
            set.slot = (uint8_t)(set.slot + NSOUNDS - set.nsounds);
        set.nsounds = (uint8_t)NSOUNDS;
    }
    if (set.slot >= NSLOTS)
        set.slot = 1;
    if (plat_store_load(OBJ_USER, user, sizeof user) != (int)sizeof user)
        memset(user, 0, sizeof user);
    old_waves();
    {
        gen_kept_t g;
        if (plat_store_load(OBJ_GEN, &g, sizeof g) == (int)sizeof g && g.magic == GEN_MAGIC && g.n == GEN_NP && gen_valid(g.p))
            memcpy(gen_p, g.p, sizeof gen_p);
    }
}
void app_init(void)
{
    gen_init(&gen, gen_p);
    storage_load();
    lossy_init(&eng, &fxmem, SR, set.seed);
    setup_apply();
    load(set.slot);
    sv.want = 0;
    two_cores = plat_cpu2_set(1) == 0;
}

/* ---- backup and restore ---- (fm1.toml backup: the installer page) */
int app_backup_playing(void) { return gen.want || !lossy_quiet(&eng); }
void app_backup_flush(void)              /* a backup reads the flash: what waits is written first (it asks only when quiet) */
{
    static const uint8_t O[3] = {OBJ_USER, OBJ_SETTINGS, OBJ_GEN};
    uint32_t i;
    for (i = 0; i < 3u; i++)
        if (sv.want >> O[i] & 1u || plat_store_size(O[i]) < 0)      /* (never saved: written, so the backup is whole) */
            (void)store_obj(O[i]);
    sv.want = 0;
}
void app_backup_hold(int on) { sv.held = (uint8_t)(on != 0); }
void app_backup_restored(void)
{
    storage_load();
    lossy_reseed(&eng, set.seed);
    setup_apply();
    waiting = 0;
    load(set.slot);
    sv.want = 0;
    app_say("RESTORED", "YOUR SOUNDS");
}

/* --------------------------------------------------------------------- UI --- */
enum { PG_HOME, PG_OSC1, PG_OSC2, PG_OSC3, PG_FILTER, PG_FILTER2, PG_FENV, PG_AENV, PG_LFO, PG_VOICE, PG_VOICE2, PG_FX1, PG_FX2, PG_BOARD, PG_SUPPLY, PG_LOAD, PG_ARP, PG_CHORDS, PG_EUCLID, PG_TURING, PG_HOLD, PG_LOOK, PG_SETUP, PG_TOUCH, PG_MIDI, PG_EASE, NPAGES };
#define NIL 0xFFu
static const struct { const char *name; uint8_t btn, id[4]; const char *what; } PAGE[NPAGES] = {
    [PG_HOME] = {"AE FM1", B_HOME, {LP_CONDITION, LP_RAIL, LP_BIAS, LP_PROXIMITY}, "How worn, how starved, how bruised, how crowded."},
    [PG_OSC1] = {"OSCILLATORS", B_EDIT, {LP_WAVE1, LP_WAVE2, LP_MIX, LP_DETUNE}, "EDIT again for more."},
    [PG_OSC2] = {"OSCILLATORS", B_EDIT, {LP_SEMI, LP_PW, LP_SUB, LP_NOISE}, "EDIT again for more."},
    [PG_OSC3] = {"OSCILLATORS", B_EDIT, {LP_OSC_LEVEL, LP_WAVE_LEVELS, LP_SYNC, LP_START}, "EDIT again: the first page."},
    [PG_FILTER] = {"FILTER", B_ENV, {LP_CUTOFF, LP_RES, LP_ENV_AMT, LP_DRIVE}, "ENV again for more."},
    [PG_FILTER2] = {"FILTER", B_ENV, {LP_KEYTRACK, LP_SLOPE, LP_RES_COMP, LP_BIAS}, "ENV again: its envelope."},
    [PG_FENV] = {"FILTER ENVELOPE", B_ENV, {LP_FLT_A, LP_FLT_D, LP_FLT_S, LP_FLT_R}, "ENV again: the amp's."},
    [PG_AENV] = {"AMP ENVELOPE", B_ENV, {LP_AMP_A, LP_AMP_D, LP_AMP_S, LP_AMP_R}, "ENV again: the filter."},
    [PG_LFO] = {"LFO", B_LFO, {LP_LFO_RATE, LP_LFO_DEPTH, LP_LFO_DEST, NIL}, "A slow wave that moves something else."},
    [PG_VOICE] = {"VOICES", B_SEQ, {LP_PLAY, LP_VOICE_ORDER, LP_GLIDE, LP_LEVEL}, "Which voice a note takes decides its neighbors. SEQ again for more."},
    [PG_VOICE2] = {"VOICES", B_SEQ, {LP_START, LP_VEL, NIL, NIL}, "How each note begins. SEQ again: back."},
    [PG_FX1] = {"CHORUS AND DELAY", B_FX, {LP_CHORUS, LP_DLY_TIME, LP_DLY_FB, LP_DLY_MIX}, "FX again: the reverb."},
    [PG_FX2] = {"REVERB", B_FX, {LP_REV_SIZE, LP_REV_MIX, NIL, NIL}, "FX again: chorus and delay."},
    [PG_BOARD] = {"THE BOARD", B_GLO, {LP_BOARD, LP_PROXIMITY, LP_VOICE_ORDER, LP_CHIP_HEAT}, "Where the parts sit. GLO again: the supply."},
    [PG_SUPPLY] = {"SUPPLY AND DRIFT", B_GLO, {LP_RAIL_MODE, LP_HUM, LP_DRIFT_MODE, LP_RAIL}, "GLO again: the load."},
#define G(k) (LP_N + (k))
    [PG_ARP] = {"ARPEGGIO", B_ARP, {G(GA_PAT), G(GA_RATE), G(GA_OCT), G(GA_GATE)}, "PLAY starts it. Hold a chord. ALGORITHM is the tempo."},
    [PG_CHORDS] = {"CHORDS", B_ARP, {G(GC_PROG), G(GC_VOICE), G(GC_RHY), G(GC_KEY)}, "PLAY starts it. A key sets the key. ALGORITHM is the tempo."},
    [PG_EUCLID] = {"EUCLID", B_ARP, {G(GE_STEPS), G(GE_HITS), G(GE_ROT), G(GE_RATE)}, "PLAY starts it. Hold a chord. ALGORITHM is the tempo."},
    [PG_TURING] = {"TURING", B_ARP, {G(GT_LEN), G(GT_CHANGE), G(GT_RANGE), G(GT_RATE)}, "PLAY starts it. A key moves it. ALGORITHM is the tempo."},
    [PG_LOOK] = {"SETTINGS", B_GLO, {S(S_THEME), S(S_LARGE), S(S_LOWMO), S(S_GLOW)}, "How the FM-1 looks. SEL + GLO comes straight here."},
    [PG_SETUP] = {"SETTINGS", B_GLO, {S(S_TUNE), S(S_SCREEN), S(S_HOLD), NIL}, "Kept when you switch off. GLO again: your touch."},
    [PG_TOUCH] = {"TOUCH", B_GLO, {S(S_TOUCH), NIL, NIL, NIL}, "Louder and brighter the harder you press. REC: teach it your touch. GLO: MIDI."},
    [PG_MIDI] = {"MIDI", B_GLO, {S(S_CH), S(S_BEND), S(S_WHEEL), S(S_CLOCK)}, "Bend, mod wheel, pedal and clock, from a keyboard or a computer. GLO: comfort."},
    [PG_EASE] = {"COMFORT", B_GLO, {S(S_CUES), S(S_EARS), S(S_REST), NIL}, "For ears, and for hands without eyes. GLO: the board."},
    [PG_HOLD] = {"HOLD", B_ARP, {NIL, NIL, NIL, NIL}, "PLAY holds your last chord, so both hands are free for the knobs."},
    [PG_LOAD] = {"LOAD", B_GLO, {NIL, NIL, NIL, NIL}, "Pick STRESS TEST, then PLAY: six notes held. REC restarts the peak. GLO: settings."},
};
/* a button's pages: which this is, of how many */
static uint32_t page_of(uint32_t pg, uint32_t *of)
{
    uint32_t i, at = 0;
    for (i = 0, *of = 0; i < NPAGES; i++)
        if (PAGE[i].btn == PAGE[pg].btn)
            at += i <= pg, ++*of;
    return at;
}
static int slow_filter(void)             /* a quick amp attack, hidden by the filter's own slow one */
{
    return eng.p[LP_AMP_A] < 16 && eng.p[LP_FLT_A] > 24 && eng.p[LP_ENV_AMT] > 6 && eng.p[LP_CUTOFF] < 100;
}
#define BIG_MS 1500u
static uint32_t hold_ms(void) { return SET_V(S_HOLD) == 0 ? 350u : SET_V(S_HOLD) == 1 ? 600u : 1000u; }
static struct {
    uint8_t page, redraw, saving, to, touched, glo_used, zoom;
    char nm[16];                         /* the name being given, on the save screen; its cursor; the keys type; untouched yet */
    uint8_t nm_at, nm_type, nm_new;
    uint32_t typed;                      /* keys down that typed */
    uint32_t played, still, rest_at;     /* EAR BREAK: ms of notes, of quiet since, the last look */
    uint8_t vel;                         /* the last key's, 0 none yet */
    uint32_t peak, late0;                /* the LOAD page's */
    uint32_t big_until, glo_at, keys, btn, msg_until, drawn;
    char msg[2][28], tag[4];
    uint8_t sh, latch, sel_used;         /* SEL: held or latched; latched by a double tap; pressed with something since */
    uint32_t sel_at;
    uint32_t lit, on;                    /* the lights as they are, for the computer */
    uint32_t vbtn, vbtn_until;           /* buttons and clicks from the computer (remote.inc) */
    int8_t venc[8];
    int8_t held[NKEYS];
    uint8_t held_ch[NKEYS];              /* and the channel each went out on */
} ui;

static void cat(char *d, const char *s)
{
    while (*d)
        d++;
    while ((*d++ = *s++))
        ;
}
static uint32_t length(const char *s) { uint32_t n = 0; while (s[n]) n++; return n; }   /* (the FM-1's C library has neither) */
static int is_empty(void) { return name[0] == 'E' && name[1] == 'M' && name[2] == 'P' && name[3] == 'T' && name[4] == 'Y' && !name[5]; }
static void num(int32_t v, char *t)
{
    char b[12];
    uint32_t u = (uint32_t)(v < 0 ? -v : v), n = 0;
    if (v < 0)
        *t++ = '-';
    do
        b[n++] = (char)('0' + u % 10u);
    while (u /= 10u);
    while (n)
        *t++ = b[--n];
    *t = 0;
}
static void value_text(uint32_t id, int32_t v, char *t)       /* 24 bytes */
{
    const char *c = ctl(id)->choices;
    uint32_t n = 0;
    if (id == LP_WAVE1 || id == LP_WAVE2) {      /* a named wave, or how far between two */
        static const char *const W[4] = {"SINE", "TRI", "SAW", "PULSE"};
        static const int16_t AT[4] = {LW_SINE, LW_TRI, LW_SAW, LW_PULSE};
        for (n = 0; n < 3u && v >= AT[n + 1u]; n++)
            ;
        t[0] = 0, cat(t, W[n]);
        if (v > AT[n]) {
            cat(t, "-"), cat(t, W[n + 1u]), cat(t, " ");
            n = (uint32_t)((v - AT[n]) * 100 / (AT[n + 1u] - AT[n]));
            num((int32_t)n, t + length(t)), cat(t, "%");
        }
        return;
    }
    if (!c) {
        if (id >= LP_N && id < S(0))
            gen_text(id - LP_N, v, t);           /* (its numbers are never below 0; TUNE's are) */
        else
            num(v, t);
        return;
    }
    for (; v > 0 && *c; c++)
        v -= *c == '|';
    while (*c && *c != '|' && n < 23u)
        t[n++] = *c++;
    t[n] = 0;
}
void app_say(const char *a, const char *b)
{
    char t[60] = "";
    ui.msg[0][0] = ui.msg[1][0] = 0;
    for (uint32_t i = 0; i < 27u && a[i]; i++)
        ui.msg[0][i] = a[i], ui.msg[0][i + 1u] = 0;
    for (uint32_t i = 0; i < 27u && b[i]; i++)
        ui.msg[1][i] = b[i], ui.msg[1][i + 1u] = 0;
    ui.msg_until = plat_ms() + 1600u;
    ui.redraw = 1;
    cat(t, ui.msg[0]), cat(t, " "), cat(t, ui.msg[1]);
    ann_say(t, 0, ANN_NOW);
}
static void say_page(void)
{
    char t[96] = "", v[24];
    uint32_t k, of;
    const uint32_t at = page_of(ui.page, &of);
    cat(t, PAGE[ui.page].name);
    if (of > 1u)
        cat(t, " "), num((int32_t)at, v), cat(t, v), cat(t, " OF "), num((int32_t)of, v), cat(t, v);
    for (k = 0; k < 4u; k++)
        if (PAGE[ui.page].id[k] != NIL && length(t) < 60u) {
            value_text(PAGE[ui.page].id[k], val(PAGE[ui.page].id[k]), v);
            cat(t, ". "), cat(t, ctl(PAGE[ui.page].id[k])->label), cat(t, " "), cat(t, v);
        }
    ann_say(t, 0, ANN_NOW);
}
static int large(void) { return (SET_V(S_LARGE) != 0) != (ui.zoom != 0); }      /* large print: the setting, or while GLO is held; both: the pictures */
/* THE NAME, on the save screen: K1 the place, K2 its letter, K3 clears, K4 lets the keys type: A to Z, then space, with OCT-
 * to take one back. The first letter typed starts the name afresh */
static const char LETTERS[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.&+/'";
#define NAME_N 15
static void name_say(void)
{
    const char c[2] = {ui.nm[ui.nm_at] ? ui.nm[ui.nm_at] : ' ', 0};
    ui.redraw = 1;
    ann_say(c[0] == ' ' ? "SPACE" : c, 0, ANN_NOW);
}
static void name_put(char c)             /* at the cursor, what lies before it filled in */
{
    uint32_t i;
    for (i = 0; i < ui.nm_at; i++)
        if (!ui.nm[i])
            ui.nm[i] = ' ';
    ui.nm[ui.nm_at] = c;
}
static void name_open(void)
{
    copy_name(ui.nm, is_empty() ? "MY SOUND" : name);
    ui.nm_at = 0, ui.nm_type = 0, ui.nm_new = 1;
}
static void name_knob(uint32_t k, int32_t d)
{
    int32_t i;
    switch (k) {
    case 0: ui.nm_at = (uint8_t)clamp(ui.nm_at + d, 0, NAME_N - 1); break;
    case 1:
        for (i = (int32_t)sizeof LETTERS - 2; i && LETTERS[i] != ui.nm[ui.nm_at]; i--) ;
        i = clamp(i + d, 0, (int32_t)sizeof LETTERS - 2);
        name_put(LETTERS[i]), ui.nm_new = 0;
        break;
    case 2: memset(ui.nm, 0, sizeof ui.nm), ui.nm_at = 0; break;
    default: ui.nm_type = d > 0; break;
    }
    if (k < 2u)
        name_say();
    else
        ui.redraw = 1, ann_say(k == 2u ? "CLEARED" : ui.nm_type ? "KEYS TYPE" : "KEYS PLAY", 0, ANN_NOW);
}
static void name_type(uint32_t k)        /* key k of the 27; NKEYS: back one */
{
    if (k >= NKEYS) {
        if (ui.nm_at && (ui.nm_at < NAME_N - 1 || !ui.nm[ui.nm_at]))
            ui.nm_at--;
        ui.nm[ui.nm_at] = 0;
        ui.nm_new = 0;
    } else {
        if (ui.nm_new)
            memset(ui.nm, 0, sizeof ui.nm), ui.nm_at = 0, ui.nm_new = 0;
        name_put(k < 26u ? (char)('A' + k) : ' ');
        name_say();
        ui.nm_at = (uint8_t)clamp(ui.nm_at + 1, 0, NAME_N - 1);
    }
    ui.redraw = 1;
}
static const char *name_done(void)       /* without the spaces round it */
{
    static char t[16];
    uint32_t i = 0, n;
    while (ui.nm[i] == ' ')
        i++;
    copy_name(t, ui.nm + i);
    for (n = 0; t[n]; n++) ;
    while (n && t[n - 1u] == ' ')
        t[--n] = 0;
    return n ? t : "MY SOUND";
}
static void go(uint32_t pg)
{
    if (pg >= PG_ARP && pg <= PG_HOLD)   /* the page shown is what PLAY plays */
        param(G(GEN_MODE), (int32_t)(pg - PG_ARP));
    {
        uint32_t of;
        cue(CUE_PAGE, page_of(pg, &of));
    }
    ui.page = (uint8_t)pg; ui.touched = NIL; ui.big_until = 0; ui.redraw = 1;
    if (large()) {                       /* (its name is not on the page then) */
        uint32_t of;
        char t[8] = "";
        const uint32_t at = page_of(pg, &of);
        if (of > 1u)
            num((int32_t)at, t), cat(t, "/"), num((int32_t)of, t + length(t));
        app_say(PAGE[pg].name, t);
    }
    say_page();
}
static void turn(uint32_t id, int32_t d)
{
    const lossy_param_t *q = ctl(id);
    if (id < LP_N && comparing)
        compare_off(), app_say("B: YOUR EDIT", "TURNED ON");
    char t[60] = "", v[24];
    static uint32_t last;
    const uint32_t now = plat_ms();
    int32_t hi = id == LP_BOARD && eng.p[id] != LBD_CUSTOM ? (int32_t)LOSSY_BOARDS - 1 : q->hi;
    if (!q->choices && q->hi - q->lo > 60)       /* a quick turn goes further */
        d *= now - last < 40u ? 4 : 2;
    last = now;
    if (id == LP_WAVE1 || id == LP_WAVE2) {      /* a turn rests a moment at each named wave on its way */
        static const int16_t AT[2] = {LW_TRI, LW_SAW};
        static uint32_t rest;
        if (now < rest)
            return;
        for (uint32_t i = 0; i < 2u; i++)
            if ((eng.p[id] < AT[i] && eng.p[id] + d >= AT[i]) || (eng.p[id] > AT[i] && eng.p[id] + d <= AT[i]))
                d = AT[i] - eng.p[id], rest = now + 220u;
    }
    {
        const int32_t was = val(id);
        int32_t v1;
        param(id, clamp(was + d, q->lo, hi)), v1 = val(id);
        if (id == S(S_CUES) && v1 != was)
            cue(v1 == 2 ? CUE_PAGE : CUE_MIDDLE, 1);             /* what it sounds like */
        else if (v1 == was && (v1 == q->lo || v1 == hi))
            cue(CUE_END, 0);
        else if (v1 != was && ((!v1 && q->lo < 0) || (id == LP_MIX && v1 == 64) || ((id == LP_WAVE1 || id == LP_WAVE2) && (v1 == LW_TRI || v1 == LW_SAW))))
            cue(CUE_MIDDLE, 0);
    }
    ui.touched = (uint8_t)id;
    ui.big_until = now + BIG_MS;
    ui.redraw = 1;
    value_text(id, val(id), v);
    cat(t, q->label), cat(t, " "), cat(t, v);
    ann_later(t, 0, 120u, now);
}
static void slot_go(uint32_t s)          /* as SELECT does: an edit you leave waits at its sound */
{
    char t[24];
    compare_off();
    if (s == set.slot)
        return;
    if (edited())
        snap(&waits), waits_at = loaded, waiting = 1;
    load(s);
    slot_tag(s, t);
    if (waiting && waits_at == s && loaded == s) {
        unsnap(&waits);
        waiting = 0;                     /* (it is here now: undone by hand, it is gone) */
        app_say(t, "YOUR EDIT IS BACK");
    } else
        app_say(t, name);
}
static void pick_slot(int32_t d) { slot_go((uint32_t)clamp(set.slot + d, 0, (int32_t)NSLOTS - 1)); }
static void reroll(uint32_t seed)
{
    set.old_seed = set.seed;
    set.seed = seed;
    lossy_reseed(&eng, seed);
    save_ask(OBJ_SETTINGS);
}

static void toggle_play(void)
{
    gen.want = gen.want ? 0u : ui.page == PG_LOAD ? 2u : 1u;
}
static void tap(void)                    /* SEL + PLAY, in time: the tempo, from the last taps */
{
    static uint32_t at[4], n;
    const uint32_t now = plat_ms();
    uint32_t bpm = 0;
    char t[16];
    if (gen_tempo(&gen, &eng) > 0.0f) {
        app_say("YOUR COMPUTER", "KEEPS THE TIME");
        return;
    }
    if (n && now - at[(n - 1u) & 3u] > 1600u)
        n = 0;                           /* (a new count) */
    at[n++ & 3u] = now;
    if (n > 1u) {
        const uint32_t k = n < 4u ? n : 4u, first = at[(n - k) & 3u];
        bpm = (60000u * (k - 1u) + (now - first) / 2u) / (now - first ? now - first : 1u);
        param(G(GEN_TEMPO), (int32_t)bpm);
    }
    gen_text(GEN_TEMPO, gen_p[GEN_TEMPO], t);
    app_say(t, bpm ? "KEEP TAPPING" : "TAP AGAIN, IN TIME");
}
static int32_t clicks(uint32_t e)        /* the hand's, and the computer's */
{
    const int32_t d = plat_enc((int)e) + ui.venc[e & 7u];
    ui.venc[e & 7u] = 0;
    if (d)
        sv.touched = plat_ms(), sv.dark_at = 0;
    return d;
}
static void press(uint32_t b, int sh)
{
    uint32_t i, first = NPAGES;
    char t[8], t2[24];
    switch (b) {
    case B_SEL: return;
    case B_OCTDN: case B_OCTUP:
        if (ui.saving && ui.nm_type) {
            if (b == B_OCTDN)
                name_type(NKEYS);
            return;
        }
        set.octave = (int8_t)clamp(set.octave + (b == B_OCTUP ? 1 : -1), -2, 2);
        save_ask(OBJ_SETTINGS);
        cue(!set.octave ? CUE_MIDDLE : CUE_END, 0);
        num(set.octave, t);
        app_say("OCTAVE", t);
        return;
    case B_PLAY:
        if (sh) {
            tap();
        } else {
            toggle_play();
            value_text(G(GEN_MODE), gen_p[GEN_MODE], t2);
            app_say(gen.want ? "PLAYING" : "STOPPED", !gen.want ? "" : gen.want == 2u ? "SIX NOTES HELD" : t2);
        }
        return;
    case B_REC:
        if (ui.page == PG_TOUCH && !sh) {
            touch_teach();
            return;
        }
        if (ui.page == PG_LOAD && !sh && !heat_stays()) {       /* (it says TUNE IT: then REC does) */
            ui.peak = 0, ui.late0 = late, ui.redraw = 1;
            return;
        }
        if (ui.page == PG_LOAD && sh) {  /* (with SEL) CHIP HEAT's optimum, from the beginning */
            set.warm = 0, eng.chip_ref = 0.0f, lossy_chip_heat(&eng, 0.0f), save_ask(OBJ_SETTINGS);
            app_say("LEARNING THE HEAT", "15 MINUTES, THEN KEPT");
            return;
        }
        if (sh) {
            reroll(set.seed * 1664525u + 1013904223u + plat_ms());
            app_say("REROLLED", "NEW PARTS");
        } else {
            lossy_tune(&eng);
            app_say("TUNED", "DRIFTING AGAIN SOON");
        }
        return;
    case B_SAVE:
        if (sh) {                        /* the parts before the last REROLL */
            reroll(set.old_seed);
            app_say("PARTS", "AS BEFORE");
        } else if (!ui.saving) {
            ui.saving = 1;
            ui.to = set.slot >= NSOUNDS ? (uint8_t)(set.slot - NSOUNDS) : 0u;
            for (i = 0; set.slot < NSOUNDS && i < NUSER; i++)
                if (!user_ok(i)) {
                    ui.to = (uint8_t)i;
                    break;
                }
            name_open();
            ui.redraw = 1;
            ann_say("SAVE. SELECT A PLACE, KNOBS 1 AND 2 THE NAME, THEN SAVE AGAIN", 0, ANN_NOW);
        } else {
            ui.saving = 0;
            save_to(ui.to, name_done());
            app_say("KEPT", "SAVED ONCE IT IS SILENT");
        }
        return;
    case B_FX:
        if (!sh)
            goto page;
        if (comparing) {
            compare_off();
            app_say("B: YOUR EDIT", "SEL + FX SWITCHES");
        } else if (edited()) {
            snap(&mine);
            unsnap(&kept_);
            comparing = 1;
            app_say("A: AS SAVED", "SEL + FX SWITCHES");
        } else
            app_say("NOTHING TO COMPARE", "NO EDIT YET"), cue(CUE_NO, 0);
        return;
    case B_SEQ:
        if (!sh)
            goto page;
        compare_off();
        param(LP_PLAY, eng.p[LP_PLAY] < 2 ? eng.p[LP_PLAY] + 1 : 0);
        value_text(LP_PLAY, eng.p[LP_PLAY], t2);
        app_say("PLAY", t2);
        return;
    case B_HOME:
        if (!sh)
            goto page;
        ui.latch = 0;
        app_panic();
        app_say("SILENCE", "EVERY NOTE LET GO");
        return;
    case B_GLO:
        if (sh) {
            go(PG_LOOK);
            return;
        }
        /* fall through */
    default:
    page:
        if (ui.saving) {
            ui.saving = 0;
            app_say("NOT SAVED", "");
        }
        for (i = 0; i < NPAGES; i++) {   /* its next page */
            if (PAGE[i].btn != b)
                continue;
            if (first == NPAGES)
                first = i;
            if (PAGE[ui.page].btn == b && i > ui.page) {
                go(i);
                return;
            }
        }
        if (first < NPAGES)              /* (ARP: the pattern shown last) */
            go(first == PG_ARP && PAGE[ui.page].btn != B_ARP ? (uint32_t)PG_ARP + gen_p[GEN_MODE] : first);
    }
}

/* TOUCH: how hard the keys are pressed (fm1-base's lib/touch.c, off CTL-1 and MONK-1). Its own scale is one for everyone, and
 * ordinary playing takes up the middle third of it. So here it is only the ruler, set wider than anyone's hand and even
 * along its length (on the lower 20 keys the log of the pill's resistance, on the top 7 the probe's rise); what counts is
 * where the press lies between this player's soft and hard, as taught (REC on the TOUCH page), else between those of the 830
 * presses the base's author measured. */
static const uint8_t SOFT0[2] = {22, 45}, HARD0[2] = {70, 105};
#define TEACH_N 8u
#define TEACH_GAP 10                     /* the least between soft and hard, on the ruler */
#define TOP7 20u                         /* the first of the top 7 keys. On the one FM-1 measured they read lower toward the edge: struck
                                          * hard, F 123, F# 102, G 89. So each has its own ends */
/* the lesson: on 1 soft, 2 hard. The first note says which keys it is for. Lower: 8 presses of each, n counts, v keeps them.
 * Top: each key twice, c[key] counts, v[..][key] the mean of two (soft) or the harder (hard) */
static struct { uint8_t on, top, n, c[7], v[2][TEACH_N], raw, key; } teach;
static void touch_ruler(void)
{
    sn_cfg.d_floor = 430, sn_cfg.d_ceil = 1000, sn_cfg.d_curve = 100;
    sn_cfg.t_lo = 18, sn_cfg.t_hi = 48, sn_cfg.t_curve = 100;
    sense_cal_reset();
}
static int own7(uint32_t k) { return k >= TOP7 && set.hard7[k - TOP7]; }
static int32_t soft_of(uint32_t k) { const uint32_t row = k >= TOP7; return own7(k) ? set.soft7[k - TOP7] : set.hard[row] ? set.soft[row] : SOFT0[row]; }
static int32_t hard_of(uint32_t k) { const uint32_t row = k >= TOP7; return own7(k) ? set.hard7[k - TOP7] : set.hard[row] ? set.hard[row] : HARD0[row]; }
static uint32_t touch_scaled(uint32_t raw, uint32_t k)        /* 12 at soft, 115 at hard, and a little beyond either */
{
    static const float BEND[4] = {1.0f, 0.65f, 1.0f, 1.5f};
    const float x = ((float)raw - (float)soft_of(k)) / (float)(hard_of(k) - soft_of(k));
    return (uint32_t)(1.0f + 126.0f * fm_powf(fm_clampf(0.09f + 0.82f * x, 0.0001f, 1.0f), BEND[SET_V(S_TOUCH) & 3]) + 0.5f);
}
static uint32_t middle(uint8_t *v, uint32_t n)        /* the median; v is put in order */
{
    uint32_t i, k;
    for (i = 1; i < n; i++)
        for (k = i; k && v[k] < v[k - 1u]; k--) {
            const uint8_t t = v[k];
            v[k] = v[k - 1u], v[k - 1u] = t;
        }
    return v[n / 2u];
}
static void touch_teach(void)            /* REC on the TOUCH page; REC again leaves it as it was */
{
    if (teach.on) {
        teach.on = 0;
        app_say("AS IT WAS", "");
        return;
    }
    if (!SET_V(S_TOUCH))
        param(S(S_TOUCH), 2);
    memset(&teach, 0, sizeof teach);
    teach.on = 1;
    app_say("PLAY SOFTLY", "LOWER KEYS, OR THE TOP 7");
}
static void teach_done(void)
{
    const uint32_t top = teach.top, n = top ? 7u : TEACH_N;
    uint32_t i, a, b, ok = 0;
    teach.on = 0;
    if (top)
        for (i = 0; i < 7u; i++) {
            const int fair = teach.v[1][i] >= teach.v[0][i] + TEACH_GAP;      /* (else that key goes with the rest) */
            ok += (uint32_t)fair;
            teach.c[i] = (uint8_t)fair;
        }
    a = 0, b = 0;
    if (!top || ok >= 4u) {
        if (top)
            for (i = 0; i < 7u; i++)
                set.soft7[i] = teach.c[i] ? teach.v[0][i] : 0, set.hard7[i] = teach.c[i] ? teach.v[1][i] : 0;
        a = middle(teach.v[0], n), b = middle(teach.v[1], n);
    }
    ok = b >= a + TEACH_GAP;
    if (ok)
        set.soft[top] = (uint8_t)a, set.hard[top] = (uint8_t)b, save_ask(OBJ_SETTINGS);
    cue(ok ? CUE_DONE : CUE_NO, 0);
    app_say(ok ? "LEARNED" : "TOO ALIKE", !ok ? "REC: TRY AGAIN" : top ? "EACH OF THE TOP 7" : "THE LOWER KEYS");
}
static void teach_note(uint32_t k, uint32_t raw)
{
    const uint32_t top = k >= TOP7, hard = teach.on - 1u, i = k - TOP7;
    if (teach.on == 1u && !teach.n)
        teach.top = (uint8_t)top;
    if (top != teach.top)
        return;                          /* (the other keys only sound) */
    if (!top) {
        teach.v[hard][teach.n++] = (uint8_t)raw;
    } else if (teach.c[i] < 2u) {
        const uint32_t was = teach.v[hard][i];
        teach.v[hard][i] = (uint8_t)(!teach.c[i] ? raw : !hard ? (was + raw + 1u) / 2u : raw > was ? raw : was);
        teach.c[i]++, teach.n++;
    }
    if (teach.n < (top ? 14u : TEACH_N))
        return;
    if (hard) {
        teach_done();
        return;
    }
    teach.n = 0, memset(teach.c, 0, sizeof teach.c), teach.on = 2;
    cue(CUE_PAGE, 5), app_say("NOW PLAY HARD", top ? "THE SAME 7, TWICE EACH" : "THE SAME 8 NOTES");
}
static uint32_t key_vel(uint32_t k)      /* key k has just gone down */
{
    const uint32_t raw = k >= TOP7 ? touch_vel_contact(k) : touch_vel(k);
    uint32_t v;
    if (!touch_is_on() || !raw)
        return 100u;                     /* off, or this press gave no reading */
    v = touch_scaled(raw, k);
    teach.raw = (uint8_t)raw, teach.key = (uint8_t)k, ui.vel = (uint8_t)v, ui.redraw = 1;
    if (ui.page != PG_TOUCH)
        teach.on = 0;                    /* (gone elsewhere: as it was) */
    if (teach.on)
        teach_note(k, raw);
    return v;
}
static void link_watch(void)             /* a new USB connection: whoever held the wheels is gone */
{
    static uint32_t was;
    const uint32_t now = plat_midi_out_link();
    if (now != was)
        was = now, wheels_home = 1;
}
static uint32_t keys_now(void)           /* the keys, however they are read. TOUCH changes hands only with none down */
{
    const int want = SET_V(S_TOUCH) != 0;
    if (want != touch_is_on() && !plat_keys() && !ui.keys) {
        touch_on(want);
        if (want)
            touch_ruler();
    }
    if (!touch_is_on())
        return plat_keys();
    touch_poll();
    return touch_keys();
}

static void input(void)
{
    const uint32_t now = plat_ms(), keys = keys_now(), btn = plat_buttons() | (now < ui.vbtn_until ? ui.vbtn : 0u);
    uint32_t k;
    int32_t d;
    int sh;
    link_watch();
    if (btn != ui.btn || keys != ui.keys)
        sv.touched = now, sv.dark_at = 0;
    if ((btn & ~ui.btn) >> B_SEL & 1u) {         /* SEL: held, or tapped twice to stay, so one hand is enough */
        if (ui.latch)
            ui.latch = 0, ui.sel_at = 0;
        else if (ui.sel_at && !ui.sel_used && ms_since(now, ui.sel_at) < hold_ms() + 100u)
            ui.latch = 1, app_say("SEL STAYS ON", "TAP IT TO LET GO");
        else
            ui.sel_at = now | 1u, ui.sel_used = 0;
        ui.redraw = 1;
    }
    sh = (btn >> B_SEL & 1u) || ui.latch;
    if (sh != ui.sh)
        ui.sh = (uint8_t)sh, ui.redraw = 1;
    const uint32_t chan = midi_ch ? midi_ch - 1u : 0u;
    for (k = 0; k < NKEYS; k++) {
        const uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            if (ui.saving && ui.nm_type) {
                name_type(k), ui.typed |= bit;
                continue;
            }
            ui.held[k] = (int8_t)clamp(53 + (int32_t)k + 12 * set.octave, 0, 127);
            ui.held_ch[k] = (uint8_t)chan;
            const uint32_t vel = key_vel(k);
            note_in(ui.held[k], (int32_t)vel);
            plat_midi_send(0x09u | (0x90u | chan) << 8 | (uint32_t)ui.held[k] << 16 | vel << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            if (ui.typed & bit) {
                ui.typed &= ~bit;
                continue;
            }
            note_in(ui.held[k], 0);
            plat_midi_send(0x08u | (0x80u | (uint32_t)ui.held_ch[k]) << 8 | (uint32_t)ui.held[k] << 16, TO_USB);
        }
    }
    ui.keys = keys;
    for (k = 0; k < NB; k++) {
        const uint32_t bit = 1u << k;
        if (k == B_GLO)
            continue;
        if ((btn & bit) && !(ui.btn & bit)) {
            ui.sel_used |= k != B_SEL;
            press(k, sh);
        }
    }
    if ((btn & ~ui.btn) >> B_GLO & 1u)   /* GLO: a tap its page, held large print */
        ui.glo_at = now, ui.glo_used = 0;
    if ((btn >> B_GLO & 1u) && !ui.zoom && !sh && ms_since(now, ui.glo_at) >= hold_ms())
        ui.zoom = 1, ui.redraw = 1;
    if ((ui.btn & ~btn) >> B_GLO & 1u) {
        if (!ui.zoom && !ui.glo_used)
            ui.sel_used = 1, press(B_GLO, sh);
        ui.zoom = 0, ui.redraw = 1;
    }
    ui.btn = btn;
    for (k = 0; k < 4u; k++)
        if ((d = clicks(EN_K1 + k)) && ui.saving)
            name_knob(k, d);
        else if (d && PAGE[ui.page].id[k] != NIL)
            turn(PAGE[ui.page].id[k], d), ui.glo_used = 1;
    if ((d = clicks(EN_SELECT))) {
        if (ui.saving)
            ui.to = (uint8_t)clamp(ui.to + d, 0, (int32_t)NUSER - 1), ui.redraw = 1, ann_say(slot_name(NSOUNDS + ui.to), 0, ANN_NOW);
        else
            pick_slot(d);
    }
    if ((d = clicks(EN_PRESET)))
        turn(LP_BOARD, d);
    if ((d = clicks(EN_ALGO)))
        turn(ui.page >= PG_ARP && ui.page <= PG_HOLD ? G(GEN_TEMPO) : LP_VOICE_ORDER, d);
    {
        uint32_t lit = 1u << PAGE[ui.page].btn, on = 0, i;
        lit |= ui.saving || edited() || sv.want >> OBJ_USER & 1u ? 1u << B_SAVE : 0u;       /* something to save, or waiting to be written */
        lit |= ui.latch ? 1u << B_SEL : 0u;
        lit |= set.octave ? 1u << (set.octave > 0 ? B_OCTUP : B_OCTDN) : 0u;     /* the keys are not at middle C: which way */
        for (i = 0; i < LOSSY_VOICES; i++)       /* the keys of what sounds */
            if (eng.v[i].gate && eng.v[i].note >= 0) {
                const int32_t q = eng.v[i].note - 53 - 12 * set.octave;
                on |= q >= 0 && q < NKEYS ? 1u << q : 0u;
            }
        ui.lit = lit | (gen.want ? 1u << B_PLAY : 0u), ui.on = on | keys;
        if (!sv.dark_at) {
            const uint32_t b = ui.lit | btn, play = 1u << B_PLAY;
            plat_lights((b & ~play) | (b & play ? LED_PLAY_GREEN : 0u), ui.on, (1u << NB) - 1u, 0, SET_V(S_GLOW));
        }
    }
}
void app_input_only(void) { input(); }

#include "screen.inc"
#include "remote.inc"

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    uint32_t i;
    if (!strcmp(what, "page")) *got = ui.page;
    else if (!strcmp(what, "slot")) *got = set.slot;
    else if (!strcmp(what, "voices")) *got = (int)lossy_active(&eng);
    else if (!strcmp(what, "playing")) *got = gen.want != 0;
    else if (!strcmp(what, "notes")) *got = (int)gen.notes;
    else if (!strcmp(what, "wordy")) *got = too_wordy();
    else if (!strcmp(what, "faint")) *got = theme_fails(), theme_set((uint32_t)SET_V(S_THEME));
    else if (!strcmp(what, "edited")) *got = edited();
    else if (!strcmp(what, "comparing")) *got = comparing;
    else if (!strcmp(what, "latched")) *got = ui.latch;
    else if (!strcmp(what, "unwritten")) *got = sv.want;
    else if (!strcmp(what, "cue")) *got = (int)cues.last;
    else if (!strcmp(what, "cues")) *got = (int)cues.asked;
    else if (!strcmp(what, "break")) *got = !strcmp(ui.msg[0], "EAR BREAK") && plat_ms() < ui.msg_until;
    else if (!strncmp(what, "name:", 5)) *got = !strcmp(name, what + 5);
    else if (!strcmp(what, "pedal")) *got = gen.pedal;
    else if (!strcmp(what, "bend")) *got = (int)(eng.bend * 100.0f);
    else if (!strcmp(what, "wheel")) *got = (int)(eng.wheel * 127.0f + 0.5f);
    else if (!strcmp(what, "clock")) *got = (int)(gen_tempo(&gen, &eng) + 0.5f);
    else if (!strcmp(what, "velocity")) *got = ui.vel;
    else if (!strcmp(what, "soft")) *got = soft_of(0);
    else if (!strcmp(what, "hard")) *got = hard_of(0);
    else if (!strcmp(what, "soft_g")) *got = soft_of(26);
    else if (!strcmp(what, "hard_g")) *got = hard_of(26);
    else if (!strcmp(what, "hard_f")) *got = hard_of(24);
    else if (!strcmp(what, "taught7")) *got = set.hard7[6] != 0;
    else if (!strcmp(what, "taught")) *got = set.hard[0] != 0;
    else if (!strcmp(what, "touch")) *got = touch_is_on();
    else if (!strcmp(what, "writes")) *got = (int)sv.done;
    else if (!strcmp(what, "octave")) *got = set.octave;
    else if (!strcmp(what, "seed")) *got = (int)(set.seed & 0xFFFFFFu);
    else if (!strcmp(what, "zoom")) *got = ui.zoom;
    else if (!strcmp(what, "tuned")) *got = eng.tuned > 0.9f;
    else if (!strcmp(what, "custom_x")) *got = board.at[0][0];
    else {
        for (i = 0; i < NCTL; i++)       /* any control, by its key */
            if (!strcmp(what, ctl(i)->key)) {
                *got = val(i);
                return 1;
            }
        return 0;
    }
    return 1;
}
#endif
