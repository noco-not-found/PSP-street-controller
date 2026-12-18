/*
 * padusb.prx: the kernel module that is the controller. The app (EBOOT.PBP)
 * loads it, starts it, and reads its status to draw the screen.
 */
#ifndef PADUSB_H
#define PADUSB_H

#include "pad_logic.h"

#define PADUSB_VERSION 1

/* PadStatus.phase */
#define PHASE_STOPPED   0
#define PHASE_STARTING  1
#define PHASE_RUNNING   2
#define PHASE_FAILED    3

/* PadStatus.failed_step */
#define STEP_REGISTER   1
#define STEP_BUS        2
#define STEP_DRIVER     3
#define STEP_ACTIVATE   4
#define STEP_THREAD     5

typedef struct {
    uint32_t version;
    uint32_t phase;
    uint32_t failed_step;
    int32_t error;              /* the firmware's error code for failed_step  */
    uint32_t cable;             /* USB power is there                         */
    uint32_t requests;          /* questions the PC has asked so far          */
    uint32_t driver_asked;      /* ...which included "which driver?"          */
    uint32_t attached;          /* the PC has loaded a driver and uses us     */
    uint32_t attaches;          /* how many times that has happened           */
    uint32_t speed;             /* 1: full speed, 2: high speed               */
    int32_t player;             /* 1-4 once the PC has assigned it            */
    uint32_t sent, send_errors, received;
    uint32_t raw;               /* PSP buttons held now                       */
    uint32_t nub_x, nub_y;
    PadState state;             /* what the PC is told                        */
    PadConfig cfg;
    uint32_t config_changes;    /* counts HOME + triangle / square            */
    uint32_t screen_presses;    /* counts HOME + circle                       */
    uint32_t quit;
    uint32_t quit_progress;     /* 0..100                                     */
} PadStatus;

/* A short history for log.txt, so a problem can be read afterwards. */
#define EVENT_REQUEST    1      /* a: type, request, value; b: index, length; c: answer */
#define EVENT_ATTACH     2      /* a: speed                                   */
#define EVENT_DETACH     3
#define EVENT_FROM_PC    4      /* a: first bytes of a packet; b: length      */
#define EVENT_SEND_FAIL  5      /* a: error                                   */
#define EVENT_RECV_FAIL  6      /* a: error                                   */
#define EVENT_STEP       7      /* a: STEP_*; b: result                       */
#define EVENT_REPLY_FAIL 8      /* a: error                                   */

typedef struct {
    uint32_t time_us, type, a, b;
    int32_t c;
} PadEvent;

#define PAD_EVENTS 128

/* All of these return a negative number on failure. */
int padStart(const PadConfig *cfg);
int padStop(void);
int padGetStatus(PadStatus *out);
/* Copies events number *from and later; moves *from on. Returns how many. */
int padGetEvents(PadEvent *out, int max, uint32_t *from);
int padSetBacklight(int on);

#endif
