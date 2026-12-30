#!/bin/sh
# Audi's own H.264 part with our decoder, all three films with the stand-in header.  run-audi.sh PICTURES [tight]   (needs the private work folder)
cd "$(dirname "$0")/../.." || exit 1
O=out/dsp; D=out/pc/avcfilms; sh dsp/link-hook.sh || exit 1
/c/QNX632-work/winlibs/mingw64/bin/gcc.exe -O2 -w -static -o $O/audi_link.exe dsp/sim/audi_link.c || exit 1
for f in calm busy slices; do ( $O/audi_link.exe ../work/dsp/audi-dsp.dis $O/hook-code.dis $O/cpdsp.bin $D/$f-dressed.h264 $D/$f.yuv "$1" $2 > $O/audi-$f.txt ) & p="$p $!"; done
x=0; for q in $p; do wait $q || x=1; done; for f in calm busy slices; do echo "== $f"; grep -E "status|pool|complain|clocks|wrong|WRONG|full|RESULT|STOP" $O/audi-$f.txt; done; exit $x
