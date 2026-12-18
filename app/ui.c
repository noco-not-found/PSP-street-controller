#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ui.h"

/* ---- words --------------------------------------------------------------- */

#define PATIENCE_MS 8000        /* Windows needs a few seconds the first time */

static void say(UiModel *m, UiTone tone, const char *title, const char *detail)
{
    m->tone = tone;
    snprintf(m->title, sizeof(m->title), "%s", title);
    snprintf(m->detail, sizeof(m->detail), "%s", detail);
}

void ui_describe(const PadStatus *s, int load_error, uint32_t waiting_ms, UiModel *m)
{
    memset(m, 0, sizeof(*m));
    m->raw = s->raw;
    m->nub_x = s->nub_x;
    m->nub_y = s->nub_y;
    m->state = s->state;
    m->cfg = s->cfg;
    m->live = s->attached && !load_error;
    m->player = s->player;
    m->quit_progress = (int)s->quit_progress;

    if (load_error) {
        m->nub_x = m->nub_y = 128;
        if ((uint32_t)load_error == 0x80010002u) {
            say(m, TONE_BAD, "padusb.prx is missing", "Copy it into the same folder as EBOOT.PBP");
        } else {
            say(m, TONE_BAD, "Custom firmware is not running", "");
            snprintf(m->detail, sizeof(m->detail),
                     "Start ARK-4, then open this again (error %08X)", (unsigned)load_error);
        }
    } else if (s->phase == PHASE_FAILED) {
        say(m, TONE_BAD, "USB did not start", "");
        snprintf(m->detail, sizeof(m->detail), "Restart the PSP and try again (step %u, error %08X)",
                 (unsigned)s->failed_step, (unsigned)s->error);
    } else if (s->raw & PSP_HOLD) {
        say(m, TONE_WAIT, "HOLD is on", "Slide the power switch back to the middle to play");
    } else if (s->attached) {
        say(m, TONE_GOOD, "Connected", "The PC sees an Xbox 360 controller");
    } else if (!s->cable) {
        say(m, TONE_WAIT, "Plug the PSP into your PC", "Use a USB cable that carries data, not only power");
    } else if (waiting_ms < PATIENCE_MS) {
        say(m, TONE_WAIT, "Connecting", "The first time, Windows takes a few seconds");
    } else if (s->requests == 0) {
        say(m, TONE_BAD, "No answer from the PC", "Try another cable (some only charge) or another USB port");
    } else {
        say(m, TONE_BAD, "Windows has not picked a driver", "Unplug, wait 5 seconds, plug in. Still stuck? See README");
    }
}

/* ---- pixels -------------------------------------------------------------- */

typedef struct { uint32_t at; uint8_t w, h; int8_t x, y; uint8_t advance; } Glyph;
typedef struct { const Glyph *glyphs; uint8_t ascent, line; } Font;
#include "font_data.h"

/* The PSP's order is blue, green, red from the top byte down. */
#define RGB(h) ((((h) & 0xFFu) << 16) | ((h) & 0xFF00u) | (((h) >> 16) & 0xFFu) | 0xFF000000u)

#define C_TABLE     RGB(0x202327u)      /* behind the console                 */
#define C_BODY      RGB(0x0E0F11u)
#define C_EDGE      RGB(0x3A3F46u)
#define C_GLASS     RGB(0x1A1D21u)
#define C_KEY       RGB(0x2A2E34u)
#define C_MARK      RGB(0x8C949Fu)
#define C_TEXT      RGB(0xF1F3F5u)
#define C_DIM       RGB(0xA4ACB6u)
#define C_LIT       RGB(0xFFFFFFu)
#define C_GOOD      RGB(0x5ED39Au)
#define C_WAIT      RGB(0xF2B84Bu)
#define C_BAD       RGB(0xFF7A6Bu)
#define C_TRIANGLE  RGB(0x3CCB9Cu)
#define C_CIRCLE    RGB(0xFF6B6Bu)
#define C_CROSS     RGB(0x7FB0FFu)
#define C_SQUARE    RGB(0xF093C8u)

static uint32_t g_still[UI_STRIDE * UI_HEIGHT];     /* everything that never changes */
static uint32_t *g_px;

static void blend(int x, int y, uint32_t color, int alpha)
{
    uint32_t *p, rb, g;

    if (alpha <= 0 || x < 0 || y < 0 || x >= UI_WIDTH || y >= UI_HEIGHT)
        return;
    p = &g_px[y * UI_STRIDE + x];
    if (alpha >= 255) {
        *p = color;
        return;
    }
    rb = ((color & 0xFF00FFu) * alpha + (*p & 0xFF00FFu) * (255 - alpha)) >> 8;
    g = ((color & 0xFF00u) * alpha + (*p & 0xFF00u) * (255 - alpha)) >> 8;
    *p = 0xFF000000u | (rb & 0xFF00FFu) | (g & 0xFF00u);
}

