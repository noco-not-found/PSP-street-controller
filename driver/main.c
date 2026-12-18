/*
 * padusb.prx - makes the PSP a wired Xbox 360 controller.
 *
 * Two threads:
 *   PadInput  wakes for every input sample (about 180 a second), works out the
 *             controller state and nudges PadUsb if it changed.
 *   PadUsb    owns USB: brings it up, sends reports, listens to the PC, and
 *             takes it down again. Nothing else starts or stops USB, so there
 *             is only one order things can happen in.
 *
 * A report is queued only when there is something new to say, plus a repeat ten
 * times a second. That way the newest input never waits behind stale ones.
 *
 * The on_... functions are called by the firmware in interrupt context. They
 * only note what happened and wake PadUsb.
 */
#include <pspctrl.h>
#include <pspdisplay_kernel.h>
#include <pspintrman.h>
#include <pspkernel.h>
#include <pspsdk.h>
#include <string.h>

#include "padusb.h"
#include "x360_usb.h"

PSP_MODULE_INFO("PadUsbDriver", PSP_MODULE_KERNEL, 1, 0);

#define FUNCTION_NAME    "PspX360Pad"

#define EV_INPUT         0x01   /* the controller state changed               */
#define EV_ATTACH        0x02
#define EV_DETACH        0x04
#define EV_SENT          0x08   /* the report was fetched (or cancelled)      */
#define EV_RECEIVED      0x10
#define EV_STOP          0x20
#define EV_ALL           0x3F

#define SAMPLE_US        5555   /* the fastest the firmware samples input     */
#define REPEAT_US        100000
#define CONTROL_REPLIES  4

#define ERR_ARGUMENT     ((int)0x80000107)
#define ERR_STATE        ((int)0x80000020)

static SceUID g_events = -1, g_usb_thread = -1, g_input_thread = -1;
static volatile int g_stop;

static PadStatus g_status;
static PadLogic g_logic;

/* ---- event history ------------------------------------------------------- */

static PadEvent g_history[PAD_EVENTS];
static volatile uint32_t g_history_count;

static void note(uint32_t type, uint32_t a, uint32_t b, int32_t c)
{
    unsigned int intr = sceKernelCpuSuspendIntr();
    PadEvent *e = &g_history[g_history_count % PAD_EVENTS];

    e->time_us = sceKernelGetSystemTimeLow();
    e->type = type;
    e->a = a;
    e->b = b;
    e->c = c;
    g_history_count++;
    sceKernelCpuResumeIntr(intr);
}

/* ---- control requests ---------------------------------------------------- */

static UsbEndpoint g_endpoints[3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 2, 0, 0 } };
static UsbInterfaceSlot g_interface = { -1, 0, 1 };
static X360Descriptors g_hi, g_full;

/* A reply belongs to the firmware until its callback runs, so there are a few. */
static struct {
    UsbRequest req;
    volatile int busy;
} g_reply[CONTROL_REPLIES];
static uint8_t g_reply_data[CONTROL_REPLIES][X360_REPLY_MAX] __attribute__((aligned(64)));

static void on_reply_done(UsbRequest *req)
{
    int i;

    for (i = 0; i < CONTROL_REPLIES; i++)
        if (req == &g_reply[i].req)
            g_reply[i].busy = 0;
}

static int send_reply(const uint8_t *data, int len)
{
    int i, r;

    for (i = 0; i < CONTROL_REPLIES && g_reply[i].busy; i++)
        ;
    if (i == CONTROL_REPLIES)
        return -1;
    memcpy(g_reply_data[i], data, len);
    sceKernelDcacheWritebackRange(g_reply_data[i], X360_REPLY_MAX);
    memset(&g_reply[i].req, 0, sizeof(g_reply[i].req));
    g_reply[i].req.endpoint = &g_endpoints[0];
    g_reply[i].req.data = g_reply_data[i];
    g_reply[i].req.size = len;
    g_reply[i].req.done = on_reply_done;
    g_reply[i].busy = 1;
    r = sceUsbbdReqSend(&g_reply[i].req);
    if (r < 0) {
        g_reply[i].busy = 0;
        note(EVENT_REPLY_FAIL, (uint32_t)r, 0, 0);
        return -1;
    }
    return 0;
}

