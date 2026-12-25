/* SPDX-License-Identifier: MPL-2.0 */
/* Lossy from a computer, over USB or in the emulator: every control and the board, described by the firmware itself.
 * Part of app.c, main loop only. SysEx: F0 7D 4C 59 <cmd> .. F7 ("LY"); the answer is cmd | 40. A number :2 is two
 * 7-bit bytes, the high one first; a value is sent + 8192.
 *   01 HELLO           -> proto, params:2, factory, user, "version"
 *   02 DESCRIBE i:2    -> i:2, lo:2 hi:2 def:2, "key" 0 "LABEL" 0 "words" 0 "A|B|C" 0
 *   03 DUMP            -> every value:2
 *   04 SET (i:2 v:2) .. -> i:2 v:2 as they became
 *   05 STATE           -> slot, playing, how, sag, tuned, seed (5 x 7 bits), then a voice: on, level, heat, cents + 64
 *   06 ACT what arg:2  -> what, 0 done; 1 REROLL 2 TUNE 3 the parts before 4 sound arg 5 PLAY 6 how 7 save to U arg 8 silence
 *   07 NAMES           -> every sound's name 0
 *   08 BOARD           -> star, shield, x:2 y:2 a part
 *   09 SET BOARD, as 08's answer -> as 08, and BOARD is CUSTOM
 *   0A MESH            -> a voice: near two, their bleed two, supply + 64, hum; then heat 6 x 6, pull 6 x 6
 *   0B CHIP degrees + 64  (the emulator's stand-in for the sensor)
 *   0C TEXT i:2        -> i:2, its value as the screen writes it 0
 *   7F                 -> not understood */
