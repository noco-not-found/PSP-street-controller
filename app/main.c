/*
 * PSP Pad: the app you start on the PSP.
 *
 * It loads padusb.prx (the actual controller, see driver/), shows what is going
 * on, remembers the layout in pad.cfg and keeps a history in log.txt.
 * The controller does not depend on anything drawn here.
 */
#include <pspctrl.h>
#include <pspdisplay.h>
#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <psppower.h>
#include <kubridge.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "padusb.h"
#include "ui.h"

/* Which header has these depends on the age of the PSP SDK. */
int sceImposeGetHomePopup(void);
int sceImposeSetHomePopup(int value);

PSP_MODULE_INFO("PSP_Pad", PSP_MODULE_USER, 2, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(1024);

#define FRAME_US       33000
#define LOG_MAX_BYTES  (128 * 1024)
#define VRAM           ((uint32_t *)0x44000000)

static volatile int g_quit;
static char g_folder[200];
static char g_log_text[4096];
static int g_log_len;

/* ---- files --------------------------------------------------------------- */

static const char *in_folder(const char *name)
{
    static char path[256];

    snprintf(path, sizeof(path), "%s%s", g_folder, name);
    return path;
}

static void log_line(const char *format, ...)
{
    va_list ap;
    int n;

    if (g_log_len > (int)sizeof(g_log_text) - 160)
        return;
    n = snprintf(g_log_text + g_log_len, 16, "%8u ", (unsigned)(sceKernelGetSystemTimeLow() / 1000));
    g_log_len += n;
    va_start(ap, format);
    n = vsnprintf(g_log_text + g_log_len, 140, format, ap);
    va_end(ap);
    g_log_len += n < 139 ? n : 139;
    g_log_text[g_log_len++] = '\r';
    g_log_text[g_log_len++] = '\n';
}

static void log_save(void)
{
    SceIoStat stat;
    int flags = PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND;
    SceUID f;

    if (g_log_len == 0)
        return;
    memset(&stat, 0, sizeof(stat));
    if (sceIoGetstat(in_folder("log.txt"), &stat) >= 0 && stat.st_size > LOG_MAX_BYTES)
        flags = PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC;
    f = sceIoOpen(in_folder("log.txt"), flags, 0777);
    if (f >= 0) {
        sceIoWrite(f, g_log_text, g_log_len);
        sceIoClose(f);
    }
    g_log_len = 0;
}

static void config_load(PadConfig *c)
{
    char text[64];
    unsigned lr, nub;
    SceUID f = sceIoOpen(in_folder("pad.cfg"), PSP_O_RDONLY, 0777);
    int n;

    c->lr = LR_BUMPERS;
    c->nub = NUB_LEFT_STICK;
    if (f < 0)
        return;
    n = sceIoRead(f, text, sizeof(text) - 1);
    sceIoClose(f);
    text[n > 0 ? n : 0] = '\0';
    if (sscanf(text, "lr=%u nub=%u", &lr, &nub) == 2 && lr < LR_MODES && nub < NUB_MODES) {
        c->lr = lr;
        c->nub = nub;
    }
}

static void config_save(const PadConfig *c)
{
    char text[64];
    int n = snprintf(text, sizeof(text), "lr=%u nub=%u\r\n", (unsigned)c->lr, (unsigned)c->nub);
    SceUID f = sceIoOpen(in_folder("pad.cfg"), PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);

    if (f < 0)
        return;
    sceIoWrite(f, text, n);
    sceIoClose(f);
}

/* ---- the driver ---------------------------------------------------------- */

static SceUID g_module = -1;

static int driver_load(const PadConfig *cfg)
{
    SceIoStat stat;
    int status = 0, r;

    r = sceIoGetstat(in_folder("padusb.prx"), &stat);
    if (r < 0) {
        log_line("padusb.prx: %08X", (unsigned)r);
        return (int)0x80010002;         /* "no such file", whatever the card says */
    }
    /* Custom firmware offers this call for loading kernel modules; where it is
       missing, the plain one may still be allowed. */
    g_module = kuKernelLoadModule(in_folder("padusb.prx"), 0, NULL);
    log_line("load (CFW call): %08X", (unsigned)g_module);
    if (g_module < 0) {
        g_module = sceKernelLoadModule(in_folder("padusb.prx"), 0, NULL);
        log_line("load (plain call): %08X", (unsigned)g_module);
    }
    if (g_module < 0)
        return g_module;
    r = sceKernelStartModule(g_module, 0, NULL, &status, NULL);
    log_line("start: %08X, status %08X", (unsigned)r, (unsigned)status);
    if (r < 0 || status < 0) {
        sceKernelUnloadModule(g_module);
        g_module = -1;
        return r < 0 ? r : status;
    }
    r = padStart(cfg);
    log_line("padStart: %08X", (unsigned)r);
    return r < 0 ? r : 0;
}

static void driver_unload(void)
{
    int status = 0, r;

    if (g_module < 0)
        return;
    padStop();
    r = sceKernelStopModule(g_module, 0, NULL, &status, NULL);
    if (r >= 0)
        r = sceKernelUnloadModule(g_module);
    log_line("stopped: %08X", (unsigned)r);
    g_module = -1;
}

static void log_events(void)
{
    static PadEvent events[16];
    static uint32_t next;
    int i, n = padGetEvents(events, 16, &next);

    for (i = 0; i < n; i++) {
        const PadEvent *e = &events[i];
        unsigned at = e->time_us / 1000;

        switch (e->type) {
        case EVENT_REQUEST:
            log_line("@%u PC asks type=%02X req=%02X value=%04X index=%04X length=%u -> %d", at,
                     (unsigned)(e->a >> 24), (unsigned)(e->a >> 16 & 0xFF), (unsigned)(e->a & 0xFFFF),
                     (unsigned)(e->b >> 16), (unsigned)(e->b & 0xFFFF), (int)e->c);
            break;
        case EVENT_ATTACH:
            log_line("@%u connected, %s speed", at, e->a == 2 ? "high" : "full");
            break;
        case EVENT_DETACH:
            log_line("@%u disconnected", at);
            break;
        case EVENT_FROM_PC:
            log_line("@%u packet from PC: %08X, %u bytes", at, (unsigned)e->a, (unsigned)e->b);
            break;
        case EVENT_STEP:
            log_line("@%u USB step %u: %08X", at, (unsigned)e->a, (unsigned)e->b);
            break;
        default:
            log_line("@%u error %u: %08X", at, (unsigned)e->type, (unsigned)e->a);
            break;
        }
    }
}

/* ---- leaving ------------------------------------------------------------- */

static int on_leave(int a, int b, void *c)
{
    (void)a; (void)b; (void)c;
    g_quit = 1;
    return 0;
}

static int callback_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    sceKernelRegisterExitCallback(sceKernelCreateCallback("Exit", on_leave, NULL));
    sceKernelSleepThreadCB();
    return 0;
}

