#!/bin/bash
# Builds everything inside WSL or Linux. On Windows, use build.bat.
#   ./build.sh         checks, then builds into copy-to-memory-stick
#   ./build.sh test    only the checks (needs no PSP toolchain)
set -e
cd "$(dirname "$0")"
export PSPDEV="${PSPDEV:-/usr/local/pspdev}"
export PATH="$PATH:$PSPDEV/bin"
out=copy-to-memory-stick/PSP/GAME/PSPPad

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
gcc -Wall -Wextra -Werror -Icommon tests/test_pad.c common/pad_logic.c common/x360_usb.c -o "$tmp/test_pad"
"$tmp/test_pad"
if [ "$1" = test ]; then exit 0; fi

if ! command -v psp-gcc > /dev/null; then
    echo "The PSP toolchain is not in $PSPDEV. Run: sudo bash tools/install_pspdev.sh"
    exit 1
fi

# Built in a temporary folder, so no leftovers end up in the project.
cp -r common driver app "$tmp/"
make -s -C "$tmp/driver" -f driver.mk
make -s -C "$tmp/app" -f app.mk
mkdir -p "$out"
cp "$tmp/driver/padusb.prx" "$tmp/app/EBOOT.PBP" "$out/"
echo
echo "Done. Copy the PSP folder from copy-to-memory-stick onto the PSP."
