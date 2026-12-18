/*
 * Turns raw PSP input (buttons + nub) into Xbox 360 controller state.
 *
 * No PSP headers and no floating point: the kernel driver runs this for every
 * input sample, and tests/test_logic.c runs the same code on a PC.
 */
#ifndef PAD_LOGIC_H
#define PAD_LOGIC_H

#include <stdint.h>

/* Raw PSP buttons, as sceCtrl reports them to kernel code. */
#define PSP_SELECT   0x00000001u
#define PSP_START    0x00000008u
#define PSP_UP       0x00000010u
#define PSP_RIGHT    0x00000020u
#define PSP_DOWN     0x00000040u
#define PSP_LEFT     0x00000080u
#define PSP_L        0x00000100u
#define PSP_R        0x00000200u
#define PSP_TRIANGLE 0x00001000u
#define PSP_CIRCLE   0x00002000u
#define PSP_CROSS    0x00004000u
#define PSP_SQUARE   0x00008000u
#define PSP_HOME     0x00010000u
#define PSP_HOLD     0x00020000u
#define PSP_VOLUP    0x00100000u
#define PSP_VOLDOWN  0x00200000u

/* Xbox 360 buttons, in the bit order of the USB input report. */
#define X_UP     0x0001u
#define X_DOWN   0x0002u
#define X_LEFT   0x0004u
#define X_RIGHT  0x0008u
#define X_START  0x0010u
#define X_BACK   0x0020u
#define X_L3     0x0040u
#define X_R3     0x0080u
#define X_LB     0x0100u
#define X_RB     0x0200u
#define X_GUIDE  0x0400u
#define X_A      0x1000u
#define X_B      0x2000u
#define X_X      0x4000u
#define X_Y      0x8000u

enum { NUB_LEFT_STICK, NUB_RIGHT_STICK, NUB_DPAD, NUB_MODES };
enum { LR_BUMPERS, LR_TRIGGERS, LR_MODES };

typedef struct {
    uint32_t lr;                /* LR_*                                       */
    uint32_t nub;               /* NUB_*                                      */
} PadConfig;

typedef struct {
    uint16_t buttons;           /* X_*                                        */
    uint8_t lt, rt;
    int16_t lx, ly, rx, ry;     /* right and up are positive                  */
} PadState;

/* Things a step asks its caller to do. */
#define PAD_ACT_CONFIG  1u      /* the layout changed (see PadLogic.cfg)      */
#define PAD_ACT_SCREEN  2u      /* switch the PSP's screen off or on          */
#define PAD_ACT_QUIT    4u      /* HOME + START was held long enough          */

#define PAD_QUIT_HOLD_US 1000000u

typedef struct {
    PadConfig cfg;
    uint32_t prev;              /* raw buttons of the previous step           */
    uint32_t ignore;            /* held since a HOME combo: not sent          */
    uint32_t home_since;
    int home_used;              /* a combo was made during this HOME press    */
    uint32_t guide_since;
    int guide_on;
    uint32_t quit_since;
    int quit_held, quit_sent;
    int centre_x, centre_y;     /* the nub's resting position                 */
    int cal_count, cal_x, cal_y;
} PadLogic;

void pad_init(PadLogic *p, const PadConfig *cfg);

/* One input sample. Returns PAD_ACT_* bits. now_us may wrap around. */
uint32_t pad_step(PadLogic *p, uint32_t raw, uint8_t nub_x, uint8_t nub_y,
                  uint32_t now_us, PadState *out);

/* How far HOME + START has been held: 0..100. */
int pad_quit_progress(const PadLogic *p, uint32_t now_us);

#endif