static int on_control(int recipient, int target, const UsbSetup *setup)
{
    uint8_t reply[X360_REPLY_MAX];
    int len, r;

    (void)recipient;
    if (setup == NULL || target < 0)
        return 0;               /* only telling us: it was already answered   */

    g_status.requests++;
    if (x360_is_driver_question(setup))
        g_status.driver_asked = 1;
    len = x360_control(setup, reply);
    r = len > 0 ? send_reply(reply, len) : len;
    note(EVENT_REQUEST,
         (uint32_t)setup->bmRequestType << 24 | (uint32_t)setup->bRequest << 16 | setup->wValue,
         (uint32_t)setup->wIndex << 16 | setup->wLength, r < 0 ? r : len);
    return r;
}

/* ---- the other firmware callbacks ---------------------------------------- */

static int on_set_interface(int interface, int setting)
{
    (void)interface; (void)setting;
    return 0;
}

static int on_attach(int speed)
{
    g_status.speed = speed;
    g_status.attached = 1;
    g_status.attaches++;
    note(EVENT_ATTACH, speed, 0, 0);
    sceKernelSetEventFlag(g_events, EV_ATTACH);
    return 0;
}

static void on_detach(void)
{
    g_status.attached = 0;
    g_status.player = 0;
    note(EVENT_DETACH, 0, 0, 0);
    sceKernelSetEventFlag(g_events, EV_DETACH);
}

static int on_start(int size, void *args)
{
    (void)size; (void)args;
    return 0;
}

static int on_stop(int size, void *args)
{
    (void)size; (void)args;
    return 0;
}

static UsbFunction g_function = {
    .name = FUNCTION_NAME,
    .endpoint_count = 3,
    .endpoints = g_endpoints,
    .interface = &g_interface,
    .device_hi = &g_hi.device,
    .config_hi = &g_hi.configuration,
    .device_full = &g_full.device,
    .config_full = &g_full.configuration,
    .strings = x360_strings,
    .control = on_control,
    .set_interface = on_set_interface,
    .attach = on_attach,
    .detach = on_detach,
    .configure = NULL,
    .start = on_start,
    .stop = on_stop,
    .next = NULL,
};

/* ---- reports to the PC, packets from the PC ------------------------------ */

static UsbRequest g_in, g_out;
static volatile int g_in_busy, g_out_busy;
static uint8_t g_in_data[64] __attribute__((aligned(64)));
static uint8_t g_out_data[64] __attribute__((aligned(64)));

static void on_sent(UsbRequest *req)
{
    (void)req;
    g_in_busy = 0;
    sceKernelSetEventFlag(g_events, EV_SENT);
}

static void on_received(UsbRequest *req)
{
    (void)req;
    g_out_busy = 0;
    sceKernelSetEventFlag(g_events, EV_RECEIVED);
}

static int send_report(const uint8_t report[X360_REPORT_SIZE])
{
    int r;

    memcpy(g_in_data, report, X360_REPORT_SIZE);
    sceKernelDcacheWritebackRange(g_in_data, sizeof(g_in_data));
    memset(&g_in, 0, sizeof(g_in));
    g_in.endpoint = &g_endpoints[1];
    g_in.data = g_in_data;
    g_in.size = X360_REPORT_SIZE;
    g_in.done = on_sent;
    g_in_busy = 1;
    r = sceUsbbdReqSend(&g_in);
    if (r < 0) {
        g_in_busy = 0;
        if (g_status.send_errors++ < 8)
            note(EVENT_SEND_FAIL, (uint32_t)r, 0, 0);
    }
    return r;
}

/* The Xbox driver sends the player light and rumble, and waits for them to be
   taken: so a request to receive is always open. */
