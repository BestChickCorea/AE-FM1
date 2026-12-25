/* SPDX-License-Identifier: MPL-2.0 */
/* The screen: 0 the sound's name, 24 the page's picture (118), 142 the four knobs (48), 190 in words. Part of app.c. */
#undef C_BLACK
#undef C_WHITE
#define C_BLACK RGB(24, 20, 17)
#define C_WHITE RGB(255, 246, 232)
static const uint16_t VC[LOSSY_VOICES] = {RGB(255, 157, 77), RGB(255, 214, 92), RGB(150, 222, 120), RGB(110, 210, 235), RGB(178, 168, 255), RGB(255, 150, 190)};
static uint16_t mix16(uint16_t a, uint16_t b, float q)
{
    const int32_t k = (int32_t)(fm_clampf(q, 0.0f, 1.0f) * 32.0f), r = a >> 11, g = a >> 5 & 63, l = a & 31;
    return (uint16_t)((r + (((b >> 11) - r) * k >> 5)) << 11 | (g + (((b >> 5 & 63) - g) * k >> 5)) << 5 | (l + (((b & 31) - l) * k >> 5)));
}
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
            cv_text(x, y + (int32_t)lines++ * lh, f, line, col);
            n = 0;
            continue;
        }
        n = m, s += k;
    }
    if (n && lines < most)
        cv_text(x, y + (int32_t)lines++ * lh, f, line, col);
    return lines;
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
    cv_rect(bx(LB_PSU) - 8, by(LB_PSU) - 6, 17, 13, C_DIM);
    centred(bx(LB_PSU) - 12, 25, by(LB_PSU) - 7, &FONT_T, "PSU", C_WHITE);
    for (v = 0; v < LOSSY_VOICES; v++) {
        const uint16_t c = eng.v[v].live ? VC[v] : mix16(C_BLACK, VC[v], 0.45f);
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
        cv_text(8, y, &FONT_XS, t, VC[v]);
        cv_rect(24, y + 5, 116, 6, C_LINE);
        cv_rect(24, y + 5, w, 6, VC[v]);
        cv_rect(190, y + 1, 1, 13, C_DIM);
        if (eng.v[v].live && eng.v[v].note >= 0) {
            const float c = 1200.0f * fm_log2f(eng.v[v].inc1 * SR * (1.0f / 440.0f)) - 100.0f * (eng.v[v].pitch - 69.0f);
            cv_rect(188 + (int32_t)fm_clampf(c * 2.0f, -40.0f, 40.0f), y + 3, 5, 9, VC[v]);
        }
    }
}
static void v_load(void)                 /* how hard the FM-1 is working: the number the browser can't give */
{
    char t[40] = "", n[12];
    const uint32_t khz = plat_cpu_khz();
    num((int32_t)plat_cpu_pct(), t), cat(t, "%");
    cv_text(10, 6, &FONT_L, t, C_WHITE);
    t[0] = 0, cat(t, "PEAK "), num((int32_t)ui.peak, n), cat(t, n), cat(t, "%");
    cv_text(110, 14, &FONT_M, t, ui.peak >= 85u ? RGB(255, 110, 90) : C_HI);
    t[0] = 0, cat(t, two_cores && plat_cpu2_on() ? "2 CORES" : "1 CORE");
    if (two_cores && !plat_cpu2_on())
        cat(t, " (SECOND GAVE UP: "), num(plat_cpu2_gave_up(), n), cat(t, n), cat(t, ")");
    cv_text(10, 48, &FONT_S, t, two_cores && plat_cpu2_on() ? C_GRAY : RGB(255, 110, 90));
    t[0] = 0, cat(t, "VOICES "), num((int32_t)lossy_active(&eng), n), cat(t, n), cat(t, "   LATE "), num((int32_t)(late - ui.late0), n), cat(t, n);
    cat(t, "   GAPS "), num((int32_t)plat_xruns(), n), cat(t, n);
    cv_text(10, 70, &FONT_S, t, C_GRAY);
    t[0] = 0, cat(t, "CLOCK "), num((int32_t)(khz / 1000u), n), cat(t, khz ? n : "?"), cat(t, " MHZ   STACK 2 "), num((int32_t)plat_cpu2_stack(), n), cat(t, n);
    cv_text(10, 92, &FONT_S, t, C_GRAY);
}
static void v_page(void)
{
    switch (ui.page) {
    case PG_OSC1: case PG_OSC2: case PG_OSC3: v_osc(); break;
    case PG_FILTER: case PG_FILTER2: v_filter(); break;
    case PG_FENV: v_env(LP_FLT_A); break;
    case PG_AENV: v_env(LP_AMP_A); break;
    case PG_VOICE: case PG_VOICE2: case PG_LFO: case PG_SUPPLY: v_voices(); break;
    case PG_LOAD: v_load(); break;
    case PG_FX1: case PG_FX2:
        wrap_text(12, 14, 216, &FONT_S, 20, 4, ui.page == PG_FX1 ? "The chorus is an old delay chip: dull, a little noisy, its sides not quite alike. Each repeat is darker and thicker."
                                                                 : "The reverb stays clean. Something has to be the room.", C_GRAY);
        break;
    default: v_board();
    }
}
static void big(uint32_t id, int32_t y, int32_t h)
{
    char t[24];
    value_text(id, eng.p[id], t);
    cv_text(8, y + 2, &FONT_S, LOSSY_PARAM[id].label, C_GRAY);
    cv_text(8, y + h - 34, text_w(&FONT_L, t) < 226 ? &FONT_L : &FONT_M, t, C_WHITE);
    if (!LOSSY_PARAM[id].choices) {
        const int32_t lo = LOSSY_PARAM[id].lo, w = (eng.p[id] - lo) * 130 / (LOSSY_PARAM[id].hi - lo);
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
static const char *help_line(uint32_t now)
{
    if (ui.page == PG_AENV && slow_filter())
        return "The filter still opens slowly and hides this. Press ENV for its ATTACK.";
    return now < ui.big_until && ui.touched != NIL && LOSSY_PARAM[ui.touched].what[0] ? LOSSY_PARAM[ui.touched].what : PAGE[ui.page].what;
}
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
static void draw(void)
{
    const uint32_t now = plat_ms();
    char t[28];
    uint32_t k;
    ui.drawn = now;
    cv_begin(240, 24, C_BLACK);
    if (ui.saving) {
        slot_tag(NSOUNDS + ui.to, t);
        cat(t, "  "), cat(t, slot_name(NSOUNDS + ui.to));
        cv_text(8, 4, &FONT_B, "SAVE TO", C_HI), cv_text(78, 4, &FONT_B, t, C_WHITE);
    } else if (now < ui.msg_until) {
        const int32_t x = cv_text(8, 4, &FONT_B, ui.msg[0], C_HI);
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], C_WHITE);
    } else {
        slot_tag(set.slot, t);
        cv_text(8, 4, &FONT_B, t, C_HI);
        cv_text(42, 4, &FONT_B, name, C_WHITE);
    }
    cv_blit(0, 0);
    if (ui.zoom) {                       /* large print: the page's four, a row each */
        for (k = 0; k < 4u; k++) {
            cv_begin(240, 54, C_BLACK);
            if (PAGE[ui.page].id[k] != NIL)
                big(PAGE[ui.page].id[k], 0, 54);
            cv_blit(0, 24 + k * 54u);
        }
        return;
    }
    cv_begin(240, 118, C_BLACK);
    v_page();
    cv_blit(0, 24);
    cv_begin(240, 50, C_BLACK);
    if (now < ui.big_until && ui.touched != NIL)
        big(ui.touched, 0, 50);
    else
        for (k = 0; k < 4u; k++) {
            const uint32_t id = PAGE[ui.page].id[k];
            const int32_t x = 3 + (int32_t)k * 59;
            const char *lab;
            if (id == NIL)
                continue;
            lab = LOSSY_PARAM[id].label;
            cv_rect(x, 0, 57, 48, C_LINE);
            centred(x, 57, 3, text_w(&FONT_XS, lab) <= 55 ? &FONT_XS : &FONT_T, lab, C_GRAY);
            value_text(id, eng.p[id], t);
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
        if (ui.page == PG_HOME)
            the_name(8, 0, &FONT_AE_XS, &FONT_XS, C_HI);
        else
            cv_text(8, 0, &FONT_XS, PAGE[ui.page].name, C_HI);
        page_marks();
        wrap_text(8, 15, 226, &FONT_XS, 15, 2, help_line(now), C_GRAY);
    }
    cv_blit(0, 192);
}
void app_ui_init(void)
{
    C_LINE = RGB(52, 43, 36), C_DIM = RGB(122, 104, 88), C_GRAY = RGB(214, 197, 174), C_AMB = C_HI = RGB(255, 157, 77);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.touched = NIL;
    ui.redraw = 1;
}
void app_frame(void)
{
    static uint32_t was;
    const uint32_t now = plat_ms(), busy = (now < ui.big_until) | (uint32_t)(now < ui.msg_until) << 1;
    const int moving = ui.page == PG_HOME || ui.page >= PG_BOARD || ui.page == PG_VOICE || ui.page == PG_VOICE2 || ui.page == PG_LFO;
    input();
    ui.peak = plat_cpu_pct() > ui.peak ? plat_cpu_pct() : ui.peak;
    if (ann_where())
        say_page();
    ann_tick(now);
    if (busy != was)
        was = busy, ui.redraw = 1;
    if (ui.redraw || (moving && now - ui.drawn > (lossy_active(&eng) ? 66u : 400u))) {
        ui.redraw = 0;
        draw();
    }
}
