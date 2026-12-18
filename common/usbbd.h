/*
 * The PSP firmware's USB device interface (sceUsbbd), as this project needs it.
 *
 * PSPSDK's pspusbbus.h leaves several fields unnamed, or names them misleadingly.
 * These are the same structures with the meaning established by PSPLink, by the
 * reconstructed bus driver (github.com/esxgx/pspusb) and by PSP gamepad homebrew.
 */
#ifndef USBBD_H
#define USBBD_H

#include <stdint.h>

#define USB_BUS_NAME           "USBBusDriver"

/* sceUsbGetState() */
#define USB_STATE_ACTIVATED    0x200
#define USB_STATE_CABLE        0x020
#define USB_STATE_ESTABLISHED  0x002

typedef struct {
    uint8_t bLength, bDescriptorType;
    uint16_t bcdUSB;
    uint8_t bDeviceClass, bDeviceSubClass, bDeviceProtocol, bMaxPacketSize0;
    uint16_t idVendor, idProduct, bcdDevice;
    uint8_t iManufacturer, iProduct, iSerialNumber, bNumConfigurations;
} __attribute__((aligned(4))) UsbDeviceDesc;

/* "extra" bytes are sent to the PC right after the descriptor they belong to. */
typedef struct {
    uint8_t bLength, bDescriptorType, bEndpointAddress, bmAttributes;
    uint16_t wMaxPacketSize;
    uint8_t bInterval;
    const uint8_t *extra;
    int extra_len;
} UsbEndpointDesc;

typedef struct {
    uint8_t bLength, bDescriptorType, bInterfaceNumber, bAlternateSetting, bNumEndpoints;
    uint8_t bInterfaceClass, bInterfaceSubClass, bInterfaceProtocol, iInterface;
    UsbEndpointDesc *endpoints;
    const uint8_t *extra;
    int extra_len;
} UsbInterfaceDesc;

/* One per interface: its alternate settings. */
typedef struct {
    UsbInterfaceDesc *settings;
    unsigned int current, count;
} UsbInterfaceSettings;

typedef struct {
    uint8_t bLength, bDescriptorType;
    uint16_t wTotalLength;
    uint8_t bNumInterfaces, bConfigurationValue, iConfiguration, bmAttributes, bMaxPower;
    UsbInterfaceSettings *interfaces;
    const uint8_t *extra;
    int extra_len;
} UsbConfigDesc;

typedef struct {
    UsbConfigDesc *config;
    UsbInterfaceSettings *interfaces;
    UsbInterfaceDesc *first_interface;
    UsbEndpointDesc *first_endpoint;    /* the bus reads on until bLength is 0 */
} UsbConfiguration;

/* 64 bytes; a table of these ends with one whose bLength is 0. */
typedef struct {
    uint8_t bLength, bDescriptorType;
    uint16_t text[31];
} UsbStringDesc;

typedef struct {
    uint8_t bmRequestType, bRequest;
    uint16_t wValue, wIndex, wLength;
} UsbSetup;

typedef struct {
    int number;                 /* 0 = control, then 1, 2, ... without gaps    */
    int assigned;               /* filled in by the bus                        */
    int transferred;            /* filled in by the bus                        */
} UsbEndpoint;

typedef struct {
    int wanted;                 /* -1: any                                     */
    int assigned;
    int count;
} UsbInterfaceSlot;

typedef struct UsbRequest {
    UsbEndpoint *endpoint;
    void *data;                 /* 64-byte aligned                             */
    int size;
    int is_control;
    void (*done)(struct UsbRequest *req);   /* runs in interrupt context       */
    int transferred;
    int result;                 /* 0: ok, < 0: cancelled                       */
    struct UsbRequest *next;
    void *unused;
    void *physical;
} UsbRequest;

typedef struct UsbFunction {
    const char *name;
    int endpoint_count;         /* the control endpoint included               */
    UsbEndpoint *endpoints;
    UsbInterfaceSlot *interface;
    const UsbDeviceDesc *device_hi;
    const UsbConfiguration *config_hi;
    const UsbDeviceDesc *device_full;
    const UsbConfiguration *config_full;
    const UsbStringDesc *strings;
    /* recipient, our interface/endpoint (-1: not for us), request. < 0: stall. */
    int (*control)(int recipient, int target, const UsbSetup *setup);
    int (*set_interface)(int interface, int setting);
    int (*attach)(int speed);               /* 1: full speed, 2: high speed    */
    void (*detach)(void);
    void (*configure)(int speed, int strings, UsbInterfaceSettings *settings);
    int (*start)(int size, void *args);
    int (*stop)(int size, void *args);
    struct UsbFunction *next;
} UsbFunction;

int sceUsbStart(const char *name, int size, void *args);
int sceUsbStop(const char *name, int size, void *args);
int sceUsbActivate(unsigned int product_id);
int sceUsbDeactivate(unsigned int product_id);
int sceUsbGetState(void);

int sceUsbbdRegister(UsbFunction *function);
int sceUsbbdUnregister(UsbFunction *function);
int sceUsbbdReqSend(UsbRequest *req);
int sceUsbbdReqRecv(UsbRequest *req);
int sceUsbbdReqCancelAll(UsbEndpoint *endpoint);

#endif