/* Distance to the shape's edge (negative inside) to coverage. */
static int cover(float d)
{
    return d <= -0.5f ? 255 : d >= 0.5f ? 0 : (int)((0.5f - d) * 255.0f);
}

/* line 0: filled, else the width of the outline. */
static void round_rect(float x, float y, float w, float h, float r, float line, uint32_t color)
{
    float cx = x + w / 2, cy = y + h / 2;
    int ix, iy;

    for (iy = (int)y - 1; iy <= (int)(y + h) + 1; iy++)
        for (ix = (int)x - 1; ix <= (int)(x + w) + 1; ix++) {
            float qx = fabsf(ix + 0.5f - cx) - w / 2 + r, qy = fabsf(iy + 0.5f - cy) - h / 2 + r;
            float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, in = qx > qy ? qx : qy;
            float d = sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;

            if (line > 0)
                d = fabsf(d + line / 2) - line / 2;
            blend(ix, iy, color, cover(d));
        }
}

static void disc(float x, float y, float r, float line, uint32_t color)
{
    round_rect(x - r, y - r, r * 2, r * 2, r, line, color);
}

static void stroke(float x0, float y0, float x1, float y1, float width, uint32_t color)
{
    float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy, r = width / 2;
    int ix, iy;

    for (iy = (int)(fminf(y0, y1) - r) - 1; iy <= (int)(fmaxf(y0, y1) + r) + 1; iy++)
        for (ix = (int)(fminf(x0, x1) - r) - 1; ix <= (int)(fmaxf(x0, x1) + r) + 1; ix++) {
            float px = ix + 0.5f - x0, py = iy + 0.5f - y0, t = (px * dx + py * dy) / len2;

            t = t < 0 ? 0 : t > 1 ? 1 : t;
            px -= t * dx;
            py -= t * dy;
            blend(ix, iy, color, cover(sqrtf(px * px + py * py) - r));
        }
}

static int text_width(const Font *f, const char *s)
{
    int w = 0;

    for (; *s; s++)
        if (*s >= 32 && *s < 127)
            w += f->glyphs[*s - 32].advance;
    return w;
}

/* y is the top of the line. align: 0 left, 1 centre, 2 right of x. */
static void text(const Font *f, int x, int y, int align, uint32_t color, const char *s)
{
    if (align)
        x -= align == 1 ? text_width(f, s) / 2 : text_width(f, s);
    for (; *s; s++) {
        const Glyph *g;
        const uint8_t *a;
        int i, j;

        if (*s < 32 || *s >= 127)
            continue;
        g = &f->glyphs[*s - 32];
        a = &k_glyph_data[g->at];
        for (j = 0; j < g->h; j++)
            for (i = 0; i < g->w; i++)
                blend(x + g->x + i, y + g->y + j, color, *a++);
        x += g->advance;
    }
}

/* ---- the console --------------------------------------------------------- */

#define BODY_X 40
#define BODY_Y 62
#define BODY_W 400
#define BODY_H 134
#define PAD_X  86
#define PAD_Y  102
#define NUB_X  94
#define NUB_Y  156
#define FACE_X 394
#define FACE_Y 114
#define KEYS_Y 183

static void shape(uint32_t button, float x, float y, float s, float width, uint32_t color)
{
    switch (button) {
    case PSP_TRIANGLE:
        stroke(x, y - s, x + s, y + s * 0.75f, width, color);
        stroke(x + s, y + s * 0.75f, x - s, y + s * 0.75f, width, color);
        stroke(x - s, y + s * 0.75f, x, y - s, width, color);
        break;
    case PSP_CIRCLE:
        disc(x, y, s + width / 2, width, color);
        break;
    case PSP_CROSS:
        stroke(x - s * 0.8f, y - s * 0.8f, x + s * 0.8f, y + s * 0.8f, width, color);
        stroke(x + s * 0.8f, y - s * 0.8f, x - s * 0.8f, y + s * 0.8f, width, color);
        break;
    default:
        stroke(x - s * 0.8f, y - s * 0.8f, x + s * 0.8f, y - s * 0.8f, width, color);
        stroke(x + s * 0.8f, y - s * 0.8f, x + s * 0.8f, y + s * 0.8f, width, color);
        stroke(x + s * 0.8f, y + s * 0.8f, x - s * 0.8f, y + s * 0.8f, width, color);
        stroke(x - s * 0.8f, y + s * 0.8f, x - s * 0.8f, y - s * 0.8f, width, color);
        break;
    }
}