static void listen(void)
{
    static int failures;
    int r;

    sceKernelDcacheWritebackRange(g_out_data, sizeof(g_out_data));
    sceKernelDcacheInvalidateRange(g_out_data, sizeof(g_out_data));
    memset(&g_out, 0, sizeof(g_out));
    g_out.endpoint = &g_endpoints[2];
    g_out.data = g_out_data;
    g_out.size = X360_PACKET;
    g_out.done = on_received;
    g_out_busy = 1;
    r = sceUsbbdReqRecv(&g_out);
    if (r < 0) {
        g_out_busy = 0;
        if (failures++ < 8)
            note(EVENT_RECV_FAIL, (uint32_t)r, 0, 0);
    }
}

static void read_packet(void)
{
    int player;

    if (g_out.result != 0 || g_out.transferred <= 0)
        return;
    sceKernelDcacheInvalidateRange(g_out_data, sizeof(g_out_data));
    player = x360_player_from_packet(g_out_data, g_out.transferred);
    if (g_status.received++ < 16 || player >= 0)
        note(EVENT_FROM_PC, (uint32_t)g_out_data[0] << 24 | (uint32_t)g_out_data[1] << 16 |
             (uint32_t)g_out_data[2] << 8 | g_out_data[3], g_out.transferred, 0);
    if (player >= 0)
        g_status.player = player;
}

/* ---- PadInput ------------------------------------------------------------ */

static int input_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;

    while (!g_stop) {
        SceCtrlData pad;
        PadState state;
        uint32_t now, actions;
        unsigned int intr;
        int changed;

        /* Returns when the next sample is there. */
        if (sceCtrlReadBufferPositive(&pad, 1) <= 0) {
            sceKernelDelayThread(SAMPLE_US);
            continue;
        }
        now = sceKernelGetSystemTimeLow();

        intr = sceKernelCpuSuspendIntr();
        actions = pad_step(&g_logic, pad.Buttons, pad.Lx, pad.Ly, now, &state);
        changed = memcmp(&state, &g_status.state, sizeof(state)) != 0;
        g_status.state = state;
        g_status.raw = pad.Buttons;
        g_status.nub_x = pad.Lx;
        g_status.nub_y = pad.Ly;
        g_status.cfg = g_logic.cfg;
        g_status.quit_progress = pad_quit_progress(&g_logic, now);
        if (actions & PAD_ACT_CONFIG)
            g_status.config_changes++;
        if (actions & PAD_ACT_SCREEN)
            g_status.screen_presses++;
        if (actions & PAD_ACT_QUIT)
            g_status.quit = 1;
        sceKernelCpuResumeIntr(intr);

        if (changed)
            sceKernelSetEventFlag(g_events, EV_INPUT);
    }
    return 0;
}

/* ---- PadUsb -------------------------------------------------------------- */

static int g_registered, g_bus_started, g_function_started, g_activated;

static int step(uint32_t which, int result)
{
    note(EVENT_STEP, which, (uint32_t)result, 0);
    if (result < 0) {
        g_status.failed_step = which;
        g_status.error = result;
    }
    return result;
}

static int usb_up(void)
{
    x360_fill(&g_hi);
    x360_fill(&g_full);

    if (step(STEP_REGISTER, sceUsbbdRegister(&g_function)) < 0)
        return -1;
    g_registered = 1;

    /* An error here can mean that the bus is running already, which is fine:
       if it is not, the next step fails and says so. */
    {
        int r = sceUsbStart(USB_BUS_NAME, 0, 0);
        note(EVENT_STEP, STEP_BUS, (uint32_t)r, 0);
        g_bus_started = r >= 0;
    }
    if (step(STEP_DRIVER, sceUsbStart(FUNCTION_NAME, 0, 0)) < 0)
        return -1;
    g_function_started = 1;
    if (step(STEP_ACTIVATE, sceUsbActivate(X360_PRODUCT_ID)) < 0)
        return -1;
    g_activated = 1;
    return 0;
}

