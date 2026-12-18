/*
 * The app's one screen. Draws into a plain 480x272 picture, so the same code
 * can be run on a PC to look at it (tests/ui_shots.c).
 */
#ifndef UI_H
#define UI_H

#include "padusb.h"

#define UI_WIDTH   480
#define UI_HEIGHT  272
#define UI_STRIDE  512

typedef enum { TONE_WAIT, TONE_GOOD, TONE_BAD } UiTone;

typedef struct {
    UiTone tone;
    char title[48];
    char detail[80];
    uint32_t raw;
    uint32_t nub_x, nub_y;
    PadState state;
    PadConfig cfg;
    int live;                   /* the PC is listening                       */
    int player;
    int quit_progress;
    int battery;                /* 0-100, -1: none                           */
    int charging;
} UiModel;

/* Puts the situation into words. load_error: why padusb.prx is not running (0:
   it is). waiting_ms: how long the cable has been in without a connection. */
void ui_describe(const PadStatus *s, int load_error, uint32_t waiting_ms, UiModel *m);

void ui_init(void);
void ui_draw(uint32_t *pixels, const UiModel *m);

#endif
