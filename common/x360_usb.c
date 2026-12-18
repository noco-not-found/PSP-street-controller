#include <string.h>

#include "x360_usb.h"

/*
 * How Windows finds the driver.
 *
 * A real Xbox 360 pad is recognised by Microsoft's vendor ID, which the PSP's
 * firmware will not let us use. Windows has a second way in: it asks every new
 * device for string number 0xEE. If the answer is "MSFT100" plus a request code,
 * it then uses that code to ask for a "compatible ID". We answer XUSB10, and
 * Windows' own xusb22.inf maps USB\MS_COMP_XUSB10 to the Xbox 360 driver.
 */
#define MS_REQUEST_CODE   0x20
#define MS_STRING_INDEX   0xEE
#define MS_COMPAT_ID      0x0004

#define REQ_GET_DESCRIPTOR 0x06
#define DESC_STRING        0x03

/*
 * The table also goes to the firmware: some versions answer string requests
 * from it without asking us, others pass 0xEE on to x360_control().
 */
const UsbStringDesc x360_strings[2] __attribute__((aligned(64))) = {
    { 18, DESC_STRING, { 'M', 'S', 'F', 'T', '1', '0', '0', MS_REQUEST_CODE } },
    { 0, 0, { 0 } },
};

static const uint8_t k_compat_id[40] = {
    40, 0, 0, 0,                        /* length                              */
    0x00, 0x01,                         /* version 1.0                         */
    MS_COMPAT_ID, 0x00,
    1,                                  /* one entry                           */
    0, 0, 0, 0, 0, 0, 0,
    0, 1,                               /* interface 0                         */
    'X', 'U', 'S', 'B', '1', '0', 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0,
};

/* Follows the interface descriptor on every Xbox 360 pad. */
static const uint8_t k_xusb_desc[17] __attribute__((aligned(4))) = {
    17, 0x21, 0x00, 0x01, 0x01, 0x25,
    X360_EP_IN, 0x14, 0x00, 0x00, 0x00, 0x00, 0x13,
    X360_EP_OUT, 0x08, 0x00, 0x00,
};

/* Serial number request from the Xbox driver: any fixed value will do. */
static const uint8_t k_serial[4] = { 0x50, 0x53, 0x50, 0x01 };

void x360_fill(X360Descriptors *d)
{
    static const UsbDeviceDesc device = {
        18, 0x01, 0x0200,
        0, 0, 0,                        /* the class is on the interface       */
        64,
        0, 0,                           /* vendor, product: set by the firmware */
        0x0114, 0, 0, 0, 1,
    };
    static const UsbEndpointDesc endpoints[3] = {
        { 7, 0x05, X360_EP_IN,  0x03, X360_PACKET, 4, 0, 0 },
        { 7, 0x05, X360_EP_OUT, 0x03, X360_PACKET, 8, 0, 0 },
        { 0, 0, 0, 0, 0, 0, 0, 0 },
    };
    static const UsbInterfaceDesc interface = {
        9, 0x04, 0, 0, 2, 0xFF, 0x5D, 0x01, 0,
        0, k_xusb_desc, sizeof(k_xusb_desc),
    };
    static const UsbConfigDesc config = {
        9, 0x02, 9 + 9 + sizeof(k_xusb_desc) + 2 * 7, 1, 1, 0, 0xC0, 0, 0, 0, 0,
    };

    d->device = device;
    memcpy(d->endpoints, endpoints, sizeof(endpoints));
    d->interface = interface;
    d->interface.endpoints = d->endpoints;
    d->settings.settings = &d->interface;
    d->settings.current = 0;
    d->settings.count = 1;
    d->config = config;
    d->config.interfaces = &d->settings;
    d->configuration.config = &d->config;
    d->configuration.interfaces = &d->settings;
    d->configuration.first_interface = &d->interface;
    d->configuration.first_endpoint = d->endpoints;
}

int x360_is_driver_question(const UsbSetup *s)
{
    return (s->bmRequestType & 0xFE) == 0xC0 && s->bRequest == MS_REQUEST_CODE &&
           s->wIndex == MS_COMPAT_ID;
}

static int answer(uint8_t *reply, const void *data, int size, int wanted)
{
    if (size > wanted)
        size = wanted;
    memcpy(reply, data, size);
    return size > 0 ? size : -1;
}

int x360_control(const UsbSetup *s, uint8_t reply[X360_REPLY_MAX])
{
    if (s->bmRequestType == 0x80 && s->bRequest == REQ_GET_DESCRIPTOR &&
        s->wValue == ((DESC_STRING << 8) | MS_STRING_INDEX))
        return answer(reply, &x360_strings[0], x360_strings[0].bLength, s->wLength);

    if (x360_is_driver_question(s))
        return answer(reply, k_compat_id, sizeof(k_compat_id), s->wLength);

    if (s->bmRequestType == 0xC0 && s->bRequest == 0x01 && s->wLength == sizeof(k_serial))
        return answer(reply, k_serial, sizeof(k_serial), s->wLength);

    /* Everything else is optional; a refusal is the answer Windows expects.
       Requests that carry no data either way are simply accepted. */
    return s->wLength == 0 ? 0 : -1;
}

static void put16(uint8_t *p, int16_t v)
{
    p[0] = (uint8_t)((uint16_t)v & 0xFF);
    p[1] = (uint8_t)((uint16_t)v >> 8);
}

void x360_report(const PadState *s, uint8_t out[X360_REPORT_SIZE])
{
    memset(out, 0, X360_REPORT_SIZE);
    out[1] = X360_REPORT_SIZE;
    out[2] = (uint8_t)(s->buttons & 0xFF);
    out[3] = (uint8_t)(s->buttons >> 8);
    out[4] = s->lt;
    out[5] = s->rt;
    put16(out + 6, s->lx);
    put16(out + 8, s->ly);
    put16(out + 10, s->rx);
    put16(out + 12, s->ry);
}

int x360_player_from_packet(const uint8_t *packet, int len)
{
    /* 01 03 pattern: the ring of light. 2-5 flash then stay on, 6-9 stay on. */
    if (len < 3 || packet[0] != 0x01 || packet[1] != 0x03)
        return -1;
    if (packet[2] >= 2 && packet[2] <= 9)
        return (packet[2] - 2) % 4 + 1;
    return 0;
}