/* Without the driver, the app has to read the buttons itself to be able to quit. */
static void read_buttons_plainly(PadStatus *s)
{
    SceCtrlData pad;

    if (sceCtrlPeekBufferPositive(&pad, 1) > 0)
        s->raw = pad.Buttons & ~PSP_HOLD;
}

/* ---- main ---------------------------------------------------------------- */

static void show(const UiModel *m)
{
    /* Drawn in ordinary memory, because mixing colours in video memory is slow. */
    static uint32_t picture[UI_STRIDE * UI_HEIGHT] __attribute__((aligned(64)));
    static int back;
    uint32_t *frame = VRAM + back * UI_STRIDE * UI_HEIGHT;

    ui_draw(picture, m);
    memcpy(frame, picture, sizeof(picture));
    sceDisplaySetFrameBuf(frame, UI_STRIDE, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    back ^= 1;
}

int main(int argc, char *argv[])
{
    static PadStatus status;
    static UiModel model, drawn;
    PadConfig cfg;
    uint32_t config_changes = 0, screen_presses = 0, cable_since = 0, slow_since = 0;
    int load_error, home_popup, screen_on = 1, first = 1, had_cable = 0;
    int battery = -1, charging = 0;
    char *slash;
    SceUID callbacks;

    if (argc > 0 && argv[0])
        snprintf(g_folder, sizeof(g_folder), "%s", argv[0]);
    slash = strrchr(g_folder, '/');
    if (slash)
        slash[1] = '\0';
    else
        g_folder[0] = '\0';

    callbacks = sceKernelCreateThread("PadCallbacks", callback_thread, 0x11, 0x1000,
                                      PSP_THREAD_ATTR_USER, NULL);
    if (callbacks >= 0)
        sceKernelStartThread(callbacks, 0, NULL);

    sceDisplaySetMode(0, UI_WIDTH, UI_HEIGHT);
    ui_init();
    log_line("---- PSP Pad 2.0, firmware %08X", (unsigned)sceKernelDevkitVersion());

    config_load(&cfg);
    load_error = driver_load(&cfg);

    /* HOME is a controller button here, so it must not open the quit dialog.
       If the driver is not running, the dialog stays: it is the way out. */
    home_popup = sceImposeGetHomePopup();
    if (!load_error)
        sceImposeSetHomePopup(0);

    while (!g_quit) {
        uint32_t now = sceKernelGetSystemTimeLow();

        if (g_module >= 0)
            padGetStatus(&status);
        else
            read_buttons_plainly(&status);

        if (first || now - slow_since >= 2000000) {
            slow_since = now;
            battery = scePowerIsBatteryExist() ? scePowerGetBatteryLifePercent() : -1;
            charging = scePowerIsBatteryCharging() == 1;
            /* Stay awake while there is a cable; without one, let the PSP doze off. */
            if (status.cable)
                scePowerTick(screen_on ? PSP_POWER_TICK_ALL : PSP_POWER_TICK_SUSPEND);
            if (g_module >= 0)
                log_events();
            log_save();
        }

        if (status.cable != (uint32_t)had_cable || status.attached)
            cable_since = now;
        had_cable = status.cable;

        if (status.config_changes != config_changes) {
            config_changes = status.config_changes;
            config_save(&status.cfg);
        }
        if (status.screen_presses != screen_presses) {
            if ((status.screen_presses - screen_presses) & 1) {
                screen_on = !screen_on;
                padSetBacklight(screen_on);
            }
            screen_presses = status.screen_presses;
        }
        if (status.quit)
            break;

        ui_describe(&status, load_error, (now - cable_since) / 1000, &model);
        model.battery = battery;
        model.charging = charging;
        if (screen_on && (first || memcmp(&model, &drawn, sizeof(model)) != 0)) {
            show(&model);
            memcpy(&drawn, &model, sizeof(drawn));
        }
        first = 0;
        sceKernelDelayThread(FRAME_US);
    }

    if (g_module >= 0)
        log_events();
    driver_unload();
    if (home_popup >= 0)
        sceImposeSetHomePopup(home_popup);
    log_save();
    sceKernelExitGame();
    return 0;
}
