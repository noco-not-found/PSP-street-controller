/* Draws the app's screen in every situation, as .raw pictures for a PC. */
#include <stdio.h>
#include <string.h>

#include "ui.h"

static uint32_t px[UI_STRIDE * UI_HEIGHT];

static void shot(const char *name, const PadStatus *s, int err, uint32_t wait, int battery, int charging)
{
    UiModel m;
    FILE *f;
    char path[64];

    ui_describe(s, err, wait, &m);
    m.battery = battery;
    m.charging = charging;
    ui_draw(px, &m);
    snprintf(path, sizeof(path), "%s.raw", name);
    f = fopen(path, "wb");
    fwrite(px, 1, sizeof(px), f);
    fclose(f);
}

int main(void)
{
    PadStatus s;

    ui_init();
    memset(&s, 0, sizeof(s));
    s.phase = PHASE_RUNNING;
    s.nub_x = s.nub_y = 128;
    shot("1_no_cable", &s, 0, 0, 82, 0);
    s.cable = 1;
    shot("2_connecting", &s, 0, 2000, 82, 0);
    shot("3_charge_only", &s, 0, 9000, 12, 0);
    s.requests = 3;
    shot("4_no_driver", &s, 0, 9000, 82, 1);
    s.attached = 1; s.player = 1;
    shot("5_connected", &s, 0, 0, 82, 1);
    s.raw = PSP_CROSS | PSP_L | PSP_LEFT | PSP_VOLUP; s.nub_x = 230; s.nub_y = 60;
    s.state.buttons = X_A | X_LB | X_LEFT; s.state.rx = 9;
    shot("6_playing", &s, 0, 0, 82, 1);
    s.raw = PSP_HOME | PSP_START; s.quit_progress = 60; s.nub_x = s.nub_y = 128;
    shot("7_quitting", &s, 0, 0, -1, 0);
    s.raw = PSP_HOME | PSP_TRIANGLE; s.quit_progress = 0; s.cfg.lr = 1; s.cfg.nub = 1;
    shot("8_home", &s, 0, 0, 100, 0);
    s.raw = PSP_HOLD;
    shot("9_hold", &s, 0, 0, 100, 0);
    memset(&s, 0, sizeof(s));
    shot("a_missing_prx", &s, (int)0x80010002, 0, 100, 0);
    shot("b_no_cfw", &s, (int)0x80020149, 0, 100, 0);
    s.phase = PHASE_FAILED; s.failed_step = 4; s.error = (int)0x80243004; s.nub_x = s.nub_y = 128;
    shot("c_usb_failed", &s, 0, 0, 100, 0);
    s.phase = PHASE_RUNNING; s.attached = 1; s.raw = 0xF3F9;
    s.state.buttons = 0xF7FF; s.state.lt = s.state.rt = 255; s.state.lx = s.state.rx = 5;
    shot("d_everything", &s, 0, 0, 5, 0);
    return 0;
}
