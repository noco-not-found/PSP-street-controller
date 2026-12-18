# EBOOT.PBP: the app. Build ../driver first; its export list makes padusb.S here.
TARGET = PSP_Pad
OBJS = main.o ui.o padusb.o

INCDIR = ../common
CFLAGS = -O2 -G0 -Wall -Wextra -Werror -std=gnu11 -fno-strict-aliasing
ASFLAGS = $(CFLAGS)
LIBS = -lpspkubridge -lpsppower -lm

PSP_FW_VERSION = 660
BUILD_PRX = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = PSP Pad
PSP_EBOOT_ICON = assets/ICON0.PNG

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

padusb.S: ../driver/exports.exp
	psp-build-exports -s $<
