/* SPDX-License-Identifier: MPL-2.0 */
/* The FM-1's own settings, GLO pages 4 and 5, and the screen's colors. Part of app.c, before its controls.
 * The schemes are Base16's (github.com/tinted-theming/schemes), but WORKSHOP, HIGH DARK and PAPER; their greys and accents
 * are moved until every one keeps to what theme_fails checks: small print has to be read. (Pleroma's way) */
enum { S_THEME, S_LARGE, S_LOWMO, S_GLOW, S_TUNE, S_CH, S_SCREEN, S_HOLD, S_TOUCH, S_BEND, S_WHEEL, S_CLOCK, S_CUES, S_EARS, S_REST, SET_NP };       /* append only: they are kept in this order */
static const lossy_param_t SET_PARAM[SET_NP] = {
    [S_THEME] = {"setup.theme", "THEME", "The screen's colors. HIGH DARK and PAPER are the clearest.", 0, 7, 0, "WORKSHOP|GRUVBOX|NORD|OCEAN|SOLARIZED|TOMORROW|HIGH DARK|PAPER"},
    [S_LARGE] = {"setup.large_print", "LARGE PRINT", "Stays on. Hold GLO for the pictures; hold SEL for the words.", 0, 1, 0, "OFF|ON"},
    [S_LOWMO] = {"setup.low_motion", "LOW MOTION", "Pictures change four times a second, and nothing runs along.", 0, 1, 0, "OFF|ON"},
    [S_GLOW] = {"setup.glow", "GLOW", "How brightly the unlit buttons show.", 0, 2, 1, "OFF|LOW|HIGH"},
    [S_TUNE] = {"setup.tune", "TUNE", "In cents, to match another instrument.", -50, 50, 0, 0},
    [S_CH] = {"setup.midi_channel", "MIDI CHAN", "Which channel is heard and sent. 0 hears them all.", 0, 16, 0, 0},
    [S_SCREEN] = {"setup.screen", "SCREEN", "Wrong colors or noise on the screen? SAFE is slower and surer.", 0, 2, 0, "AUTO|SAFE|FAST"},
    [S_HOLD] = {"setup.hold", "HOLD TIME", "How long GLO is held, and how quick SEL's double tap is.", 0, 2, 0, "SHORT|MEDIUM|LONG"},
    [S_TOUCH] = {"setup.touch", "TOUCH", "How hard you press: louder and brighter. LIGHT gets there sooner, FIRM later.", 0, 3, 0, "OFF|LIGHT|NORMAL|FIRM"},
    [S_BEND] = {"setup.bend", "BEND", "How far a pitch wheel goes, in semitones.", 0, 24, 2, 0},
    [S_WHEEL] = {"setup.wheel", "MOD WHEEL", "VIBRATO wobbles the pitch, BRIGHT opens the filter, LFO brings in the sound's own.", 0, 2, 0, "VIBRATO|BRIGHT|LFO"},
    [S_CLOCK] = {"setup.clock", "CLOCK", "FOLLOW: patterns keep your computer's time, and stop with it. START: they start with it too.", 0, 2, 1, "OWN|FOLLOW|START"},
    [S_CUES] = {"setup.sound_cues", "SOUND CUES", "Quiet tones for your hands. MIDDLES: a knob's middle and ends. ALL: pages and saves too.", 0, 2, 0, "OFF|MIDDLES|ALL"},
    [S_EARS] = {"setup.ear_comfort", "EAR COMFORT", "Softer highs, no whistling filter, lower and rounder peaks.", 0, 1, 0, "OFF|ON"},
    [S_REST] = {"setup.break", "EAR BREAK", "A reminder to rest your ears, after so many minutes of playing.", 0, 3, 0, "OFF|20 MIN|30 MIN|45 MIN"},
};
typedef struct { uint32_t bg, line, dim, gray, fg, hi, warn, v[LOSSY_VOICES]; } theme_t;     /* ground, cards, marks, labels, text, accent, warnings, voices */
static const theme_t THEMES[] = {
    {0x181411, 0x342B24, 0x7A6858, 0xD6C5AE, 0xFFF6E8, 0xFF9D4D, 0xFF6E5A, {0xFF9D4D, 0xFFD65C, 0x96DE78, 0x6ED2EB, 0xB2A8FF, 0xFF96BE}},
    {0x282828, 0x3C3836, 0x81746A, 0xD5C4A1, 0xFBF1C7, 0xFABD2F, 0xFB5743, {0xFE8019, 0xFABD2F, 0xB8BB26, 0x8EC0A8, 0x83A5D8, 0xE3A0B2}},
    {0x2E3440, 0x3B4252, 0x717F9A, 0xD8DEE9, 0xECEFF4, 0x88C0D0, 0xE08A90, {0xE09A80, 0xEBCB8B, 0xA3BE8C, 0x88C0D0, 0xA8B8E8, 0xCFA6C8}},
    {0x2B303B, 0x343D46, 0x717D8D, 0xC0C5CE, 0xEFF1F5, 0x96C5C2, 0xE07A80, {0xE0957A, 0xEBCB8B, 0xA3BE8C, 0x96C5C2, 0x9AB0D8, 0xC9A3C4}},
    {0x002B36, 0x073642, 0x64787F, 0xB9C6C6, 0xFDF6E3, 0x2AC3B5, 0xF06A60, {0xF08050, 0xD9A81E, 0x9FB51A, 0x2AC3B5, 0x6CB0F0, 0xF07CB4}},
    {0x1D1F21, 0x2F3236, 0x6E7276, 0xC5C8C6, 0xFFFFFF, 0x81C0E0, 0xE07070, {0xDE935F, 0xF0C674, 0xB5BD68, 0x8ABEB7, 0x81A2E0, 0xC9A8D4}},
    {0x000000, 0x303030, 0x8A8A8A, 0xE6E6E6, 0xFFFFFF, 0xFFE600, 0xFF7A6B, {0xFF9A6B, 0xFFE600, 0x6BFF9E, 0x66E0FF, 0xB8B0FF, 0xFF9CF0}},
    {0xF6F5EC, 0xDDE3D6, 0x788E80, 0x3D4A40, 0x14180F, 0x9A3A08, 0xB01818, {0xA83C10, 0x7A5600, 0x1D6B2A, 0x0B6070, 0x4848B0, 0x9A2084}},
};
#define NTHEMES (sizeof THEMES / sizeof THEMES[0])
#define IDLE 0.7f                        /* a silent voice's mark: this much of its color, over the ground */
static uint16_t th_bg, th_fg, th_warn, th_v[LOSSY_VOICES];
#undef C_BLACK
#undef C_WHITE
#define C_BLACK th_bg
#define C_WHITE th_fg
static uint16_t rgb16(uint32_t c) { return RGB(c >> 16 & 255u, c >> 8 & 255u, c & 255u); }
static uint16_t mix16(uint16_t a, uint16_t b, float q)
{
    const int32_t k = (int32_t)(fm_clampf(q, 0.0f, 1.0f) * 32.0f), r = a >> 11, g = a >> 5 & 63, l = a & 31;
    return (uint16_t)((r + (((b >> 11) - r) * k >> 5)) << 11 | (g + (((b >> 5 & 63) - g) * k >> 5)) << 5 | (l + (((b & 31) - l) * k >> 5)));
}
static void theme_set(uint32_t i)
{
    const theme_t *t = &THEMES[i < NTHEMES ? i : 0u];
    uint32_t k;
    C_LINE = rgb16(t->line), C_DIM = rgb16(t->dim), C_GRAY = rgb16(t->gray), C_AMB = C_HI = rgb16(t->hi);
    th_bg = rgb16(t->bg), th_fg = rgb16(t->fg), th_warn = rgb16(t->warn);
    for (k = 0; k < LOSSY_VOICES; k++)
        th_v[k] = rgb16(t->v[k]);
}
#ifdef PLAT_HOST
static float lum16(uint16_t c)           /* as the panel has it */
{
    const float v[3] = {(float)(c >> 11) / 31.0f, (float)(c >> 5 & 63) / 63.0f, (float)(c & 31) / 31.0f};
    static const float W[3] = {0.2126f, 0.7152f, 0.0722f};
    float s = 0.0f;
    uint32_t i;
    for (i = 0; i < 3u; i++)
        s += W[i] * (v[i] <= 0.04045f ? v[i] / 12.92f : fm_powf((v[i] + 0.055f) / 1.055f, 2.4f));
    return s;
}
static float contrast(uint16_t a, uint16_t b)
{
    const float x = lum16(a), y = lum16(b);
    return x > y ? (x + 0.05f) / (y + 0.05f) : (y + 0.05f) / (x + 0.05f);
}
static int theme_fails(void)             /* text 10 to 1 (on a card 7), labels 7 (5), accent 5 (4.5), warnings 4.5, voices 5, silent ones and marks 3 */
{
    int bad = 0;
    uint32_t i, k;
    for (i = 0; i < NTHEMES; i++) {
        theme_set(i);
        const struct { const char *what; uint16_t a, b; float least; } T[] = {{"text", th_fg, th_bg, 10.0f}, {"text on a card", th_fg, C_LINE, 7.0f},
            {"labels", C_GRAY, th_bg, 7.0f}, {"labels on a card", C_GRAY, C_LINE, 5.0f}, {"accent", C_HI, th_bg, 5.0f}, {"accent on a card", C_HI, C_LINE, 4.5f},
            {"warnings", th_warn, th_bg, 4.5f}, {"marks", C_DIM, th_bg, 3.0f}};
        for (k = 0; k < sizeof T / sizeof T[0]; k++)
            if (contrast(T[k].a, T[k].b) < T[k].least) printf("  theme %u: %s %.1f to 1\n", i, T[k].what, contrast(T[k].a, T[k].b)), bad++;
        for (k = 0; k < LOSSY_VOICES; k++)
            if (contrast(th_v[k], th_bg) < 5.0f || contrast(mix16(th_bg, th_v[k], IDLE), th_bg) < 3.0f) printf("  theme %u: voice %u %.1f, silent %.1f\n", i, k + 1u, contrast(th_v[k], th_bg), contrast(mix16(th_bg, th_v[k], IDLE), th_bg)), bad++;
    }
    return bad;
}
#endif
