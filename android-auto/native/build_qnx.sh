#!/bin/sh
# MMI (QNX 6.3.2, SH4 little endian) build of aa-hu with the toolchain in C:\QNX632 (docs/TOOLCHAIN.md).
# mbed TLS 3.6.7 with the CIC's x509 UTC-offset patch (copy), Jitterentropy 3.7.0 + the SSH project's QNX
# timer patch (C:\QNX632-work\work\jitterentropy-library-3.7.0, built byte-identical to their jitter-egd).
set -eu
cd "$(dirname "$0")"
if [ -z "${QNX_HOST:-}" ]; then
    export QNX_HOST='C:\QNX632\host\win32\x86' QNX_TARGET='C:\QNX632\target\qnx6'
    export COMPILER_PATH='C:\QNX632\host\win32\x86\usr\sh-unknown-nto-qnx6.3.0\bin'
    export PATH="$PATH:/c/QNX632/host/win32/x86/usr/bin"
fi
CC="sh-unknown-nto-qnx6.3.0-gcc -ml -m4"
STRIP=sh-unknown-nto-qnx6.3.0-strip
MB=${MB:-../../tools/mbedtls-3.6.7}
PATCH=${PATCH:-../../Examples/bmw-cic-androidauto-main/patches/mbedtls-3.6.7-x509-utc-offset.patch}
JE=${JE:-/c/QNX632-work/work/jitterentropy-library-3.7.0}
JT=${JT:-/c/QNX632-work/repo/src}
OUT=${OUT:-out/qnx}
mkdir -p $OUT/mbedtls $OUT/jent $OUT/lib/library
cp $MB/library/x509.c $OUT/lib/library/x509.c
patch -s -p1 -d $OUT/lib < $PATCH
grep -q 'JENT_' $JE/jitterentropy.h
CF="-Os -Wall -std=gnu99 -D_QNX_SOURCE -DAA_OWN_ENTROPY -I. -I$MB/include -I$MB/library -DMBEDTLS_CONFIG_FILE=<aa_mbedtls_config.h>"
if [ ! -f $OUT/mbedtls/.done ]; then
    for f in $MB/library/*.c; do
        b=$(basename $f .c)
        [ $b = x509 ] && continue
        $CC $CF -w -c $f -o $OUT/mbedtls/$b.o
    done
    touch $OUT/mbedtls/.done
fi
$CC $CF -w -c $OUT/lib/library/x509.c -o $OUT/mbedtls/x509.o
# Jitterentropy: -O0 is required by upstream for the noise collection code
for f in $JE/src/*.c; do
    $CC -O0 -std=gnu99 -w -I$JE -I$JE/src -I$JT -c $f -o $OUT/jent/$(basename $f .c).o
done
$CC -O0 -std=gnu99 -Wall -I$JE -I$JT -c entropy_qnx.c -o $OUT/entropy_qnx.o
for f in aa_pb aa_link aa_session usb_qnx wifi_link proc sound chipctl main; do
    $CC $CF -c $f.c -o $OUT/$f.o
done
for f in narrow avilive livefile_qnx; do          # the video path: speed counts (was -Os: 40 % CPU while driving)
    $CC $CF -O2 -c $f.c -o $OUT/$f.o
done
# own picture layer + software decoder (docs/APP-CONNECT.md section 8)
mkdir -p $OUT/sw
SC="$CC -O2 -fomit-frame-pointer -std=gnu99 -D_QNX_SOURCE -D_LARGEFILE64_SOURCE"
for f in swdec/*.c; do $SC -w -c $f -o $OUT/sw/$(basename $f .c).o; done
SCREEN="fbscreen.c lmfb_qnx.c yuvdraw.c lmshow_qnx.c $OUT/sw/h264bsd_*.o $OUT/sw/fast.o"
$SC -fno-strict-aliasing -Wall -o $OUT/fbslive test/fbslive.c $SCREEN
$SC -fno-strict-aliasing -Wall -o $OUT/aa-hu $OUT/aa_pb.o $OUT/aa_link.o $OUT/aa_session.o $OUT/usb_qnx.o $OUT/wifi_link.o $OUT/proc.o $OUT/sound.o $OUT/chipctl.o $OUT/main.o $OUT/narrow.o $OUT/avilive.o $OUT/livefile_qnx.o $OUT/entropy_qnx.o $SCREEN \
    $OUT/mbedtls/*.o $OUT/jent/*.o -lgcc -lusbdi -lsocket -lm
if [ "${HU_ONLY:-0}" = 1 ]; then exit 0; fi
$STRIP $OUT/aa-hu $OUT/fbslive
ls -la $OUT/aa-hu
$CC $CF -O2 -o $OUT/narrow_cli test/narrow_cli.c narrow.c
$CC $CF -O2 -o $OUT/aareplay test/aareplay.c livefile_qnx.c avilive.c narrow.c
$CC $CF -O2 -o $OUT/avilive_cli test/avilive_cli.c avilive.c narrow.c
$STRIP $OUT/narrow_cli $OUT/aareplay $OUT/avilive_cli
ls -la $OUT/narrow_cli $OUT/aareplay $OUT/avilive_cli
# App-Connect tests: own player without the media menu, layer switch, key sender (docs/APP-CONNECT.md)
$CC $CF -o $OUT/aaplay test/aaplay.c iomplay_qnx.c lmshow_qnx.c
$CC $CF -o $OUT/lmshow test/lmshow.c lmshow_qnx.c
$CC $CF -o $OUT/aakeys test/aakeys.c -lsocket
$STRIP $OUT/aaplay $OUT/lmshow $OUT/aakeys
# Own picture layer + software decoder (docs/APP-CONNECT.md section 8)
$SC -fno-strict-aliasing -Wall -o $OUT/fbplay test/fbplay.c lmfb_qnx.c yuvdraw.c lmshow_qnx.c $OUT/sw/h264bsd_*.o $OUT/sw/fast.o
$SC -w -o $OUT/swdec test/swdec_cli.c $OUT/sw/h264bsd_*.o $OUT/sw/fast.o
$STRIP $OUT/fbplay $OUT/swdec
ls -la $OUT/fbplay $OUT/swdec
# Video chip at 800x480, parked test only (docs/VIDEO-CHIP-TEST.md)
$CC $CF -D_LARGEFILE64_SOURCE -O2 -o $OUT/vchiptest test/vchiptest.c vchip.c vchip_qnx.c iomplay_qnx.c lmshow_qnx.c camwatch.c camwatch_qnx.c
$STRIP $OUT/vchiptest
# the same for everyday use, started by aa-hu
$CC $CF -D_LARGEFILE64_SOURCE -O2 -o $OUT/aa-chip chipplay.c vchip.c vchip_qnx.c iomplay_qnx.c lmshow_qnx.c camwatch.c camwatch_qnx.c
$STRIP $OUT/aa-chip
# speech to the car (docs/APP-CONNECT.md, sound)
$CC $CF -O2 -o $OUT/aa-sound sndplay.c -lasound -lm
$CC $CF -O2 -o $OUT/aa-mic micin.c -lasound -lm
$STRIP $OUT/aa-sound
$STRIP $OUT/aa-mic
$CC $CF -O2 -o $OUT/prompttest test/prompttest.c -lsocket
$STRIP $OUT/prompttest
$CC $CF -O2 -o $OUT/lmfree test/lmfree.c -lsocket
# for the SD cards: menu files from the MMI's own software, result picture
$CC $CF -O2 -o $OUT/aamake aamake.c
$CC $CF -O2 -fno-strict-aliasing -o $OUT/aa-show cardpic.c lmfb_qnx.c yuvdraw.c lmshow_qnx.c camwatch.c camwatch_qnx.c
$STRIP $OUT/aamake $OUT/aa-show
# wireless start through the car's own Bluetooth (from memory, Audi's files unchanged)
$CC $CF -O1 -o $OUT/aa-bt test/aabt.c
$STRIP $OUT/aa-bt
ls -la $OUT/vchiptest $OUT/aa-chip $OUT/aa-sound $OUT/aamake $OUT/aa-show $OUT/aa-bt
