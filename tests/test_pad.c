/* Runs on a PC, not on the PSP: "./build.sh test" in the folder above. */
#include <stdio.h>
#include <string.h>

#include "pad_logic.h"
#include "x360_usb.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { failures++; \
    printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

#define STEP_US 5555u
static PadLogic p;
static uint32_t t;
static PadState s;

static uint32_t step(uint32_t raw, int x, int y)
{
    t += STEP_US;
    return pad_step(&p, raw, (uint8_t)x, (uint8_t)y, t, &s);
}

static void fresh(uint32_t lr, uint32_t nub)
{
    PadConfig c = { lr, nub };
    int i;

    pad_init(&p, &c);
    for (i = 0; i < 20; i++)
        step(0, 128, 128);
}

static void test_buttons(void)
{
    static const struct { uint32_t psp; uint16_t xbox; } map[] = {
        { PSP_CROSS, X_A }, { PSP_CIRCLE, X_B }, { PSP_SQUARE, X_X }, { PSP_TRIANGLE, X_Y },
        { PSP_L, X_LB }, { PSP_R, X_RB }, { PSP_START, X_START }, { PSP_SELECT, X_BACK },
        { PSP_UP, X_UP }, { PSP_DOWN, X_DOWN }, { PSP_LEFT, X_LEFT }, { PSP_RIGHT, X_RIGHT },
    };
    uint32_t all = 0;
    uint16_t want = 0;
    unsigned i;

    fresh(LR_BUMPERS, NUB_LEFT_STICK);
    for (i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        CHECK(step(map[i].psp, 128, 128) == 0);
        CHECK(s.buttons == map[i].xbox);
        CHECK(s.lt == 0 && s.rt == 0 && s.lx == 0 && s.ly == 0);
        all |= map[i].psp;
        want |= map[i].xbox;
        step(0, 128, 128);
        CHECK(s.buttons == 0);
    }
    step(all, 128, 128);
    CHECK(s.buttons == want);
}

static void test_shoulders(void)
{
    fresh(LR_TRIGGERS, NUB_LEFT_STICK);
    step(PSP_L, 128, 128);
    CHECK(s.lt == 255 && s.rt == 0 && s.buttons == 0);
    step(PSP_L | PSP_VOLDOWN, 128, 128);
    CHECK(s.lt == 0 && s.buttons == X_LB);

    fresh(LR_BUMPERS, NUB_LEFT_STICK);
    step(PSP_R | PSP_VOLDOWN, 128, 128);
    CHECK(s.rt == 255 && s.buttons == 0);
}

static void test_sticks(void)
{
    int x, y;

    fresh(LR_BUMPERS, NUB_LEFT_STICK);
    step(0, 255, 128); CHECK(s.lx == 32767 && s.ly == 0);
    step(0, 0, 128);   CHECK(s.lx == -32767 && s.ly == 0);
    step(0, 128, 0);   CHECK(s.ly == 32767 && s.lx == 0);      /* up is positive */
    step(0, 128, 255); CHECK(s.ly == -32767);
    step(0, 140, 118); CHECK(s.lx == 0 && s.ly == 0);          /* dead zone */
    step(0, 152, 128); CHECK(s.lx > 0 && s.lx < 2000);         /* starts gently */

    for (x = 0, y = -1; x < 256; x++) {                        /* never goes backwards */
        step(0, x, 128);
        CHECK(x == 0 || s.lx >= y);
        y = s.lx;
    }
    for (x = 0; x < 256; x += 5)                               /* never outside the circle */
        for (y = 0; y < 256; y += 5) {
            step(0, x, y);
            CHECK((double)s.lx * s.lx + (double)s.ly * s.ly <= 32767.0 * 32767.0 * 1.03);
            CHECK((x - 128) * s.lx >= 0 && (128 - y) * s.ly >= 0);
        }

    step(PSP_VOLUP, 255, 128); CHECK(s.rx == 32767 && s.lx == 0);
    fresh(LR_BUMPERS, NUB_RIGHT_STICK);
    step(0, 255, 128);         CHECK(s.rx == 32767 && s.lx == 0);
    step(PSP_VOLUP, 255, 128); CHECK(s.lx == 32767 && s.rx == 0);

    fresh(LR_BUMPERS, NUB_DPAD);
    step(0, 255, 128); CHECK(s.buttons == X_RIGHT && s.lx == 0);
    step(0, 220, 36);  CHECK(s.buttons == (X_RIGHT | X_UP));
    step(0, 128, 255); CHECK(s.buttons == X_DOWN);
    step(0, 150, 128); CHECK(s.buttons == 0);
    step(PSP_HOLD, 255, 128); CHECK(s.buttons == 0);
}

static void test_calibration(void)
{
    PadConfig c = { 0, 0 };
    int i;

    pad_init(&p, &c);                                          /* a worn nub */
    for (i = 0; i < 20; i++) step(0, 110, 150);
    CHECK(p.centre_x == 110 && p.centre_y == 150);
    step(0, 110, 150); CHECK(s.lx == 0 && s.ly == 0);
    step(0, 255, 150); CHECK(s.lx == 32767);

    pad_init(&p, &c);                                          /* held at start */
    for (i = 0; i < 40; i++) step(0, 250, 128);
    CHECK(s.lx == 32767);
    for (i = 0; i < 20; i++) step(0, 130, 126);
    CHECK(p.centre_x == 130 && p.centre_y == 126);
}

