/* SPDX-License-Identifier: MPL-2.0 */
/* Lossy from a computer, over USB or in the emulator: every control and the board, described by the firmware itself.
 * Part of app.c, main loop only. SysEx: F0 7D 4C 59 <cmd> .. F7 ("LY"); the answer is cmd | 40. A number :2 is two
 * 7-bit bytes, the high one first; a value is sent + 8192.
 *   01 HELLO           -> proto, params:2, factory, user, "version"
 *   02 DESCRIBE i:2    -> i:2, lo:2 hi:2 def:2, "key" 0 "LABEL" 0 "words" 0 "A|B|C" 0
 *   03 DUMP            -> every value:2
 *   04 SET (i:2 v:2) .. -> i:2 v:2 as they became
 *   05 STATE           -> slot, playing, which pattern, sag, tuned, seed (5 x 7 bits), then a voice: on, level, heat, cents + 64
 *   06 ACT what arg:2  -> what, 0 done; 1 REROLL 2 TUNE 3 the parts before 4 sound arg 5 PLAY 6 pattern arg 7 save to U arg 8 silence
 *                         10 sound arg as SELECT does, an edit kept 11 compare
 *   07 NAMES [from:2]  -> from:2, then every sound's name 0 from there, as many as fit
 *   08 BOARD           -> star, shield, x:2 y:2 a part
 *   09 SET BOARD, as 08's answer -> as 08, and BOARD is CUSTOM
 *   0A MESH            -> a voice: near two, their bleed two, supply + 64, hum; then heat 6 x 6, pull 6 x 6
 *   0B CHIP degrees + 64  (the emulator's stand-in for the sensor)
 *   0C TEXT i:2        -> i:2, its value as the screen writes it 0
 *   0D LOAD [1: start the peak and LATE again] -> load, peak, voices, cores, why the second stopped, late:2, gaps:2, MHz:2, stack:2,
 *                         battery % (127 not known), 1 on USB power, notes a pattern has begun:2
 *   0E WHERE           -> page, which, of how many, saving, large print, octave + 64, lit buttons:2, lit keys (4 x 7 bits), the four
 *                         knobs' parameters (7F none), "page" 0, then 1 edited, 2 comparing, 4 SEL latched, 8 an edit waits;
 *                         and what waits to be written, a bit an object
 *   0F PRESS down buttons:2  -> the same (bits, plat.h's B_; let go by itself after 6 s)
 *   10 TURN knob clicks + 64 -> the same (plat.h's EN_)
 *   11 NOTE note velocity (0: let go) -> the same
 *   12 SCREEN          -> what the screen says, in words
 *   13 ABOUT sound     -> a built-in sound's line about itself 0
 *   7F                 -> not understood
 * HELLO's proto is 4 since the patterns and the FM-1's settings (they follow the sound's in 02, 03, 04, 0C) and the end of 0E; 06's save (7) takes a name after arg. */
