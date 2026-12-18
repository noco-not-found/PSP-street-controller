# padusb.prx: the kernel module that talks USB.
TARGET = padusb
OBJS = main.o pad_logic.o x360_usb.o exports.o

vpath %.c ../common
INCDIR = ../common
CFLAGS = -O2 -G0 -Wall -Wextra -Werror -std=gnu11 -fno-pic -fno-strict-aliasing
ASFLAGS = $(CFLAGS)

PSP_FW_VERSION = 660
BUILD_PRX = 1
PRX_EXPORTS = exports.exp
USE_KERNEL_LIBC = 1
USE_KERNEL_LIBS = 1
LIBS = -lpspusb_driver -lpspusbbus_driver -lpspctrl_driver -lpspdisplay_driver

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build_prx.mak