#define LY_MAX 340u
static uint8_t ly[LY_MAX + 8u];
static uint32_t ly_n;
static void w1(int32_t v) { if (ly_n < LY_MAX) ly[ly_n++] = (uint8_t)clamp(v, 0, 127); }
static void w2(uint32_t v) { w1((int32_t)(v >> 7 & 127u)), w1((int32_t)(v & 127u)); }
static void ws(const char *s) { for (; *s; s++) w1(*s & 127); w1(0); }
static uint32_t r2(const uint8_t *p) { return (uint32_t)p[0] << 7 | p[1]; }
static int32_t q7(float x) { return (int32_t)(fm_clampf(x, 0.0f, 1.0f) * 127.0f + 0.5f); }
static void w_board(void)
{
    uint32_t i;
    w1(board.star), w1(board.shield);
    for (i = 0; i < LB_PARTS; i++)
        w2(board.at[i][0]), w2(board.at[i][1]);
}
int app_sysex(const uint8_t *p, uint32_t n)
{
    static const uint8_t HEAD[4] = {0xF0, 0x7D, 0x4C, 0x59};
    const lossy_mesh_t *m = &eng.mesh[eng.mesh_at];
    uint32_t i, u, cmd;
    if (n < 4u || p[0] != 0x7Du || p[1] != 0x4Cu || p[2] != 0x59u)
        return 0;
    cmd = p[3], p += 4, n -= 4u;
    memcpy(ly, HEAD, 4);
    ly[4] = (uint8_t)(cmd | 0x40u);
    ly_n = 5;
    switch (cmd) {
    case 1: w1(1), w2(LP_N), w1((int32_t)NSOUNDS), w1((int32_t)NUSER), ws(APP_VERSION); break;
    case 2:
        if (n < 2u || r2(p) >= LP_N)
            goto no;
        i = r2(p);
        w2(i), w2((uint32_t)(LOSSY_PARAM[i].lo + 8192)), w2((uint32_t)(LOSSY_PARAM[i].hi + 8192)), w2((uint32_t)(LOSSY_PARAM[i].def + 8192));
        ws(LOSSY_PARAM[i].key), ws(LOSSY_PARAM[i].label), ws(LOSSY_PARAM[i].what), ws(LOSSY_PARAM[i].choices ? LOSSY_PARAM[i].choices : "");
        break;
    case 3:
        for (i = 0; i < LP_N; i++)
            w2((uint32_t)(eng.p[i] + 8192));
        break;
    case 4:
        for (; n >= 4u; p += 4, n -= 4u) {
            i = r2(p);
            if (i >= LP_N)
                goto no;
            param(i, (int32_t)r2(p + 2) - 8192);
            w2(i), w2((uint32_t)(eng.p[i] + 8192));
        }
        ui.redraw = 1;
        break;
    case 5:
        w1(set.slot), w1(playing), w1(set.how), w1(q7(eng.sag * 0.8f)), w1(q7(eng.tuned));
        for (i = 0; i < 5u; i++)
            w1((int32_t)(set.seed >> (28u - 7u * i) & 127u));
        for (i = 0; i < LOSSY_VOICES; i++) {
            const lossy_voice_t *v = &eng.v[i];
            const float c = v->live && v->inc1 > 0.0f ? 1200.0f * fm_log2f(v->inc1 * SR * (1.0f / 440.0f)) - 100.0f * (v->pitch - 69.0f) : 0.0f;
            w1(v->live), w1(q7(v->aenv)), w1(q7(eng.heat[i])), w1((int32_t)(c + 64.5f));
        }
        break;
    case 6: {
        const uint32_t what = n ? p[0] : 0u, arg = n >= 3u ? r2(p + 1) : 0u;
        int done = 1;
        if (what == 1u) reroll(set.seed * 1664525u + 1013904223u + plat_ms());
        else if (what == 2u) lossy_tune(&eng);
        else if (what == 3u) reroll(old_seed);
        else if (what == 4u && arg < NSLOTS) load(arg);
        else if (what == 5u) playing = !playing;
        else if (what == 6u) playing = 0, set.how = (uint8_t)(arg % 3u);
        else if (what == 7u && arg < NUSER) done = save_to(arg, is_empty() ? "MY SOUND" : name);
        else if (what == 8u) app_panic();
        else done = 0;
        w1((int32_t)what), w1(!done);
        ui.redraw = 1;
        break;
    }
    case 7:
        for (i = 0; i < NSLOTS; i++)
            ws(slot_name(i));
        break;
    case 8: w_board(); break;
    case 9: {
        lossy_board_t b;
        if (n < 2u + 4u * LB_PARTS)
            goto no;
        b.star = p[0] != 0, b.shield = (uint8_t)clamp(p[1], 0, 100);
        for (i = 0; i < LB_PARTS; i++)
            b.at[i][0] = (uint8_t)clamp((int32_t)r2(p + 2u + 4u * i), 0, 250), b.at[i][1] = (uint8_t)clamp((int32_t)r2(p + 4u + 4u * i), 0, 125);
        param(LP_BOARD, LBD_CUSTOM);
        set_board(&b);
        w_board();
        ui.redraw = 1;
        break;
    }
    case 10:
        for (i = 0; i < LOSSY_VOICES; i++)
            w1(m->near[i][0]), w1(m->near[i][1]), w1(q7(m->bleed[i][0])), w1(q7(m->bleed[i][1])), w1((int32_t)(m->rail[i] * 63.0f + 64.0f)), w1(q7(m->hum[i]));
        for (i = 0; i < LOSSY_VOICES; i++)
            for (u = 0; u < LOSSY_VOICES; u++)
                w1(q7(m->heat[i][u]));
        for (i = 0; i < LOSSY_VOICES; i++)
            for (u = 0; u < LOSSY_VOICES; u++)
                w1(q7(m->pull[i][u]));
        break;
    case 12: {
        char t[24];
        if (n < 2u || r2(p) >= LP_N)
            goto no;
        value_text(r2(p), eng.p[r2(p)], t);
        w2(r2(p)), ws(t);
        break;
    }
    case 11: lossy_chip_heat(&eng, n ? (float)p[0] - 64.0f : 0.0f); break;
    default:
    no:
        ly[4] = 0x7Fu, ly_n = 5, w1((int32_t)cmd);
    }
    ly[ly_n++] = 0xF7;
    plat_sysex_send(ly, ly_n);
    return 1;
}
