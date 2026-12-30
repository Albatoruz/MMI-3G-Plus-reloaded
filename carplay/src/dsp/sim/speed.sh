#!/bin/sh
# Clocks a picture inside Audi's program, waits for the memory included. speed.sh PICTURES   (needs the private work folder)
cd "$(dirname "$0")/../.." || exit 1
O=out/dsp; D=out/pc/avcfilms; /c/QNX632-work/winlibs/mingw64/bin/gcc.exe -O2 -w -static -o $O/audi_link.exe dsp/sim/audi_link.c || exit 1
for f in car calm busy slices; do ( timeout 110 $O/audi_link.exe ../work/dsp/audi-dsp.dis $O/hook-code.dis $O/cpdsp.bin $D/$f-player.h264 $D/$f.yuv "${1:-12}" > $O/speed-$f.txt; echo "$f: $(grep -E 'clocks a|status' $O/speed-$f.txt | tr -s ' ' | tr '\n' ' ') $(grep -hE 'RESULT|WRONG|STOP|wrong|used' $O/speed-$f.txt | head -3)" ) & done; wait
