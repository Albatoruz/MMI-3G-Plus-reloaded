#!/bin/sh
# PC (Windows) test build of aa-hu with MinGW-w64 (C:\QNX632-work\winlibs) + mbed TLS 3.6.7 (tools/mbedtls-3.6.7).
# The CIC's x509 UTC-offset patch is applied to a copy of library/x509.c in out/pc/; the download stays pristine.
# Works from this folder with relative paths (the project path contains spaces).
set -eu
cd "$(dirname "$0")"
GCC=/c/QNX632-work/winlibs/mingw64/bin/gcc.exe    # moved there: its ld breaks on paths with spaces
MB=../../tools/mbedtls-3.6.7
PATCH=../../Examples/bmw-cic-androidauto-main/patches/mbedtls-3.6.7-x509-utc-offset.patch
OUT=out/pc
export PATH="/c/QNX632-work/winlibs/mingw64/bin:$PATH"
mkdir -p $OUT/mbedtls $OUT/lib/library
cp $MB/library/x509.c $OUT/lib/library/x509.c
patch -s -p1 -d $OUT/lib < $PATCH
grep -q CICAA_X509_UTC_OFFSET $OUT/lib/library/x509.c
CF="-O2 -Wall -I. -I$MB/include -I$MB/library -DMBEDTLS_CONFIG_FILE=<aa_mbedtls_config.h>"
if [ ! -f $OUT/mbedtls/.done ]; then
    for f in $MB/library/*.c; do
        b=$(basename $f .c)
        [ $b = x509 ] && continue
        $GCC $CF -w -c $f -o $OUT/mbedtls/$b.o
    done
    touch $OUT/mbedtls/.done
fi
$GCC $CF -w -c $OUT/lib/library/x509.c -o $OUT/mbedtls/x509.o
for f in aa_pb aa_link aa_session usb_libusb wifi_link proc sound main; do
    $GCC $CF -std=gnu99 -c $f.c -o $OUT/$f.o
done
$GCC -o $OUT/aa-hu.exe $OUT/aa_pb.o $OUT/aa_link.o $OUT/aa_session.o $OUT/usb_libusb.o $OUT/wifi_link.o $OUT/proc.o $OUT/sound.o $OUT/main.o \
    $OUT/mbedtls/*.o -lws2_32 -lbcrypt -static -lpthread
cp ../pc/.venv/Lib/site-packages/libusb_package/libusb-1.0.dll $OUT/
mkdir -p $OUT/certs && cp -r ../pc/certs/jvc $OUT/certs/
ls -la $OUT/aa-hu.exe