static void usb_down(void)
{
    if (g_activated) {
        sceUsbbdReqCancelAll(&g_endpoints[1]);
        sceUsbbdReqCancelAll(&g_endpoints[2]);
        sceUsbDeactivate(X360_PRODUCT_ID);
    }
    g_activated = 0;
    if (g_function_started)
        sceUsbStop(FUNCTION_NAME, 0, 0);
    g_function_started = 0;
    if (g_bus_started)
        sceUsbStop(USB_BUS_NAME, 0, 0);
    g_bus_started = 0;
    if (g_registered)
        sceUsbbdUnregister(&g_function);
    g_registered = 0;
    g_status.attached = 0;
    g_status.cable = 0;
}

static void serve(void)
{
    uint8_t last[X360_REPORT_SIZE];
    uint32_t last_time = 0;
    int resend = 1;

    while (!g_stop) {
        uint8_t report[X360_REPORT_SIZE];
        PadState state;
        SceUInt timeout = REPEAT_US;
        u32 events = 0;
        uint32_t now;
        unsigned int intr;

        sceKernelWaitEventFlag(g_events, EV_ALL, PSP_EVENT_WAITOR, &events, &timeout);
        sceKernelClearEventFlag(g_events, ~(events & (EV_ALL & ~EV_STOP)));
        if (g_stop)
            break;
        g_status.cable = (sceUsbGetState() & USB_STATE_CABLE) != 0;

        if (events & EV_RECEIVED)
            read_packet();
        if (events & EV_SENT) {
            if (g_in.result == 0)
                g_status.sent++;
            else
                resend = 1;
        }
        if (events & (EV_ATTACH | EV_DETACH))
            resend = 1;
        if (!g_status.attached)
            continue;

        if (!g_out_busy)
            listen();
        if (g_in_busy)
            continue;           /* EV_SENT wakes us, then the newest state goes */

        intr = sceKernelCpuSuspendIntr();
        state = g_status.state;
        sceKernelCpuResumeIntr(intr);
        x360_report(&state, report);
        now = sceKernelGetSystemTimeLow();
        if (!resend && now - last_time < REPEAT_US &&
            memcmp(report, last, sizeof(report)) == 0)
            continue;
        if (send_report(report) < 0) {
            sceKernelDelayThread(5000);
            resend = 1;
            continue;
        }
        memcpy(last, report, sizeof(report));
        last_time = now;
        resend = 0;
    }
}

static int usb_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;

    if (usb_up() < 0) {
        usb_down();
        g_status.phase = PHASE_FAILED;
        return 0;
    }
    g_status.phase = PHASE_RUNNING;
    serve();
    usb_down();
    g_status.phase = PHASE_STOPPED;
    return 0;
}

/* ---- calls from the app -------------------------------------------------- */

/* User mode may only hand over its own memory. */
static int user_memory(const void *p, uint32_t size)
{
    uint32_t a = (uint32_t)p;

    return p != NULL && !((a | size | (a + size)) & 0x80000000u);
}

static SceUID launch(const char *name, SceKernelThreadEntry entry, int priority)
{
    SceUID id = sceKernelCreateThread(name, entry, priority, 0x2000, 0, NULL);
    int r;

    if (id < 0)
        return id;
    r = sceKernelStartThread(id, 0, NULL);
    if (r < 0) {
        sceKernelDeleteThread(id);
        return r;
    }
    return id;
}

static void finish(SceUID *id)
{
    SceUInt timeout = 3000000;

    if (*id < 0)
        return;
    if (sceKernelWaitThreadEnd(*id, &timeout) < 0)
        sceKernelTerminateThread(*id);
    sceKernelDeleteThread(*id);
    *id = -1;
}

static int g_old_cycle, g_old_mode, g_backlight = -1;

static void backlight(int on)
{
    int level = 0, unused = 0;

    if (!on && g_backlight < 0) {
        sceDisplayGetBrightness(&level, &unused);
        g_backlight = level > 0 ? level : 70;
        sceDisplaySetBrightness(0, 0);
    } else if (on && g_backlight >= 0) {
        sceDisplaySetBrightness(g_backlight, 0);
        g_backlight = -1;
    }
}