static const struct { uint32_t button; int dx, dy; uint32_t color; } k_faces[] = {
    { PSP_TRIANGLE, 0, -24, C_TRIANGLE }, { PSP_CIRCLE, 24, 0, C_CIRCLE },
    { PSP_CROSS, 0, 24, C_CROSS }, { PSP_SQUARE, -24, 0, C_SQUARE },
};
static const struct { uint32_t button; int dx, dy; } k_dpad[] = {
    { PSP_UP, 0, -1 }, { PSP_DOWN, 0, 1 }, { PSP_LEFT, -1, 0 }, { PSP_RIGHT, 1, 0 },
};
static const struct { uint32_t button; int x; const char *label; } k_keys[] = {
    { PSP_HOME, 152, "HOME" }, { PSP_VOLDOWN, 196, "-" }, { PSP_VOLUP, 226, "+" },
    { PSP_SELECT, 273, "SELECT" }, { PSP_START, 328, "START" },
};
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static void dpad_key(int i, uint32_t color)
{
    round_rect(PAD_X + k_dpad[i].dx * 14 - 7, PAD_Y + k_dpad[i].dy * 14 - 7, 14, 14, 4, 0, color);
}

/* The resting ones reach under the body; a pressed one is drawn on top of it. */
static void shoulder(int right, int height, uint32_t fill, uint32_t ink)
{
    int x = right ? BODY_X + BODY_W - 82 : BODY_X + 14;

    round_rect(x, BODY_Y - 14, 68, height, 6, 0, fill);
    text(&font_small, x + 34, BODY_Y - 15, 1, ink, right ? "R" : "L");
}

void ui_init(void)
{
    int i;

    g_px = g_still;
    for (i = 0; i < UI_STRIDE * UI_HEIGHT; i++)
        g_still[i] = C_TABLE;
    shoulder(0, 20, C_KEY, C_MARK);
    shoulder(1, 20, C_KEY, C_MARK);
    round_rect(BODY_X, BODY_Y, BODY_W, BODY_H, 46, 0, C_BODY);
    round_rect(BODY_X, BODY_Y, BODY_W, BODY_H, 46, 1.4f, C_EDGE);
    round_rect(138, BODY_Y + 10, 204, 98, 4, 0, C_GLASS);
    for (i = 0; i < COUNT(k_dpad); i++)
        dpad_key(i, C_KEY);
    disc(NUB_X, NUB_Y, 17, 1.4f, C_EDGE);
    for (i = 0; i < COUNT(k_faces); i++) {
        disc(FACE_X + k_faces[i].dx, FACE_Y + k_faces[i].dy, 11.5f, 0, C_KEY);
        shape(k_faces[i].button, FACE_X + k_faces[i].dx, FACE_Y + k_faces[i].dy, 5, 1.6f, C_MARK);
    }
    for (i = 0; i < COUNT(k_keys); i++)
        text(&font_small, k_keys[i].x, KEYS_Y - 10, 1, C_MARK, k_keys[i].label);
}

static void console(const UiModel *m)
{
    int i;

    if (m->raw & PSP_L)
        shoulder(0, 14, C_LIT, C_BODY);
    if (m->raw & PSP_R)
        shoulder(1, 14, C_LIT, C_BODY);
    for (i = 0; i < COUNT(k_dpad); i++)
        if (m->raw & k_dpad[i].button)
            dpad_key(i, C_LIT);
    for (i = 0; i < COUNT(k_faces); i++)
        if (m->raw & k_faces[i].button) {
            disc(FACE_X + k_faces[i].dx, FACE_Y + k_faces[i].dy, 11.5f, 0, k_faces[i].color);
            shape(k_faces[i].button, FACE_X + k_faces[i].dx, FACE_Y + k_faces[i].dy, 5, 2, C_BODY);
        }
    for (i = 0; i < COUNT(k_keys); i++)
        if (m->raw & k_keys[i].button) {
            int w = text_width(&font_small, k_keys[i].label) + 12;
            round_rect(k_keys[i].x - w / 2, KEYS_Y - 8, w, 17, 5, 0, C_LIT);
            text(&font_small, k_keys[i].x, KEYS_Y - 10, 1, C_BODY, k_keys[i].label);
        }
    {
        float x = ((int)m->nub_x - 128) * 8 / 128.0f, y = ((int)m->nub_y - 128) * 8 / 128.0f;
        disc(NUB_X + x, NUB_Y + y, 10, 0, x * x + y * y > 4 ? C_LIT : C_MARK);
    }
}