#define LY_MAX 440u
static uint8_t ly[LY_MAX + 8u];
static uint32_t ly_n;
static void w1(int32_t v) { if (ly_n < LY_MAX) ly[ly_n++] = (uint8_t)clamp(v, 0, 127); }
static void w2(uint32_t v) { w1((int32_t)(v >> 7 & 127u)), w1((int32_t)(v & 127u)); }
static void ws(const char *s) { for (; *s; s++) w1(*s & 127); w1(0); }
static void wt(const char *s) { for (; *s; s++) w1(*s & 127); }      /* (no 0 after it) */
static void wn(uint32_t v) { char t[12]; num((int32_t)v, t); wt(t); }
static void w_screen(void)               /* the same things in the same order as draw() */
{
    const uint32_t now = plat_ms();
    uint32_t k, of;
    const uint32_t at = page_of(ui.page, &of);
    char t[40];
    if (ui.saving)
        slot_tag(NSOUNDS + ui.to, t), wt("SAVE TO "), wt(t), wt(" "), wt(slot_name(NSOUNDS + ui.to)), wt(". NAME: "), wt(ui.nm), wt(". K1 PLACE "), wn(ui.nm_at + 1u), wt(". K2 LETTER "), t[0] = ui.nm[ui.nm_at] > ' ' ? ui.nm[ui.nm_at] : '_', t[1] = 0, wt(t), wt(ui.nm_type ? ". K3 CLEAR. K4 KEYS TYPE" : ". K3 CLEAR. K4 KEYS PLAY");
    else if (now < ui.msg_until)
        wt(ui.msg[0]), wt(" "), wt(ui.msg[1]);
    else
        slot_tag(set.slot, t), wt(t), wt(" "), wt(name);
    wt(". ");
    if (edited())
        wt(comparing ? "A: AS SAVED. " : "EDITED. ");
    if (large())
        wt("LARGE PRINT. ");
    if (ui.sh)
        wt("SEL IS ON. ");
    wt(PAGE[ui.page].name);
    if (of > 1u)
        wt(" "), wn(at), wt("/"), wn(of);
    wt(". ");
    if (ui.page == PG_LOAD) {
        wt("LOAD "), wn(plat_cpu_pct()), wt("%, PEAK "), wn(ui.peak), wt("%, "), wt(two_cores && plat_cpu2_on() ? "2 CORES" : "1 CORE");
        wt(", VOICES "), wn(lossy_active(&eng)), wt(", LATE "), wn(late - ui.late0), wt(", GAPS "), wn(plat_xruns()), wt(". ");
        if (chip.n) {                            /* tenths of a count; the log, minute:sensor */
            wt("CHIP "), wn((uint32_t)chip_now()), wt(" BOARD "), wn((uint32_t)chip.board), wt(" WARM "), wn(set.warm), wt(" "), t[0] = 0, heat_text(t), wt(t), wt(" LOG");
            for (k = 0; k < chip.n; k++)
                wt(" "), wn(CHIP_MIN[k]), wt(":"), wn((uint32_t)chip.t[k]);
            wt(".");
            return;
        }
    }
    if (ui.page == PG_MIDI) {
        const float ext = gen_tempo(&gen, &eng);
        wt("CLOCK ");
        if (ext > 0.0f)
            t[0] = 0, tenths(t, (int32_t)(ext * 10.0f + 0.5f)), wt(t), wt(" BPM");
        else
            wt("NONE");
        wt(", BEND "), wn((uint32_t)(int32_t)(eng.bend * 100.0f)), wt("%, WHEEL "), wn((uint32_t)(eng.wheel * 127.0f + 0.5f)), wt(gen.pedal ? ", PEDAL DOWN. " : ", PEDAL UP. ");
    }
    if (ui.page == PG_TOUCH && teach.on)
        wt(teach.on == 1u ? "LESSON: SOFTLY, " : "LESSON: HARD, "), wn(teach.n), wt(teach.top ? " OF 14, TOP 7. " : " OF 8. ");
    if (ui.page == PG_TOUCH && ui.vel) {     /* the last key: its number (1 to 27), velocity and reading, and the ends learned */
        wt("LAST KEY "), wn(ui.vel), wt(", READ "), wn(teach.raw), wt(", NUMBER "), wn(teach.key + 1u);
        wt(set.hard[0] ? ", LOWER TAUGHT " : ", LOWER "), wn((uint32_t)soft_of(0)), wt("-"), wn((uint32_t)hard_of(0));
        wt(set.hard[1] ? ", TOP TAUGHT" : ", TOP");
        for (k = TOP7; k < 27u; k++)
            wt(" "), wn((uint32_t)soft_of(k)), wt("-"), wn((uint32_t)hard_of(k));
        wt(". ");
    }
    if (now < ui.big_until && ui.touched != NIL)
        value_text(ui.touched, val(ui.touched), t), wt(ctl(ui.touched)->label), wt(" "), wt(t), wt(". ");
    else
        for (k = 0; k < 4u; k++)
            if (PAGE[ui.page].id[k] != NIL)
                value_text(PAGE[ui.page].id[k], val(PAGE[ui.page].id[k]), t), wt("K"), wn(k + 1u), wt(" "),
                wt(ctl(PAGE[ui.page].id[k])->label), wt(" "), wt(t), wt(". ");
    wt(help_line(now));
    if (battery() >= 0)
        wt(plat_battery() == 4 ? " USB POWER." : " BATTERY "), plat_battery() == 4 ? (void)0 : (wn((uint32_t)battery()), wt("%."));
}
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
    case 1: w1(4), w2(NCTL), w1((int32_t)NSOUNDS), w1((int32_t)NUSER), ws(APP_VERSION); break;
    case 2:
        if (n < 2u || r2(p) >= NCTL)
            goto no;
        i = r2(p);
        w2(i), w2((uint32_t)(ctl(i)->lo + 8192)), w2((uint32_t)(ctl(i)->hi + 8192)), w2((uint32_t)(ctl(i)->def + 8192));
        ws(ctl(i)->key), ws(ctl(i)->label), ws(ctl(i)->what), ws(ctl(i)->choices ? ctl(i)->choices : "");
        break;
    case 3:
        for (i = 0; i < NCTL; i++)
            w2((uint32_t)(val(i) + 8192));
        break;
    case 4:
        for (; n >= 4u; p += 4, n -= 4u) {
            i = r2(p);
            if (i >= NCTL)
                goto no;
            if (i < LP_N)
                compare_off();
            param(i, (int32_t)r2(p + 2) - 8192);
            w2(i), w2((uint32_t)(val(i) + 8192));
        }
        ui.redraw = 1;
        break;
    case 5:
        w1(set.slot), w1(gen.want != 0), w1(gen_p[GEN_MODE]), w1(q7(eng.sag * 0.8f)), w1(q7(eng.tuned));
        for (i = 0; i < 5u; i++)
            w1((int32_t)(set.seed >> (28u - 7u * i) & 127u));
        for (i = 0; i < LOSSY_VOICES; i++) {
            const lossy_voice_t *v = &eng.v[i];
            const float c = v->live && v->inc1 > 0.0f ? 1200.0f * fm_log2f(v->inc1 * SR * (1.0f / 440.0f)) - 100.0f * (v->pitch - 69.0f + eng.tune) : 0.0f;
            w1(v->live), w1(q7(v->aenv)), w1(q7(eng.heat[i])), w1((int32_t)(c + 64.5f));
        }
        break;
    case 6: {
        const uint32_t what = n ? p[0] : 0u, arg = n >= 3u ? r2(p + 1) : 0u;
        int done = 1;
        if (what == 1u) reroll(set.seed * 1664525u + 1013904223u + plat_ms());
        else if (what == 2u) lossy_tune(&eng);
        else if (what == 3u) reroll(set.old_seed);
        else if (what == 4u && arg < NSLOTS) load(arg);
        else if (what == 10u && arg < NSLOTS) slot_go(arg);
        else if (what == 11u) press(B_FX, 1);
        else if (what == 5u) toggle_play();
        else if (what == 6u) param(G(GEN_MODE), (int32_t)arg);
        else if (what == 7u && arg < NUSER) {
            char nm[16];
            copy_name(nm, is_empty() ? "MY SOUND" : name);
            if (n > 3u && p[3]) {
                for (i = 0; i < 15u && 3u + i < n; i++)
                    nm[i] = p[3u + i] >= 'a' && p[3u + i] <= 'z' ? (char)(p[3u + i] - 32u) : p[3u + i] < 32u || p[3u + i] > 95u ? ' ' : (char)p[3u + i];
                nm[i] = 0;
            }
            save_to(arg, nm);
        }
        else if (what == 8u) app_panic();
        else done = 0;
        w1((int32_t)what), w1(!done);
        ui.redraw = 1;
        break;
    }
    case 7:
        i = n >= 2u ? r2(p) : 0u;
        w2(i);
        for (; i < NSLOTS && ly_n < LY_MAX - 17u; i++)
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
        compare_off();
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
        if (n < 2u || r2(p) >= NCTL)
            goto no;
        value_text(r2(p), val(r2(p)), t);
        w2(r2(p)), ws(t);
        break;
    }
    case 13:
        if (n && p[0])
            ui.peak = 0, ui.late0 = late;
        w1((int32_t)plat_cpu_pct()), w1((int32_t)ui.peak), w1((int32_t)lossy_active(&eng)), w1(two_cores && plat_cpu2_on() ? 2 : 1), w1(plat_cpu2_gave_up());
        w2(late - ui.late0 < 16383u ? late - ui.late0 : 16383u), w2(plat_xruns() < 16383u ? plat_xruns() : 16383u);
        w2(plat_cpu_khz() / 1000u), w2(plat_cpu2_stack());
        w1(battery() < 0 ? 127 : battery()), w1(plat_battery() == 4), w2(gen.notes & 16383u);
        break;
    case 14:
        i = page_of(ui.page, &u);
        w1(ui.page), w1((int32_t)i), w1((int32_t)u), w1(ui.saving), w1(large()), w1(set.octave + 64), w2(ui.lit);
        for (i = 0; i < 4u; i++)
            w1((int32_t)(ui.on >> (21u - 7u * i) & 127u));
        for (i = 0; i < 4u; i++)
            w1(PAGE[ui.page].id[i] == NIL ? 127 : PAGE[ui.page].id[i]);
        ws(PAGE[ui.page].name);
        w1((edited() ? 1 : 0) | comparing << 1 | ui.latch << 2 | (waiting ? 8 : 0)), w1(sv.want);
        break;
    case 15:
        if (n < 3u || r2(p + 1) >= 1u << NB)
            goto no;
        ui.vbtn = p[0] ? ui.vbtn | r2(p + 1) : ui.vbtn & ~r2(p + 1);
        ui.vbtn_until = plat_ms() + 6000u;
        w1(p[0] != 0), w2(r2(p + 1));
        break;
    case 16:
        if (n < 2u || p[0] > EN_K4)
            goto no;
        ui.venc[p[0]] = (int8_t)clamp(ui.venc[p[0]] + (int32_t)p[1] - 64, -100, 100);
        w1(p[0]), w1(p[1]);
        break;
    case 17:
        if (n < 2u)
            goto no;
        note_in(p[0], p[1]);
        w1(p[0]), w1(p[1]);
        break;
    case 18: w_screen(); break;
    case 19: ws(n && p[0] < NSOUNDS ? SOUNDS[p[0]].about : ""); break;
    case 11: lossy_chip_heat(&eng, n ? (float)p[0] - 64.0f : 0.0f); break;
    default:
    no:
        ly[4] = 0x7Fu, ly_n = 5, w1((int32_t)cmd);
    }
    ly[ly_n++] = 0xF7;
    plat_sysex_send(ly, ly_n);
    return 1;
}