static int stop(void)
{
    if (g_usb_thread < 0 && g_input_thread < 0)
        return 0;
    g_stop = 1;
    sceKernelSetEventFlag(g_events, EV_STOP);
    finish(&g_input_thread);
    finish(&g_usb_thread);
    sceCtrlSetSamplingCycle(g_old_cycle);
    sceCtrlSetSamplingMode(g_old_mode);
    backlight(1);
    return 0;
}

int padStart(const PadConfig *cfg)
{
    PadConfig copy;
    int k1, r = 0;

    if (!user_memory(cfg, sizeof(*cfg)))
        return ERR_ARGUMENT;
    copy = *cfg;
    k1 = pspSdkSetK1(0);
    if (g_events < 0 || g_usb_thread >= 0) {
        pspSdkSetK1(k1);
        return ERR_STATE;
    }

    memset(&g_status, 0, sizeof(g_status));
    g_status.version = PADUSB_VERSION;
    g_status.phase = PHASE_STARTING;
    pad_init(&g_logic, &copy);
    g_status.cfg = g_logic.cfg;
    g_stop = 0;
    sceKernelClearEventFlag(g_events, 0);

    g_old_cycle = g_old_mode = 0;
    sceCtrlGetSamplingCycle(&g_old_cycle);
    sceCtrlGetSamplingMode(&g_old_mode);
    sceCtrlSetSamplingCycle(SAMPLE_US);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    /* Smaller numbers run first: both go before the app's drawing. */
    g_input_thread = launch("PadInput", input_thread, 0x10);
    g_usb_thread = launch("PadUsb", usb_thread, 0x11);
    if (g_input_thread < 0 || g_usb_thread < 0) {
        r = g_input_thread < 0 ? g_input_thread : g_usb_thread;
        stop();
        step(STEP_THREAD, r);
        g_status.phase = PHASE_FAILED;
    }
    pspSdkSetK1(k1);
    return r;
}

int padStop(void)
{
    int k1 = pspSdkSetK1(0), r = stop();

    pspSdkSetK1(k1);
    return r;
}

int padGetStatus(PadStatus *out)
{
    unsigned int intr;

    if (!user_memory(out, sizeof(*out)))
        return ERR_ARGUMENT;
    intr = sceKernelCpuSuspendIntr();
    *out = g_status;
    sceKernelCpuResumeIntr(intr);
    return 0;
}

int padGetEvents(PadEvent *out, int max, uint32_t *from)
{
    unsigned int intr;
    int n = 0;

    if (max <= 0 || max > PAD_EVENTS || !user_memory(out, max * sizeof(*out)) ||
        !user_memory(from, sizeof(*from)))
        return ERR_ARGUMENT;
    intr = sceKernelCpuSuspendIntr();
    if (g_history_count - *from > PAD_EVENTS)
        *from = g_history_count > PAD_EVENTS ? g_history_count - PAD_EVENTS : 0;
    while (*from != g_history_count && n < max)
        out[n++] = g_history[(*from)++ % PAD_EVENTS];
    sceKernelCpuResumeIntr(intr);
    return n;
}

int padSetBacklight(int on)
{
    int k1 = pspSdkSetK1(0);

    backlight(on);
    pspSdkSetK1(k1);
    return 0;
}

/* ---- the module ---------------------------------------------------------- */

int module_start(SceSize args, void *argp)
{
    (void)args; (void)argp;
    g_events = sceKernelCreateEventFlag("PadEvents", PSP_EVENT_WAITMULTIPLE, 0, NULL);
    return g_events < 0 ? g_events : 0;
}

int module_stop(SceSize args, void *argp)
{
    (void)args; (void)argp;
    stop();
    if (g_events >= 0)
        sceKernelDeleteEventFlag(g_events);
    g_events = -1;
    return 0;
}