/* The small screen inside the drawing: what the PC is being told. */
static void glass(const UiModel *m)
{
    static const struct { uint16_t x; const char *name; } names[] = {
        { X_UP, "Up" }, { X_DOWN, "Down" }, { X_LEFT, "Left" }, { X_RIGHT, "Right" },
        { X_A, "A" }, { X_B, "B" }, { X_X, "X" }, { X_Y, "Y" }, { X_LB, "LB" }, { X_RB, "RB" },
        { X_START, "Start" }, { X_BACK, "Back" }, { X_L3, "L3" }, { X_R3, "R3" }, { X_GUIDE, "Guide" },
    };
    char line[96] = "", player[16];
    int i, n = 0, centre = 240;
#define ADD(s) (n += snprintf(line + n, n < (int)sizeof(line) ? sizeof(line) - n : 0, "%s%s", n ? "  " : "", (s)))

    if (m->quit_progress > 0) {
        text(&font_big, centre, 100, 1, C_TEXT, "Hold to quit");
        round_rect(170, 134, 140, 6, 3, 0, C_KEY);
        round_rect(170, 134, 6 + 134 * m->quit_progress / 100, 6, 3, 0, C_LIT);
        return;
    }
    if (m->raw & PSP_HOME) {
        text(&font_small, centre, 94, 1, C_TEXT, "Let go: Guide button");
        text(&font_small, centre, 112, 1, C_TEXT, "Hold START too: quit");
        return;
    }
    if (!m->live) {
        text(&font_small, centre, 103, 1, C_DIM, m->tone == TONE_BAD ? "Not connected" : "Waiting");
        return;
    }
    for (i = 0; i < COUNT(names); i++)
        if (m->state.buttons & names[i].x)
            ADD(names[i].name);
    if (m->state.lt)
        ADD("LT");
    if (m->state.rt)
        ADD("RT");
    if (m->state.lx || m->state.ly)
        ADD("Left stick");
    if (m->state.rx || m->state.ry)
        ADD("Right stick");
    if (n) {
        const Font *f = text_width(&font_big, line) <= 190 ? &font_big : &font_small;
        while (text_width(f, line) > 196)
            line[strlen(line) - 1] = '\0';
        text(f, centre, 112 - f->line / 2, 1, C_TEXT, line);
    } else if (m->player > 0) {
        snprintf(player, sizeof(player), "%d", m->player);
        text(&font_small, centre, 80, 1, C_DIM, "Player");
        text(&font_huge, centre, 94, 1, C_TEXT, player);
    } else {
        text(&font_small, centre, 103, 1, C_DIM, "Ready");
    }
}

/* One line of help: HOME + symbol, what it changes, and the current choice. */
static void hint(int x, int y, uint32_t button, const char *what, const char *value)
{
    text(&font_small, x, y, 0, C_DIM, "HOME +");
    x += text_width(&font_small, "HOME +") + 10;
    shape(button, x, y + 10, 4.5f, 1.5f, C_DIM);
    x += 12;
    text(&font_small, x, y, 0, C_DIM, what);
    x += text_width(&font_small, what) + 5;
    text(&font_small, x, y, 0, C_TEXT, value);
}

void ui_draw(uint32_t *pixels, const UiModel *m)
{
    static const char *const lr[] = { "Bumpers (LB RB)", "Triggers (LT RT)" };
    static const char *const nub[] = { "Left stick", "Right stick", "D-pad" };
    uint32_t tone = m->tone == TONE_GOOD ? C_GOOD : m->tone == TONE_BAD ? C_BAD : C_WAIT;
    char battery[24];

    memcpy(pixels, g_still, sizeof(g_still));
    g_px = pixels;

    disc(22, 18, 6, 0, tone);
    text(&font_big, 38, 3, 0, C_TEXT, m->title);
    text(&font_small, 38, 27, 0, C_DIM, m->detail);
    if (m->battery >= 0) {
        snprintf(battery, sizeof(battery), m->charging ? "Charging %d%%" : "Battery %d%%", m->battery);
        text(&font_small, 466, 8, 2, m->battery <= 15 && !m->charging ? C_BAD : C_DIM, battery);
    }

    console(m);
    glass(m);

    hint(16, 201, PSP_TRIANGLE, "L and R:", lr[m->cfg.lr < LR_MODES ? m->cfg.lr : 0]);
    hint(16, 218, PSP_SQUARE, "Nub:", nub[m->cfg.nub < NUB_MODES ? m->cfg.nub : 0]);
    hint(16, 235, PSP_CIRCLE, "Screen off", "");
    text(&font_small, 16, 252, 0, C_DIM, "HOME + L or R:  L3 or R3");
    text(&font_small, 276, 201, 0, C_DIM, "VOL - held:  other L R pair");
    text(&font_small, 276, 218, 0, C_DIM, "VOL + held:  other stick");
    text(&font_small, 276, 235, 0, C_DIM, "HOME tapped:  Guide button");
    text(&font_small, 276, 252, 0, C_DIM, "HOME + START held:  quit");
}
