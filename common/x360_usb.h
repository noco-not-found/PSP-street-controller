/*
 * What makes the PSP look like a wired Xbox 360 controller on the USB cable.
 * Plain data and functions; tests/ checks them on a PC.
 */
#ifndef X360_USB_H
#define X360_USB_H

#include "pad_logic.h"
#include "usbbd.h"

/* The firmware always reports Sony's vendor ID (054C); only this part is ours. */
#define X360_PRODUCT_ID   0x028E
#define X360_EP_IN        0x81
#define X360_EP_OUT       0x02
#define X360_PACKET       32
#define X360_REPORT_SIZE  20
#define X360_REPLY_MAX    64

/* The descriptor tree for one bus speed. Pointers are set by x360_fill(). */
typedef struct {
    UsbDeviceDesc device;
    UsbEndpointDesc endpoints[3];       /* IN, OUT, terminator                 */
    UsbInterfaceDesc interface;
    UsbInterfaceSettings settings;
    UsbConfigDesc config;
    UsbConfiguration configuration;
} X360Descriptors;

extern const UsbStringDesc x360_strings[2];

void x360_fill(X360Descriptors *d);

/*
 * Answers a control request the firmware does not handle itself. Returns the
 * number of bytes put in reply, 0 for "fine, no data", or -1 to refuse (stall).
 */
int x360_control(const UsbSetup *setup, uint8_t reply[X360_REPLY_MAX]);

/* 1 if this request is Windows asking which driver the device wants. */
int x360_is_driver_question(const UsbSetup *setup);

void x360_report(const PadState *state, uint8_t out[X360_REPORT_SIZE]);

/* Reads a packet from the PC. Returns the player number 1-4, 0 for "no player",
   or -1 if the packet is not about the player light. */
int x360_player_from_packet(const uint8_t *packet, int len);

#endif
