#include <string.h>

#include "pad_logic.h"

#define GUIDE_PULSE_US   120000u    /* how long a HOME tap holds Guide        */
#define HOME_TAP_MAX_US  700000u    /* held longer than this is not a tap     */

/*
 * The nub: 0..255 per axis, resting near 128 but often 10-20 off, and it does
 * not reach the corners. So the resting point is measured at start, a dead zone
 * hides the wobble around it, and full tilt is reached a little before the edge.
 */
#define CAL_SAMPLES      16
#define CAL_MAX_OFFSET   45         /* further out: somebody is holding it    */
#define DEAD_ZONE        22
#define FULL_TILT        104
#define DPAD_ZONE        45

#define FACE_AND_DPAD (PSP_UP | PSP_DOWN | PSP_LEFT | PSP_RIGHT | PSP_CROSS | \
                       PSP_CIRCLE | PSP_SQUARE | PSP_TRIANGLE | PSP_START | PSP_SELECT)

static const struct { uint32_t psp; uint16_t xbox; } k_plain[] = {
    { PSP_UP, X_UP }, { PSP_DOWN, X_DOWN }, { PSP_LEFT, X_LEFT }, { PSP_RIGHT, X_RIGHT },
    { PSP_CROSS, X_A }, { PSP_CIRCLE, X_B }, { PSP_SQUARE, X_X }, { PSP_TRIANGLE, X_Y },
    { PSP_START, X_START }, { PSP_SELECT, X_BACK },
};

void pad_init(PadLogic *p, const PadConfig *cfg)
{
    memset(p, 0, sizeof(*p));
    if (cfg)
        p->cfg = *cfg;
    if (p->cfg.lr >= LR_MODES)
        p->cfg.lr = LR_BUMPERS;
    if (p->cfg.nub >= NUB_MODES)
        p->cfg.nub = NUB_LEFT_STICK;
    p->centre_x = p->centre_y = 128;
}

static int iabs(int v)
{
    return v < 0 ? -v : v;
}

