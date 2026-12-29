#!/bin/sh
# QNX 6.3 SH4. No Android Auto TLS, launcher, installer or Java dependencies.
set -eu
cd "$(dirname "$0")"
cc=${CC:-sh-unknown-nto-qnx6.3.0-gcc}
out=${1:?absolute output directory required}
case "$out" in /*) ;; *) exit 2;; esac
mkdir -p "$out"
bmw=${BMW_ROOT:?Run ./build-sd.sh to prepare the patched sources}
avc="$bmw/com/c64avc/src"
cic="$bmw/cpl/src/cic"
shared=../../android-auto/native
sbc=../third_party/libsbc
set --
for src in "$sbc"/sbc.c "$sbc"/bits.c "$shared"/swdec/*.c "$avc"/*.c "$cic/dsp_h264.c"; do
    obj="$out/$(basename "$src" .c).o"
    "$cc" -ml -m4 -O2 -fno-strict-aliasing -fomit-frame-pointer -std=gnu99 -I"$sbc" -D_QNX_SOURCE -D_LARGEFILE64_SOURCE -w -c "$src" -o "$obj"
    set -- "$@" "$obj"
done
"$cc" -ml -m4 -std=gnu99 -I"$sbc" -D_QNX_SOURCE -D_LARGEFILE64_SOURCE -DCP_IOM \
    -O2 -Wall -fno-strict-aliasing -DAMI_AVC -I"$avc" -I"$cic" -I. -I"$shared" ami_avc.c cp_view.c \
    "$shared/iomplay_qnx.c" "$shared/fbscreen.c" "$shared/lmfb_qnx.c" "$shared/lmshow_qnx.c" "$shared/yuvdraw.c" \
    "$shared/camwatch.c" "$shared/camwatch_qnx.c" "$@" -lgcc -lm -o "$out/cp-view"
