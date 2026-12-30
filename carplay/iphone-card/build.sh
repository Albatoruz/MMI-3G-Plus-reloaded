#!/bin/sh
# Builds the two programs of the card for the MMI (SH4) and iphone-usb with a pretend iPhone for this PC.
# Sources: src/ and, for the picture program, the Android Auto folder (unchanged). Output: out/.
set -eu
cd "$(dirname "$0")"
mkdir -p out/mmi out/pc
PCGCC=/c/QNX632-work/winlibs/mingw64/bin
( export PATH="$PCGCC:$PATH"; gcc.exe -static -O1 -Wall -Itest/fake -o out/pc/iphone-usb.exe src/iphone-usb.c test/fake/fakeusb.c -lpthread
  gcc.exe -static -O1 -Wall -o out/pc/standin.exe test/fake/standin.c )
export QNX_HOST='C:\QNX632\host\win32\x86' QNX_TARGET='C:\QNX632\target\qnx6' COMPILER_PATH='C:\QNX632\host\win32\x86\usr\sh-unknown-nto-qnx6.3.0\bin'
export PATH="$PATH:/c/QNX632/host/win32/x86/usr/bin"
CC="sh-unknown-nto-qnx6.3.0-gcc -ml -m4 -Wall -std=gnu99 -D_QNX_SOURCE"
N=../aa-snapshot/native; [ -d $N ] || N=../../android-auto/native
$CC -Os -o out/mmi/iphone-usb src/iphone-usb.c -lusbdi
$CC -O2 -fno-strict-aliasing -I$N -o out/mmi/iphone-show $N/cardpic.c $N/lmfb_qnx.c $N/yuvdraw.c $N/lmshow_qnx.c $N/camwatch.c $N/camwatch_qnx.c
sh-unknown-nto-qnx6.3.0-strip out/mmi/iphone-usb out/mmi/iphone-show
ls -la out/mmi out/pc