static int isqrt(int v)
{
    int r = 0, bit = 1 << 16;

    while (bit > v)
        bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

static void calibrate(PadLogic *p, int x, int y)
{
    if (p->cal_count >= CAL_SAMPLES)
        return;
    if (iabs(x - 128) > CAL_MAX_OFFSET || iabs(y - 128) > CAL_MAX_OFFSET) {
        p->cal_count = p->cal_x = p->cal_y = 0;     /* being moved: start over */
        return;
    }
    p->cal_x += x;
    p->cal_y += y;
    if (++p->cal_count == CAL_SAMPLES) {
        p->centre_x = p->cal_x / CAL_SAMPLES;
        p->centre_y = p->cal_y / CAL_SAMPLES;
    }
}

static int16_t to_axis(int d, int magnitude)
{
    /* d / magnitude is the direction, the rest the distance past the dead zone. */
    int travel = magnitude > FULL_TILT ? FULL_TILT : magnitude;
    int top = d * (travel - DEAD_ZONE), bottom = magnitude * (FULL_TILT - DEAD_ZONE);

    /* |top| is at most 180 * 82, so this stays inside 32 bits. */
    return (int16_t)(top * 32767 / bottom);
}

static void apply_nub(const PadLogic *p, uint32_t mode, int x, int y, PadState *out)
{
    int dx = x - p->centre_x;
    int dy = p->centre_y - y;       /* the PSP counts downwards, Xbox upwards */
    int magnitude = isqrt(dx * dx + dy * dy);

    if (mode == NUB_DPAD) {
        if (magnitude < DPAD_ZONE)
            return;
        /* Eight equal 45 degree sectors: tan(22.5) is close to 5/12. */
        if (iabs(dx) * 12 > iabs(dy) * 5)
            out->buttons |= dx > 0 ? X_RIGHT : X_LEFT;
        if (iabs(dy) * 12 > iabs(dx) * 5)
            out->buttons |= dy > 0 ? X_UP : X_DOWN;
        return;
    }
    if (magnitude <= DEAD_ZONE)
        return;
    if (mode == NUB_RIGHT_STICK) {
        out->rx = to_axis(dx, magnitude);
        out->ry = to_axis(dy, magnitude);
    } else {
        out->lx = to_axis(dx, magnitude);
        out->ly = to_axis(dy, magnitude);
    }
}

static uint32_t home_combos(PadLogic *p, uint32_t raw, uint32_t pressed,
                            uint32_t now_us, PadState *out)
{
    uint32_t actions = 0;

    if (raw & (FACE_AND_DPAD | PSP_L | PSP_R))
        p->home_used = 1;
    if (raw & PSP_L)
        out->buttons |= X_L3;
    if (raw & PSP_R)
        out->buttons |= X_R3;
    if (pressed & PSP_TRIANGLE) {
        p->cfg.lr = (p->cfg.lr + 1) % LR_MODES;
        actions |= PAD_ACT_CONFIG;
    }
    if (pressed & PSP_SQUARE) {
        p->cfg.nub = (p->cfg.nub + 1) % NUB_MODES;
        actions |= PAD_ACT_CONFIG;
    }
    if (pressed & PSP_CIRCLE)
        actions |= PAD_ACT_SCREEN;

    if (!(raw & PSP_START)) {
        p->quit_held = 0;
    } else if (!p->quit_held) {
        p->quit_held = 1;
        p->quit_since = now_us;
    } else if (!p->quit_sent && now_us - p->quit_since >= PAD_QUIT_HOLD_US) {
        p->quit_sent = 1;
        actions |= PAD_ACT_QUIT;
    }
    return actions;
}

uint32_t pad_step(PadLogic *p, uint32_t raw, uint8_t nub_x, uint8_t nub_y,
                  uint32_t now_us, PadState *out)
{
    uint32_t pressed = raw & ~p->prev, released = p->prev & ~raw, live, actions = 0;
    uint32_t nub = p->cfg.nub;
    int swap_lr, i;

    memset(out, 0, sizeof(*out));
    calibrate(p, nub_x, nub_y);

    if (pressed & PSP_HOME) {
        p->home_since = now_us;
        p->home_used = 0;
    }

    if (raw & PSP_HOME) {
        /* HOME held: the buttons steer this app, not the game. */
        actions = home_combos(p, raw, pressed, now_us, out);
    } else {
        if (released & PSP_HOME) {
            p->quit_held = 0;
            p->ignore = raw;        /* let go of the combo's buttons first    */
            if (!p->home_used && now_us - p->home_since <= HOME_TAP_MAX_US) {
                p->guide_on = 1;
                p->guide_since = now_us;
            }
        }
        p->ignore &= raw;
        live = raw & ~p->ignore;

        for (i = 0; i < (int)(sizeof(k_plain) / sizeof(k_plain[0])); i++)
            if (live & k_plain[i].psp)
                out->buttons |= k_plain[i].xbox;

        /* VOL- held: L and R are the other pair. */
        swap_lr = (live & PSP_VOLDOWN) != 0;
        if ((p->cfg.lr == LR_TRIGGERS) != swap_lr) {
            out->lt = (live & PSP_L) ? 255 : 0;
            out->rt = (live & PSP_R) ? 255 : 0;
        } else {
            out->buttons |= (live & PSP_L) ? X_LB : 0;
            out->buttons |= (live & PSP_R) ? X_RB : 0;
        }
        /* VOL+ held: the nub is the other stick. */
        if (live & PSP_VOLUP)
            nub = nub == NUB_RIGHT_STICK ? NUB_LEFT_STICK : NUB_RIGHT_STICK;
    }

    if (p->guide_on) {
        if (now_us - p->guide_since < GUIDE_PULSE_US)
            out->buttons |= X_GUIDE;
        else
            p->guide_on = 0;
    }

    if (!(raw & PSP_HOLD))
        apply_nub(p, nub, nub_x, nub_y, out);
    p->prev = raw;
    return actions;
}

int pad_quit_progress(const PadLogic *p, uint32_t now_us)
{
    uint32_t held;

    if (!p->quit_held)
        return 0;
    held = now_us - p->quit_since;
    return held >= PAD_QUIT_HOLD_US ? 100 : (int)(held / (PAD_QUIT_HOLD_US / 100));
}