static void test_home(void)
{
    int i;

    fresh(LR_BUMPERS, NUB_LEFT_STICK);                         /* tap: Guide */
    for (i = 0; i < 10; i++) { step(PSP_HOME, 128, 128); CHECK(s.buttons == 0); }
    step(0, 128, 128); CHECK(s.buttons == X_GUIDE);
    for (i = 0; i < 30; i++) step(0, 128, 128);
    CHECK(s.buttons == 0);

    for (i = 0; i < 200; i++) step(PSP_HOME, 128, 128);        /* long hold: nothing */
    step(0, 128, 128); CHECK(s.buttons == 0);

    step(PSP_HOME, 128, 128);                                  /* combos */
    CHECK(step(PSP_HOME | PSP_TRIANGLE, 128, 128) == PAD_ACT_CONFIG);
    CHECK(p.cfg.lr == LR_TRIGGERS && s.buttons == 0);
    CHECK(step(PSP_HOME | PSP_TRIANGLE, 128, 128) == 0);       /* once per press */
    step(PSP_TRIANGLE, 128, 128); CHECK(s.buttons == 0);       /* must not leak Y or Guide */
    step(0, 128, 128);            CHECK(s.buttons == 0);
    step(PSP_TRIANGLE, 128, 128); CHECK(s.buttons == X_Y);
    step(0, 128, 128);

    step(PSP_HOME, 128, 128);
    CHECK(step(PSP_HOME | PSP_SQUARE, 128, 128) == PAD_ACT_CONFIG && p.cfg.nub == NUB_RIGHT_STICK);
    step(PSP_HOME, 128, 128);
    CHECK(step(PSP_HOME | PSP_CIRCLE, 128, 128) == PAD_ACT_SCREEN);
    step(PSP_HOME | PSP_L, 128, 128); CHECK(s.buttons == X_L3);
    step(PSP_HOME | PSP_R, 128, 128); CHECK(s.buttons == X_R3);
    step(0, 128, 128);

    {                                                          /* quitting */
        uint32_t acts = 0, first = 0;
        for (i = 0; i < 400; i++) {
            uint32_t a = step(PSP_HOME | PSP_START, 128, 128);
            if (a & PAD_ACT_QUIT) { acts++; if (!first) first = i * STEP_US; }
            CHECK(s.buttons == 0);
        }
        CHECK(acts == 1 && first >= 990000 && first <= 1010000);
        CHECK(pad_quit_progress(&p, t) == 100);
    }
    fresh(LR_BUMPERS, NUB_LEFT_STICK);                         /* START alone never quits */
    for (i = 0; i < 400; i++) CHECK(step(PSP_START, 128, 128) == 0);
    CHECK(s.buttons == X_START);

    t = 0xFFFFFFFFu - 3 * STEP_US;                             /* the clock wraps */
    for (i = 0; i < 8; i++) step(PSP_HOME, 128, 128);
    step(0, 128, 128); CHECK(s.buttons == X_GUIDE);
}

static void test_report(void)
{
    PadState st = { X_A | X_UP | X_GUIDE, 0x12, 0x34, 0x0102, -2, 32767, -32767 };
    uint8_t r[X360_REPORT_SIZE];
    static const uint8_t want[X360_REPORT_SIZE] = {
        0, 20, 0x01, 0x14, 0x12, 0x34, 0x02, 0x01, 0xFE, 0xFF, 0xFF, 0x7F, 0x01, 0x80,
    };

    x360_report(&st, r);
    CHECK(memcmp(r, want, sizeof(want)) == 0);

    CHECK(x360_player_from_packet((const uint8_t *)"\x01\x03\x02", 3) == 1);
    CHECK(x360_player_from_packet((const uint8_t *)"\x01\x03\x09", 3) == 4);
    CHECK(x360_player_from_packet((const uint8_t *)"\x01\x03\x00", 3) == 0);
    CHECK(x360_player_from_packet((const uint8_t *)"\x00\x08\x00\xFF\xFF\x00\x00\x00", 8) == -1);
    CHECK(x360_player_from_packet((const uint8_t *)"\x01\x03", 2) == -1);
}

static void test_control(void)
{
    uint8_t b[X360_REPLY_MAX];
    UsbSetup os  = { 0x80, 0x06, 0x03EE, 0, 18 };
    UsbSetup hdr = { 0xC0, 0x20, 0, 4, 16 };
    UsbSetup all = { 0xC0, 0x20, 0, 4, 40 };
    UsbSetup props = { 0xC1, 0x20, 0, 5, 10 };
    UsbSetup bos = { 0x80, 0x06, 0x0F00, 0, 5 };
    UsbSetup serial = { 0xC0, 0x01, 0, 0, 4 };

    CHECK(x360_control(&os, b) == 18);
    CHECK(memcmp(b, "\x12\x03M\0S\0F\0T\0" "1\0" "0\0" "0\0\x20\0", 18) == 0);
    CHECK(x360_control(&hdr, b) == 16 && b[0] == 40 && b[6] == 4 && b[8] == 1);
    CHECK(x360_control(&all, b) == 40 && b[16] == 0 && memcmp(b + 18, "XUSB10\0\0", 8) == 0);
    CHECK(x360_is_driver_question(&all) && !x360_is_driver_question(&os));
    CHECK(x360_control(&props, b) == -1);
    CHECK(x360_control(&bos, b) == -1);
    CHECK(x360_control(&serial, b) == 4);
}

int main(void)
{
    test_buttons();
    test_shoulders();
    test_sticks();
    test_calibration();
    test_home();
    test_report();
    test_control();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
