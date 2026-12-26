/* SPDX-License-Identifier: MPL-2.0 */
/* The screen: 0 the sound's name, 24 the page's picture (118), 142 the four knobs (48), 190 in words. Part of app.c. */
static int measuring;                   /* wrap_text counts its lines and draws none */
static uint32_t wrap_text(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, int32_t lh, uint32_t most, const char *s, uint16_t col)
{
    char line[64];
    uint32_t n = 0, lines = 0;
    while (*s && lines < most) {
        uint32_t m = n, k = 0;
        while (*s == ' ')
            s++;
        if (n)
            line[m++] = ' ';
        for (; s[k] && s[k] != ' ' && m < sizeof line - 1u; k++)
            line[m++] = s[k];
        line[m] = 0;
        if (n && text_w(f, line) > w) {
            line[n] = 0;
            if (!measuring)
                cv_text(x, y + (int32_t)lines * lh, f, line, col);
            lines++;
            n = 0;
            continue;
        }
        n = m, s += k;
    }
    if (n && lines < most) {
        if (!measuring)
            cv_text(x, y + (int32_t)lines * lh, f, line, col);
        lines++;
    }
    return lines;
}
static const struct { const felucca_font_t *f; int32_t lh; } FACE[4] = {{&FONT_L, 34}, {&FONT_M, 26}, {&FONT_S, 18}, {&FONT_XS, 15}};
static int32_t words(int32_t y, int32_t h, uint32_t k, const char *s, uint16_t col)    /* in the largest face they fit in, from face k down; its height */
{
    uint32_t n;
    for (;; k++) {
        measuring = 1, n = wrap_text(0, 0, 228, FACE[k].f, 0, 30, s, 0), measuring = 0;
        if (k == 3u || (int32_t)n * FACE[k].lh <= h)
            break;
    }
    return (int32_t)wrap_text(6, y, 228, FACE[k].f, FACE[k].lh, (uint32_t)(h / FACE[k].lh), s, col) * FACE[k].lh;
}
static int32_t line(int32_t x, int32_t y, int32_t w, uint32_t k, const char *s, uint16_t col)      /* one line, smaller if it must be */
{
    while (k < 3u && text_w(FACE[k].f, s) > w)
        k++;
    return cv_text(x, y, FACE[k].f, s, col);
}
static void centred(int32_t x, int32_t w, int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { cv_text(x + (w - text_w(f, s)) / 2, y, f, s, c); }

static float vz = 1.0f, vx, vy;          /* the view: a crowded board drawn larger, up to 2.4 times */
static int32_t bx(uint32_t i) { return 8 + (int32_t)(((float)board.at[i][0] - vx) * vz * 0.888f); }
static int32_t by(uint32_t i) { return 7 + (int32_t)(((float)board.at[i][1] - vy) * vz * 0.832f); }
static void view(void)
{
    int32_t x0 = 255, y0 = 255, x1 = 0, y1 = 0;
    uint32_t i;
    for (i = 0; i < LB_PARTS; i++) {
        const int32_t x = board.at[i][0], y = clamp(board.at[i][1], 0, 125);
        x0 = x < x0 ? x : x0, x1 = x > x1 ? x : x1, y0 = y < y0 ? y : y0, y1 = y > y1 ? y : y1;
    }
    vz = fm_clampf(fm_minf(250.0f / (float)(x1 - x0 + 1), 122.0f / (float)(y1 - y0 + 1)), 1.0f, 2.4f);
    vx = fm_maxf(0.0f, 0.5f * (float)(x0 + x1) - 125.0f / vz);
    vy = fm_maxf(0.0f, 0.5f * (float)(y0 + y1) - 62.5f / vz);
}
static void v_board(void)                /* parts by voice: round oscillator, wedge filter, square VCA; warm ones glow */
{
    const lossy_mesh_t *m = &eng.mesh[eng.mesh_at];
    const float prox = (float)eng.p[LP_PROXIMITY] * (1.0f / 127.0f);
    uint32_t v, k;
    view();
    for (v = 0; v < LOSSY_VOICES; v++) {
        const uint32_t a = LB_PART(v, LB_VCA);
        const int32_t r = 5 + (int32_t)(fm_minf(eng.heat[v], 1.2f) * 11.0f);
        int32_t i;
        for (i = -r; i <= r; i++) {      /* its warmth */
            const int32_t w = (int32_t)fm_sqrtf((float)(r * r - i * i));
            cv_rect(bx(a) - w, by(a) + i, 2 * w + 1, 1, mix16(C_BLACK, RGB(220, 70, 30), 0.12f + 0.5f * fm_minf(eng.heat[v], 1.0f)));
        }
    }
    for (v = 0; v < LOSSY_VOICES; v++)
        for (k = 0; k < 2u; k++)         /* whose signal reaches whose filter */
            if (m->bleed[v][k] > 0.04f)
                cv_line(bx(LB_PART(m->near[v][k], LB_OSC)), by(LB_PART(m->near[v][k], LB_OSC)), bx(LB_PART(v, LB_FILT)), by(LB_PART(v, LB_FILT)),
                        mix16(C_BLACK, C_WHITE, 0.12f + 0.75f * prox * m->bleed[v][k]));
    cv_rect(bx(LB_PSU) - 8, by(LB_PSU) - 6, 17, 13, C_GRAY);
    centred(bx(LB_PSU) - 12, 25, by(LB_PSU) - 7, &FONT_T, "PSU", C_BLACK);
    for (v = 0; v < LOSSY_VOICES; v++) {
        const uint16_t c = eng.v[v].live ? th_v[v] : mix16(C_BLACK, th_v[v], IDLE);
        const int32_t ox = bx(LB_PART(v, LB_OSC)), oy = by(LB_PART(v, LB_OSC)), fx = bx(LB_PART(v, LB_FILT)), fy = by(LB_PART(v, LB_FILT)),
                      ax = bx(LB_PART(v, LB_VCA)), ay = by(LB_PART(v, LB_VCA));
        char t[2] = {(char)('1' + v), 0};
        int32_t i;
        cv_line(ox, oy, fx, fy, mix16(C_BLACK, c, 0.5f)), cv_line(fx, fy, ax, ay, mix16(C_BLACK, c, 0.5f));
        for (i = -5; i <= 5; i++) {
            static const uint8_t W[6] = {5, 5, 5, 4, 3, 1};
            const int32_t w = W[i < 0 ? -i : i];
            cv_rect(ox - w, oy + i, 2 * w + 1, 1, c);
        }
        for (i = 0; i < 8; i++)
            cv_rect(fx - i / 2, fy - 4 + i, i / 2 * 2 + 1, 1, c);
        cv_rect(ax - 3, ay - 3, 7, 7, c);
        centred(ox - 5, 11, oy - 6, &FONT_T, t, C_BLACK);
    }
}
static float wave_at(int32_t w, float p, float pw)     /* as the engine's: w a place on the morph */
{
    const uint32_t k = w >= LW_SAW ? 2u : w >= LW_TRI ? 1u : 0u;
    const float m = (float)(w - (k == 2u ? LW_SAW : k ? LW_TRI : LW_SINE)) * (k == 1u ? 1.0f / 43.0f : 1.0f / 42.0f);
    float q, tri, a, b;
    p -= fm_floorf(p);
    q = p + 0.75f;
    tri = 1.0f - 4.0f * fm_fabsf(q - fm_floorf(q) - 0.5f);
    a = k == 0u ? -fm_sin_turns(p) : k == 1u ? tri : 2.0f * p - 1.0f;
    b = k == 0u ? tri : k == 1u ? 2.0f * p - 1.0f : p < pw ? -1.0f : 1.0f;
    return a + m * (b - a);
}
static void v_osc(void)
{
    const float mix = (float)eng.p[LP_MIX] * (1.0f / 127.0f), pw = 0.5f + 0.45f * (float)eng.p[LP_PW] * (1.0f / 127.0f), sub = 0.8f * (float)eng.p[LP_SUB] * (1.0f / 127.0f);
    const float r = fm_exp2f((float)eng.p[LP_SEMI] * (1.0f / 12.0f));
    int32_t i, was = 0;
    cv_rect(6, 59, 228, 1, C_LINE);
    for (i = 0; i < 228; i++) {
        const float t = (float)i * (3.0f / 228.0f);
        const float y = ((1.0f - mix) * wave_at(eng.p[LP_WAVE1], t, pw) + mix * wave_at(eng.p[LP_WAVE2], t * r, pw) + sub * wave_at(LW_PULSE, t * 0.5f, 0.5f)) / (1.0f + sub);
        const int32_t q = 59 - (int32_t)(y * 48.0f);
        if (i)
            cv_line(5 + i, was, 6 + i, q, C_HI), cv_line(5 + i, was + 1, 6 + i, q + 1, C_HI);
        was = q;
    }
}
static void v_filter(void)               /* the ladder's response, 20 Hz to 20 kHz, -36 .. +18 dB */
{
    const float fc = (float)eng.p[LP_CUTOFF] * (9.9657842f / 127.0f), k = (float)eng.p[LP_RES] * (4.2f / 127.0f);
    int32_t i, was = 0;
    cv_rect(6, 40, 228, 1, C_LINE);
    for (i = 0; i < 228; i++) {
        const float w = fm_exp2f((float)i * (9.9657842f / 228.0f) - fc), w2 = w * w;
        const float re = 1.0f - 6.0f * w2 + w2 * w2 + k, im = 4.0f * w - 4.0f * w * w2;
        float num2 = 1.0f, db;
        int32_t q;
        if (eng.p[LP_SLOPE])
            num2 = (1.0f + w2) * (1.0f + w2);
        db = 3.0103f * (fm_log2f(num2) - fm_log2f(re * re + im * im)) + (eng.p[LP_RES_COMP] ? 6.0206f * fm_log2f(1.0f + 0.45f * k) : 0.0f);
        q = 40 - (int32_t)(fm_clampf(db, -40.0f, 20.0f) * 1.9f);
        if (i)
            cv_line(5 + i, was, 6 + i, q, C_HI), cv_line(5 + i, was + 1, 6 + i, q + 1, C_HI);
        was = q;
    }
}
static void v_env(uint32_t a)
{
    const float A = (float)eng.p[a] * (56.0f / 127.0f), D = (float)eng.p[a + 1u] * (56.0f / 127.0f), S = (float)eng.p[a + 2u] * (1.0f / 127.0f), R = (float)eng.p[a + 3u] * (56.0f / 127.0f);
    int32_t i, was = 110;
    float lv = 0.0f;
    for (i = 0; i < 226; i++) {
        const float x = (float)i;
        float y;
        if (x < A)
            y = 1.2f * (1.0f - fm_expf(-1.79f * x / fm_maxf(A, 1.0f))), lv = y;
        else if (x < A + D + 56.0f)
            y = S + (1.0f - S) * fm_expf(-4.6f * (x - A) / fm_maxf(D, 1.0f)), lv = y;
        else
            y = lv * fm_expf(-4.6f * (x - A - D - 56.0f) / fm_maxf(R, 1.0f));

        {
            const int32_t q = 110 - (int32_t)(fm_minf(y, 1.0f) * 98.0f);
            if (i)
                cv_line(6 + i, was, 7 + i, q, C_HI), cv_line(6 + i, was + 1, 7 + i, q + 1, C_HI);
            was = q;
        }
    }
    cv_rect(6, 112, 228, 1, C_LINE);
}
static void v_voices(void)               /* each voice: how loud, how warm, how far out of tune */
{
    uint32_t v;
    for (v = 0; v < LOSSY_VOICES; v++) {
        const int32_t y = 4 + (int32_t)v * 19, w = (int32_t)(fm_clampf(eng.v[v].aenv, 0.0f, 1.0f) * 116.0f);
        char t[2] = {(char)('1' + v), 0};
        cv_text(8, y, &FONT_XS, t, th_v[v]);
        cv_rect(24, y + 5, 116, 6, C_LINE);
        cv_rect(24, y + 5, w, 6, th_v[v]);
        cv_rect(190, y + 1, 1, 13, C_DIM);
        if (eng.v[v].live && eng.v[v].note >= 0) {
            const float c = 1200.0f * fm_log2f(eng.v[v].inc1 * SR * (1.0f / 440.0f)) - 100.0f * (eng.v[v].pitch - 69.0f);
            cv_rect(188 + (int32_t)fm_clampf(c * 2.0f, -40.0f, 40.0f), y + 3, 5, 9, th_v[v]);
        }
    }
}
/* CHIP HEAT: the chip's own sensor (tools/patches/chip-temp.patch), in tenths of a count. It climbs about 25 counts from cold and
 * settles in some 15 minutes. Where it settles is this FM-1's own (and its room's), so it is learned: on for 10 minutes and
 * moved by under a count in 4. Until the first time CHIP HEAT is told nothing. A count is taken as 0.4 "degrees": a cold
 * start is then 10, which at full CONDITION puts the voices some 16 cents sharp and 20 apart (chosen by the sound; the real degrees are
 * not known). It is learned once and then stays, so that the room matters: in a cold one the FM-1 may settle short of it and
 * stay sharp, in a hot one go past it and lean flat, until REC tunes it. Within ZONE of it, it is in tune: that is how much
 * the settled reading varied over an evening. SEL + REC on the LOAD page learns it again.
 *
 * The chip itself is most of the way there in a minute. In an instrument the board and the case follow far more slowly, so
 * what CHIP HEAT is told is not the chip but a board warmed by it: it starts at the first reading (after an hour off, chip
 * and board are the room's; after a short stop both are still warm) and follows with a time constant of 10 minutes. So the
 * temperature at the start decides how far out it is and how long it takes: from cold some 25 minutes. */
#define BOARD_S 600.0f
#define ZONE 20.0f
#define CHIP_N 16u
static const uint8_t CHIP_MIN[CHIP_N] = {0, 1, 2, 3, 4, 6, 8, 10, 13, 16, 20, 25, 30, 40, 50, 60};
static struct { int16_t t[CHIP_N]; int32_t past; uint32_t n, t0, past_at, told; float board; } chip;
static int32_t chip_now(void) { const int32_t v = plat_chip_raw(); return v < 0 ? -1 : (v * 10 + 16) / 32; }
static float chip_off(float c)           /* tenths of a count outside the zone: under 0 cold, over 0 hot, 0 in tune */
{
    const float d = c - (float)set.warm;
    return d > ZONE ? d - ZONE : d < -ZONE ? d + ZONE : 0.0f;
}
static void chip_step(uint32_t now)
{
    const int32_t a = chip_now();
    int32_t d;
    if (a <= 0 || a >= 10230)            /* not read, or no sensor */
        return;
    if (!chip.n)
        chip.t0 = chip.past_at = now, chip.past = a, chip.told = now - 1000u, chip.board = (float)a;
    if (chip.n < CHIP_N && now - chip.t0 >= CHIP_MIN[chip.n] * 60000u)
        chip.t[chip.n++] = (int16_t)a;
    if (now - chip.told < 1000u)
        return;
    chip.board += ((float)a - chip.board) * fm_minf((float)(now - chip.told) * (0.001f / BOARD_S), 1.0f);
    chip.told = now;
    if (now - chip.past_at >= 240000u) {
        d = a - chip.past;
        if (now - chip.t0 >= 600000u && d < 10 && d > -10 && !set.warm)
            set.warm = (uint16_t)a, save_ask(OBJ_SETTINGS);
        chip.past = a, chip.past_at = now;
    }
    if (set.warm)
        lossy_chip_heat(&eng, 0.04f * chip_off(chip.board));
}
/* where it stands. Within the first 15 minutes the chip is taken to be on its way to the optimum; after that it is where it
 * is, and a board that will not reach the zone is said to stay out. */
enum { HEAT_LEARN, HEAT_IN, HEAT_COLD, HEAT_HOT, HEAT_STAYS_COLD, HEAT_STAYS_HOT, HEAT_TUNED };
static uint32_t chip_state(uint32_t *min)
{
    const float goal = plat_ms() - chip.t0 < 900000u ? (float)set.warm : (float)chip_now(), off = chip_off(chip.board);
    float b = chip.board;
    uint32_t m;
    *min = 0;
    if (!set.warm)
        return HEAT_LEARN;
    if (eng.chip_ref > 0.1f || eng.chip_ref < -0.1f)
        return HEAT_TUNED;
    if (off == 0.0f)
        return HEAT_IN;
    for (m = 0; m < 60u && chip_off(b) != 0.0f; m++)
        b += (goal - b) * 0.095f;
    if (m >= 60u)
        return off < 0.0f ? HEAT_STAYS_COLD : HEAT_STAYS_HOT;
    *min = m;
    return off < 0.0f ? HEAT_COLD : HEAT_HOT;
}
static int heat_stays(void) { uint32_t m; const uint32_t s = chip_state(&m); return s == HEAT_STAYS_COLD || s == HEAT_STAYS_HOT; }
static void tenths(char *t, int32_t v)
{
    char n[12];
    num(v / 10, n), cat(t, n), cat(t, "."), num(v % 10, n), cat(t, n);
}
static void heat_text(char *t)
{
    static const char *const T[] = {"LEARNING: 15 MINUTES", "HEAT: IN TUNE", "COLD: IN TUNE IN ", "HOT: IN TUNE IN ", "STAYS COLD: TUNE IT", "STAYS HOT: TUNE IT", "TUNED BY HAND"};
    char n[12];
    uint32_t min;
    cat(t, T[chip_state(&min)]);
    if (min)
        num((int32_t)min, n), cat(t, n), cat(t, " MIN");
}
static void v_load(void)                 /* how hard the FM-1 is working: the number the browser can't give */
{
    char t[40] = "", n[12];
    const uint32_t khz = plat_cpu_khz();
    num((int32_t)plat_cpu_pct(), t), cat(t, "%");
    cv_text(10, 6, &FONT_L, t, C_WHITE);
    t[0] = 0, cat(t, "PEAK "), num((int32_t)ui.peak, n), cat(t, n), cat(t, "%");
    cv_text(110, 14, &FONT_M, t, ui.peak >= 85u ? th_warn : C_HI);
    t[0] = 0, cat(t, two_cores && plat_cpu2_on() ? "2 CORES" : "1 CORE");
    if (two_cores && !plat_cpu2_on())
        cat(t, " (SECOND GAVE UP: "), num(plat_cpu2_gave_up(), n), cat(t, n), cat(t, ")");
    cv_text(10, 40, &FONT_S, t, two_cores && plat_cpu2_on() ? C_GRAY : th_warn);
    t[0] = 0, cat(t, "VOICES "), num((int32_t)lossy_active(&eng), n), cat(t, n), cat(t, "   LATE "), num((int32_t)(late - ui.late0), n), cat(t, n);
    cat(t, "   GAPS "), num((int32_t)plat_xruns(), n), cat(t, n);
    cv_text(10, 58, &FONT_S, t, C_GRAY);
    t[0] = 0, cat(t, "CLOCK "), num((int32_t)(khz / 1000u), n), cat(t, khz ? n : "?"), cat(t, " MHZ   STACK 2 "), num((int32_t)plat_cpu2_stack(), n), cat(t, n);
    cv_text(10, 76, &FONT_S, t, C_GRAY);
    t[0] = 0;
    if (chip.n) {
        heat_text(t), cat(t, "   "), tenths(t, set.warm ? (int32_t)chip.board : chip_now());
    } else {
        cat(t, "CHIP SENSOR: NOT READ");
    }
    cv_text(10, 96, &FONT_S, t, C_HI);
}
static void chord_text(int32_t y, uint32_t face)       /* HOLD's: the notes' names, in one line or two */
{
    static const char *const NM[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    int32_t x = 8;
    uint32_t i;
    char t[8];
    for (i = 0; i < gen.nheld; i++) {
        uint32_t k = gen.held[i], o = 0;
        while (k >= 12u)
            k -= 12u, o++;
        t[0] = 0, cat(t, NM[k]), num((int32_t)o - 1, t + length(t));
        if (x + text_w(FACE[face].f, t) > 234)
            x = 8, y += FACE[face].lh + 2;
        x = cv_text(x, y, FACE[face].f, t, C_HI) + 10;
    }
}
static void tempo_text(char *t)          /* the tempo it goes at */
{
    const float ext = gen_tempo(&gen, &eng);
    if (ext > 0.0f)
        t[0] = 0, cat(t, "MIDI "), num((int32_t)(ext + 0.5f), t + 5);
    else
        gen_text(GEN_TEMPO, gen_p[GEN_TEMPO], t);
}
static void v_midi(void)                 /* what is coming in */
{
    const float ext = gen_tempo(&gen, &eng);
    const int32_t b = (int32_t)(eng.bend * 75.0f), w = (int32_t)(eng.wheel * 150.0f);
    char t[24] = "";
    if (ext > 0.0f)
        cat(t, "CLOCK "), tenths(t, (int32_t)(ext * 10.0f + 0.5f)), cat(t, " BPM");
    else
        cat(t, SET_V(S_CLOCK) ? "NO CLOCK" : "ITS OWN CLOCK");
    cv_text(10, 6, &FONT_M, t, ext > 0.0f ? C_WHITE : C_GRAY);
    cv_text(10, 36, &FONT_S, "BEND", C_GRAY), cv_rect(76, 40, 151, 10, C_LINE);
    cv_rect(b < 0 ? 151 + b : 151, 40, b < 0 ? -b : b + 1, 10, C_HI), cv_rect(151, 37, 1, 16, C_GRAY);
    cv_text(10, 58, &FONT_S, "WHEEL", C_GRAY), cv_rect(76, 62, 151, 10, C_LINE), cv_rect(76, 62, w, 10, C_HI);
    cv_text(10, 80, &FONT_S, "PEDAL", C_GRAY), cv_text(76, 80, &FONT_S, gen.pedal ? "DOWN" : "UP", gen.pedal ? C_HI : C_GRAY);
}
static void v_gen(void)                  /* the pattern: what it plays, and where it is now */
{
    const uint8_t *p = gen_p;
    const uint32_t step = gen.step ? gen.step - 1u : 0u;
    const int run = gen.want == 1u, still = SET_V(S_LOWMO);
    uint32_t i, n;
    char t[16];
    tempo_text(t);
    if (ui.page != PG_HOLD)
        cv_text(232 - text_w(&FONT_S, t), 98, &FONT_S, t, C_GRAY);
    cv_text(8, 98, &FONT_S, run ? "PLAYING" : "STOPPED", run ? C_HI : C_GRAY);
    switch (ui.page) {
    case PG_ARP: {                       /* the cycle, high notes high */
        uint8_t l[GEN_LIST], lo = 127, hi = 0;
        n = gen_arp_list(&gen, p, l);
        for (i = 0; i < n; i++)
            lo = l[i] < lo ? l[i] : lo, hi = l[i] > hi ? l[i] : hi;
        for (i = 0; i < n; i++) {
            const int32_t w = 224 / (int32_t)n, g = (w - 1) * (p[GA_GATE] < 16u ? p[GA_GATE] : 16) / 16, y = 80 - (l[i] - lo) * 70 / (hi > lo ? hi - lo : 1);
            const int on = run && !still && (p[GA_PAT] == 3u ? l[i] == gen.last : step % n == i);
            cv_rect(8 + (int32_t)i * w, y, g < 2 ? 2 : g, 7, on ? C_WHITE : C_HI);
        }
        return;
    }
    case PG_CHORDS: {                    /* the progression, then the bar's rhythm */
        const uint32_t wide = gen_prog_len(p) == 12u, bar = run ? (step >> 3) % (wide ? 12u : 4u) : 99u;
        n = wide ? 12u : 4u;
        for (i = 0; i < n; i++) {
            const int32_t w = wide ? 37 : 56, x = 8 + (int32_t)(wide && i >= 6u ? i - 6u : i) * w, y = wide ? 4 + (i >= 6u ? 30 : 0) : 10;
            gen_chord_name(p, i, t);
            cv_rect(x, y, w - 3, wide ? 26 : 44, i == bar ? C_DIM : C_LINE);
            centred(x, w - 3, y + (wide ? 6 : 14), wide ? &FONT_T : &FONT_B, t, i == bar ? C_WHITE : C_HI);
        }
        for (i = 0; i < 8u; i++) {
            const int at = run && !still && (step & 7u) == i;
            cv_rect(8 + (int32_t)i * 28, 74, 24, 14, gen_rhythm_hit(p, i) ? at ? C_WHITE : C_HI : at ? C_GRAY : C_LINE);
        }
        return;
    }
    case PG_EUCLID:
        n = p[GE_STEPS];
        for (i = 0; i < n; i++) {
            const int32_t w = 224 / (int32_t)n, x = 8 + (int32_t)i * w, k = w > 40 ? 40 : w;
            const int hit = gen_euclid_hit(i, n, p[GE_HITS], p[GE_ROT]), at = run && !still && step % n == i;
            cv_rect(x, hit ? 14 : 58, k - 2, hit ? 58 : 14, hit ? at ? C_WHITE : C_HI : at ? C_GRAY : C_LINE);
            if (!(i & 3u))
                cv_rect(x, 80, k - 2, 3, C_DIM);         /* the beats, at four steps each */
        }
        return;
    case PG_TURING:                      /* the loop as it stands, from the note playing now */
        n = p[GT_LEN];
        for (i = 0; i < n; i++) {
            const uint32_t reg = gen.reg, q = reg << i | (reg & ((1u << n) - 1u)) >> (n - i);
            const int32_t w = 224 / (int32_t)n, y = 80 - (gen_turing_note(&gen, p, (uint16_t)q) - gen.root) * 70 / (12 * (p[GT_RANGE] + 1));
            cv_rect(8 + (int32_t)i * w, y, w > 40 ? 38 : w - 2, 7, !i && run && !still ? C_WHITE : C_HI);
        }
        if (!p[GT_CHANGE])
            cv_text(100, 98, &FONT_S, "LOCKED", C_HI);
        return;
    default: chord_text(34, 1);
    }
}
static void v_touch(void)                /* the last key, on this player's own scale */
{
    char t[64] = "", n[12];
    uint32_t i;
    if (teach.on) {
        const int top = teach.top && (teach.n || teach.on == 2u);
        cv_text(10, 8, &FONT_L, teach.on == 1u ? "SOFTLY" : "HARD", C_WHITE);
        num((int32_t)teach.n, t), cat(t, top ? " OF 14" : " OF 8"), cv_text(140, 16, &FONT_M, t, C_HI);
        cv_text(10, 52, &FONT_S, teach.on == 1u && !teach.n ? "START ON THE KEYS TO TEACH" : top ? "EACH OF THE TOP 7, TWICE" : "THE LOWER 20 KEYS", C_GRAY);
        cv_text(10, 70, &FONT_S, "REC: LEAVE IT AS IT WAS", C_GRAY);
        for (i = 0; top && i < 7u; i++) {        /* what each of them still wants: an empty half, or none */
            cv_rect(10 + (int32_t)i * 32, 94, 28, 12, C_LINE);
            cv_rect(10 + (int32_t)i * 32, 94, 14 * teach.c[i], 12, C_HI);
        }
        return;
    }
    if (!SET_V(S_TOUCH)) {
        cv_text(10, 8, &FONT_M, "EVERY NOTE THE SAME", C_WHITE);
        return;
    }
    num(ui.vel, t), cv_text(10, 4, &FONT_L, ui.vel ? t : "PLAY", C_WHITE);
    cv_text(110, 14, &FONT_S, ui.vel < 1u ? "A KEY" : ui.vel < 45u ? "SOFT" : ui.vel < 90u ? "MEDIUM" : "HARD", C_HI);
    cv_rect(10, 46, 220, 12, C_LINE), cv_rect(11, 47, (int32_t)ui.vel * 218 / 127, 10, C_HI);
    t[0] = 0, cat(t, own7(teach.key) ? "THIS KEY'S SOFT " : set.hard[teach.key >= TOP7] ? "YOUR SOFT " : "SOFT "), num(soft_of(teach.key), n), cat(t, n), cat(t, "  HARD "), num(hard_of(teach.key), n), cat(t, n), cat(t, "  THIS "), num(teach.raw, n), cat(t, n);
    cv_text(10, 66, &FONT_XS, t, C_GRAY);
}
static void v_ease(void)
{
    char t[40] = "", n[12];
    cv_text(10, 8, &FONT_S, "PLAYING SO FAR", C_GRAY);
    num((int32_t)(ui.played / 60000u), t), cat(t, " MIN"), cv_text(10, 28, &FONT_L, t, C_WHITE);
    if (SET_V(S_REST)) {
        static const uint8_t MIN[4] = {0, 20, 30, 45};
        t[0] = 0, cat(t, "A BREAK AT "), num(MIN[SET_V(S_REST) & 3], n), cat(t, n), cat(t, " MIN");
        cv_text(10, 74, &FONT_S, t, C_HI);
    }
}
static void v_name(void)                 /* the save screen: the name, a box a letter */
{
    uint32_t i;
    cv_text(8, 6, &FONT_S, "NAME", C_GRAY);
    for (i = 0; i < NAME_N; i++) {
        const int32_t x = 7 + (int32_t)i * 15;
        const char c[2] = {ui.nm[i], 0};
        const int at = i == ui.nm_at;
        cv_rect(x, 32, 14, 26, at ? C_HI : C_LINE);
        if (c[0] > ' ')
            centred(x, 14, 36, &FONT_S, c, at ? C_BLACK : C_WHITE);
    }
    cv_text(8, 72, &FONT_XS, ui.nm_type ? "THE KEYS ARE A TO Z, THEN SPACE" : "K1 AND K2 CHANGE IT", C_GRAY);
    cv_text(8, 92, &FONT_XS, ui.nm_type ? "OCT- TAKES ONE BACK" : "OR K4: TYPE IT ON THE KEYS", C_GRAY);
}
static void v_page(void)
{
    if (ui.saving) {
        v_name();
        return;
    }
    switch (ui.page) {
    case PG_OSC1: case PG_OSC2: case PG_OSC3: v_osc(); break;
    case PG_FILTER: case PG_FILTER2: v_filter(); break;
    case PG_FENV: v_env(LP_FLT_A); break;
    case PG_AENV: v_env(LP_AMP_A); break;
    case PG_VOICE: case PG_VOICE2: case PG_LFO: case PG_SUPPLY: v_voices(); break;
    case PG_LOAD: v_load(); break;
    case PG_TOUCH: v_touch(); break;
    case PG_MIDI: v_midi(); break;
    case PG_EASE: v_ease(); break;
    case PG_ARP: case PG_CHORDS: case PG_EUCLID: case PG_TURING: case PG_HOLD: v_gen(); break;
    case PG_FX1: case PG_FX2:
        wrap_text(12, 14, 216, &FONT_S, 20, 4, ui.page == PG_FX1 ? "The chorus is an old delay chip: dull, a little noisy, its sides not quite alike. Each repeat is darker and thicker."
                                                                 : "The reverb stays clean. Something has to be the room.", C_GRAY);
        break;
    default: v_board();
    }
}
static const struct { uint8_t id; const char *lo, *hi; } ENDS[] = {
    {LP_CONDITION, "MINT", "WORN OUT"}, {LP_RAIL, "FIRM", "STARVED"}, {LP_BIAS, "CLEAN", "BRUISED"}, {LP_PROXIMITY, "ROOMY", "CROWDED"},
    {LP_MIX, "WAVE 1", "WAVE 2"}, {LP_CUTOFF, "DARK", "BRIGHT"}, {LP_RES, "FLAT", "SINGING"}, {LP_DRIVE, "CLEAN", "PUSHED"},
    {LP_AMP_A, "FAST", "SLOW"}, {LP_FLT_A, "FAST", "SLOW"}, {LP_LFO_RATE, "SLOW", "FAST"}, {LP_REV_SIZE, "SMALL", "LARGE"},
    {LP_N + GT_CHANGE, "LOCKED", "UPSIDE DOWN"}, {LP_N + GA_GATE, "SHORT", "OVERLAP"},
};
static void big(uint32_t id, int32_t y, int32_t h)
{
    char t[24];
    value_text(id, val(id), t);
    cv_text(8, y + 2, &FONT_S, ctl(id)->label, C_GRAY);
    cv_text(8, y + h - 34, text_w(&FONT_L, t) < 226 ? &FONT_L : &FONT_M, t, C_WHITE);
    if (!ctl(id)->choices) {
        const int32_t lo = ctl(id)->lo, w = (val(id) - lo) * 130 / (ctl(id)->hi - lo);
        for (uint32_t i = 0; i < sizeof ENDS / sizeof ENDS[0]; i++)
            if (ENDS[i].id == id) {      /* what each end is */
                cv_text(96, y + h - 38, &FONT_XS, ENDS[i].lo, C_GRAY);
                cv_text(228 - text_w(&FONT_XS, ENDS[i].hi), y + h - 38, &FONT_XS, ENDS[i].hi, C_GRAY);
            }
        cv_rect(96, y + h - 20, 132, 8, C_LINE), cv_rect(97, y + h - 19, w, 6, C_HI);
    }
}
/* the name, its first letter one the screen's fonts don't have */
static int32_t the_name(int32_t x, int32_t y, const felucca_font_t *ae, const felucca_font_t *f, uint16_t c)
{
    return cv_text(cv_text(x, y, ae, "A", c), y, f, " FM1", c);
}
void app_splash(void)
{
    const uint16_t paper = RGB(250, 244, 232);
    lcd_fill(0, 0, 240, 240, paper);
    cv_begin(240, 64, paper);
    the_name((240 - text_w(&FONT_AE_L, "A") - text_w(&FONT_L, " FM1")) / 2, 0, &FONT_AE_L, &FONT_L, APP_SPLASH_RGB);
    cv_text((240 - text_w(&FONT_S, APP_VERSION)) / 2, 42, &FONT_S, APP_VERSION, RGB(150, 136, 118));
    cv_blit(0, 92);
}
static const char SEL_DOES[] = "SEL with FX: compare. SEQ: poly, mono. GLO: settings. PLAY: tempo. HOME: silence.";
static const char *help_line(uint32_t now)
{
    if (ui.page == PG_AENV && slow_filter())
        return "The filter still opens slowly and hides this. Press ENV for its ATTACK.";
    if (now < ui.big_until && ui.touched != NIL && ctl(ui.touched)->what[0])
        return ctl(ui.touched)->what;
    if (ui.sh)
        return SEL_DOES;
    return ui.page == PG_HOME && set.slot < NSOUNDS ? SOUNDS[set.slot].about : PAGE[ui.page].what;
}
/* the battery, as Subtract 101 draws it: 501 empty to 591 full; a bolt when USB powers the FM-1. Not read yet: nothing */
static int32_t battery(void)             /* percent, -1 not known */
{
    const int32_t raw = plat_battery_raw(), bars = plat_battery();
    return bars < 0 ? -1 : clamp(raw > 0 ? (raw - 501) * 100 / 90 : bars * 33, 0, 100);
}
static void draw_battery(void)
{
    const int32_t pc = battery();
    if (pc < 0)
        return;
    cv_rect(208, 0, 32, 24, C_BLACK);
    cv_rect(212, 7, 20, 11, C_GRAY);
    cv_rect(213, 8, 18, 9, C_BLACK);
    cv_rect(232, 10, 2, 5, C_GRAY);
    if (plat_battery() == 4) {
        cv_line(224, 9, 219, 13, C_HI);
        cv_line(219, 13, 225, 12, C_HI);
        cv_line(225, 12, 220, 16, C_HI);
    } else if (pc * 16 / 100 > 0)
        cv_rect(214, 9, pc * 16 / 100, 7, pc > 15 ? C_HI : th_warn);
}
#ifdef PLAT_HOST
static int over(const char *s)           /* more than its two lines, or a word too wide */
{
    cv_begin(240, 48, C_BLACK);
    if (wrap_text(8, 0, 226, &FONT_XS, 15, 9, s, C_GRAY) <= 2u)
        return 0;
    printf("  too wordy: %s\n", s);
    return 1;
}
static int too_wordy(void)
{
    int n = 0;
    uint32_t i;
    n += over(SEL_DOES);
    for (i = 0; i < NCTL; i++) n += over(ctl(i)->what);
    for (i = 0; i < NPAGES; i++) n += over(PAGE[i].what);
    for (i = 0; i < NSOUNDS; i++) {
        n += over(SOUNDS[i].about);
        if (length(SOUNDS[i].name) > 15u || text_w(&FONT_B, SOUNDS[i].name) > 164) printf("  too long: %s\n", SOUNDS[i].name), n++;
    }
    return n;
}
#endif
static void page_marks(void)             /* the button's other pages: a dot each, this one filled, and in figures */
{
    uint32_t of, i;
    const uint32_t at = page_of(ui.page, &of);
    char t[4] = {(char)('0' + at), '/', (char)('0' + of), 0};
    int32_t x = 232 - text_w(&FONT_XS, t);
    if (of < 2u)
        return;
    cv_text(x, 0, &FONT_XS, t, C_GRAY);
    x -= 4 + (int32_t)of * 10;
    for (i = 1; i <= of; i++, x += 10) {
        const uint16_t c = i == at ? C_HI : C_DIM;
        cv_rect(x + 1, 4, 5, 7, c), cv_rect(x, 5, 7, 5, c);
        if (i != at)
            cv_rect(x + 2, 6, 3, 3, C_BLACK);
    }
}
/* large print, under the header: 216 rows in three bands. What is being turned, with its words; or the page's four, a row
 * each; or the page in words while SEL is held; or the save */
static void large_row(uint32_t id, int32_t y)
{
    char t[24];
    int32_t w;
    value_text(id, val(id), t);
    line(6, y - 1, 228, 1, ctl(id)->label, C_GRAY);
    w = line(6, y + 21, 228, 0, t, C_WHITE);
    if (!ctl(id)->choices && w < 118)
        cv_rect(118, y + 32, 116, 12, C_LINE), cv_rect(119, y + 33, (val(id) - ctl(id)->lo) * 114 / (ctl(id)->hi - ctl(id)->lo), 10, C_HI);
}
static void large_body(uint32_t now)
{
    char t[24], n[12];
    uint32_t k, of;
    const uint32_t at = page_of(ui.page, &of);
    if (ui.saving) {
        slot_tag(NSOUNDS + ui.to, t);
        line(6, 4, 228, 1, "SAVE TO", C_HI);
        line(6, 34, 228, 0, t, C_WHITE);
        line(100, 40, 130, 2, slot_name(NSOUNDS + ui.to), C_GRAY);
        line(6, 74, 228, 1, ui.nm[0] ? ui.nm : "NO NAME", C_WHITE);
        t[0] = 0, cat(t, "LETTER "), num(ui.nm_at + 1, n), cat(t, n), cat(t, ": ");
        k = (uint32_t)length(t), t[k] = ui.nm[ui.nm_at] > ' ' ? ui.nm[ui.nm_at] : '_', t[k + 1u] = 0;
        line(6, 106, 228, 1, t, C_HI);
        words(140, 74, 2, ui.nm_type ? "The keys type A to Z. OCT- takes one back. SAVE saves it." : "K1 and K2 change the name. SELECT: where. SAVE saves it.", C_GRAY);
        return;
    }
    if (ui.sh) {
        int32_t y;
        t[0] = 0;
        if (of > 1u)
            num((int32_t)at, t), cat(t, "/"), num((int32_t)of, t + length(t));
        y = ui.page == PG_HOME ? the_name(6, 0, &FONT_AE_L, &FONT_L, C_HI) : line(6, 0, 180, 1, PAGE[ui.page].name, C_HI);
        (void)y;
        cv_text(232 - text_w(&FONT_M, t), 0, &FONT_M, t, C_GRAY);
        y = 36 + words(36, 100, 1, ui.page == PG_HOME && set.slot < NSOUNDS ? SOUNDS[set.slot].about : PAGE[ui.page].what, C_WHITE);
        words(y + 8, 208 - y, 1, SEL_DOES, C_GRAY);
        return;
    }
    if (now < ui.big_until && ui.touched != NIL) {
        const uint32_t id = ui.touched;
        const lossy_param_t *q = ctl(id);
        value_text(id, val(id), t);
        line(6, 2, 228, 1, q->label, C_HI);
        line(6, 30, 228, 0, t, C_WHITE);
        if (!q->choices) {
            for (k = 0; k < sizeof ENDS / sizeof ENDS[0]; k++)
                if (ENDS[k].id == id)
                    cv_text(6, 70, &FONT_S, ENDS[k].lo, C_GRAY), cv_text(234 - text_w(&FONT_S, ENDS[k].hi), 70, &FONT_S, ENDS[k].hi, C_GRAY);
            cv_rect(6, 90, 228, 14, C_LINE), cv_rect(7, 91, (val(id) - q->lo) * 226 / (q->hi - q->lo), 12, C_HI);
        }
        words(116, 100, 1, q->what, C_GRAY);
        return;
    }
    if (ui.page == PG_LOAD) {
        num((int32_t)plat_cpu_pct(), t), cat(t, "%"), line(6, 0, 110, 0, t, C_WHITE);
        t[0] = 0, cat(t, "PEAK "), num((int32_t)ui.peak, n), cat(t, n), cat(t, "%"), line(6, 40, 228, 0, t, ui.peak >= 85u ? th_warn : C_HI);
        num((int32_t)lossy_active(&eng), t), cat(t, " VOICES"), line(6, 80, 228, 0, t, C_WHITE);
        line(6, 120, 228, 0, two_cores && plat_cpu2_on() ? "2 CORES" : "1 CORE", two_cores && plat_cpu2_on() ? C_WHITE : th_warn);
        t[0] = 0, cat(t, "LATE "), num((int32_t)(late - ui.late0), n), cat(t, n), cat(t, "  GAPS "), num((int32_t)plat_xruns(), n), cat(t, n);
        line(6, 164, 228, 1, t, C_GRAY);
        return;
    }
    if (ui.page == PG_HOLD) {
        line(6, 2, 228, 1, "HOLD", C_HI);
        chord_text(36, 0);
        line(6, 116, 228, 0, gen.want ? "PLAYING" : "STOPPED", gen.want ? C_HI : C_GRAY);
        words(160, 54, 1, "PLAY holds your last chord.", C_GRAY);
        return;
    }
    for (k = 0; k < 4u; k++)
        if (PAGE[ui.page].id[k] != NIL)
            large_row(PAGE[ui.page].id[k], (int32_t)k * 54);
}
static void draw_large(uint32_t now)
{
    int32_t b;
    for (b = 0; b < 3; b++) {
        cv_begin(240, 72, C_BLACK);
        cv_oy = -72 * b;
        large_body(now);
        cv_oy = 0;
        cv_blit(0, 24 + (uint32_t)b * 72u);
    }
}
static void draw(void)
{
    const uint32_t now = plat_ms();
    char t[28];
    uint32_t k;
    ui.drawn = now;
    cv_begin(240, 24, C_BLACK);
    if (ui.saving && !large()) {
        slot_tag(NSOUNDS + ui.to, t);
        cat(t, "  "), cat(t, slot_name(NSOUNDS + ui.to));
        cv_text(8, 4, &FONT_B, "SAVE TO", C_HI), cv_text(78, 4, &FONT_B, t, C_WHITE);
    } else if (now < ui.msg_until) {
        const int32_t x = cv_text(8, 4, &FONT_B, ui.msg[0], C_HI), w = text_w(&FONT_B, ui.msg[1]);
        cv_text(x + 8, w > 200 - x ? 6 : 4, w > 200 - x ? &FONT_XS : &FONT_B, ui.msg[1], C_WHITE);
    } else {
        const int e = edited();
        const char *const mark = comparing ? "A: SAVED" : "EDITED";
        const int32_t mw = e ? text_w(&FONT_T, mark) + 6 : 0, room = 204 - mw - 42;
        slot_tag(set.slot, t);
        cv_text(8, 4, &FONT_B, t, C_HI);
        if (text_w(&FONT_B, name) <= room)
            cv_text(42, 4, &FONT_B, name, C_WHITE);
        else
            cv_text(42, 6, text_w(&FONT_XS, name) <= room ? &FONT_XS : &FONT_T, name, C_WHITE);
        if (e) {
            cv_rect(206 - mw, 5, mw, 14, C_LINE);
            cv_text(209 - mw, 6, &FONT_T, mark, C_WHITE);
        }
    }
    draw_battery();
    cv_blit(0, 0);
    if (large()) {
        draw_large(now);
        return;
    }
    cv_begin(240, 118, C_BLACK);
    v_page();
    cv_blit(0, 24);
    cv_begin(240, 50, C_BLACK);
    if (ui.saving) {
        static const char *const LAB[4] = {"PLACE", "LETTER", "CLEAR", "KEYS"};
        for (k = 0; k < 4u; k++) {
            const int32_t x = 3 + (int32_t)k * 59;
            cv_rect(x, 0, 57, 48, C_LINE), centred(x, 57, 3, &FONT_XS, LAB[k], C_GRAY);
            if (k == 0u)
                num(ui.nm_at + 1, t);
            else if (k == 1u)
                t[0] = ui.nm[ui.nm_at] > ' ' ? ui.nm[ui.nm_at] : '_', t[1] = 0;
            else
                t[0] = 0, cat(t, k == 2u ? "TURN" : ui.nm_type ? "TYPE" : "PLAY");
            centred(x, 57, k < 2u ? 18 : 22, k < 2u ? &FONT_M : &FONT_S, t, C_WHITE);
        }
    } else if (now < ui.big_until && ui.touched != NIL)
        big(ui.touched, 0, 50);
    else
        for (k = 0; k < 4u; k++) {
            const uint32_t id = PAGE[ui.page].id[k];
            const int32_t x = 3 + (int32_t)k * 59;
            const char *lab;
            if (id == NIL)
                continue;
            lab = ctl(id)->label;
            cv_rect(x, 0, 57, 48, C_LINE);
            centred(x, 57, 3, text_w(&FONT_XS, lab) <= 55 ? &FONT_XS : &FONT_T, lab, C_GRAY);
            value_text(id, val(id), t);
            if (text_w(&FONT_M, t) <= 53)
                centred(x, 57, 18, &FONT_M, t, C_WHITE);
            else if (text_w(&FONT_XS, t) <= 55)
                centred(x, 57, 23, &FONT_XS, t, C_WHITE);
            else
                wrap_text(x + 3, 18, 53, &FONT_T, 12, 2, t, C_WHITE);
        }
    cv_blit(0, 142);
    cv_begin(240, 48, C_BLACK);
    {
        if (ui.saving)
            cv_text(8, 0, &FONT_XS, "SAVE A SOUND", C_HI);
        else if (ui.page == PG_HOME)
            the_name(8, 0, &FONT_AE_XS, &FONT_XS, C_HI);
        else
            cv_text(8, 0, &FONT_XS, PAGE[ui.page].name, C_HI);
        if (!ui.saving)
            page_marks();
        wrap_text(8, 15, 226, &FONT_XS, 15, 2, ui.saving ? "SELECT chooses where. SAVE again keeps it. HOME leaves it." : help_line(now), C_GRAY);
    }
    cv_blit(0, 192);
}
void app_ui_init(void)
{
    theme_set((uint32_t)SET_V(S_THEME));
    screen_speed();
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.touched = NIL;
    ui.redraw = 1;
}
static void rest_tick(uint32_t now)      /* EAR BREAK: time with notes sounding adds up; five quiet minutes are a rest */
{
    static const uint8_t MIN[4] = {0, 20, 30, 45};
    const uint32_t dt = now - ui.rest_at < 1000u ? now - ui.rest_at : 1000u;
    ui.rest_at = now;
    if (lossy_active(&eng))
        ui.played += dt, ui.still = 0;
    else if ((ui.still += dt) >= 300000u)
        ui.played = 0;
    if (SET_V(S_REST) && ui.played >= MIN[SET_V(S_REST) & 3] * 60000u) {
        ui.played = 0;
        app_say("EAR BREAK", "REST YOUR EARS A WHILE");
        ui.msg_until = now + 6000u;
        cue(CUE_PAGE, 1);
    }
}
void app_frame(void)
{
    static uint32_t was;
    const uint32_t now = plat_ms(), busy = (now < ui.big_until) | (uint32_t)(now < ui.msg_until) << 1;
    const int moving = ui.page == PG_HOME || ui.page >= PG_BOARD || ui.page == PG_VOICE || ui.page == PG_VOICE2 || ui.page == PG_LFO;
    input();
    chip_step(now);
    ui.peak = plat_cpu_pct() > ui.peak ? plat_cpu_pct() : ui.peak;
    if (gen.moved)
        gen.moved = 0, ui.redraw = 1, save_ask(OBJ_GEN);
    save_tick(plat_ms());
    {
        static uint8_t warned;           /* once, until it has been charged */
        const int32_t pc = battery();
        if (pc >= 0 && plat_battery() != 4 && pc <= 10 && !warned)
            warned = 1, app_say("BATTERY LOW", "CHARGE IT SOON");
        else if (pc > 20)
            warned = 0;
    }
    rest_tick(now);
    if (ann_where())
        say_page();
    ann_tick(now);
    if (busy != was)
        was = busy, ui.redraw = 1;
    if (sv.dark_at)
        return;                          /* (a write is about to start: nothing is sent to the screen) */
    if (ui.redraw || (moving && ms_since(now, ui.drawn) > (SET_V(S_LOWMO) ? 250u : lossy_active(&eng) || gen.want ? 66u : 400u))) {
        ui.redraw = 0;
        draw();
    }
}
