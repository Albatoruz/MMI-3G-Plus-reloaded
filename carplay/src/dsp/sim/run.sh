#!/bin/sh
# Builds the chip program with the test main, disassembles it and runs it in our simulator.  run.sh PICTURES [cache]
cd "$(dirname "$0")/../.." || exit 1
TI_CGT=${TI_CGT:-C:/ti/c6000_7.4.24}; O=out/dsp; D=out/pc/avcfilms
sh dsp/build-dsp.sh || exit 1
/c/QNX632-work/winlibs/mingw64/bin/gcc.exe -O2 -w -static -o $O/c64sim.exe dsp/sim/c64sim.c || exit 1
"$TI_CGT/bin/cl6x.exe" -mv6400 --abi=coffabi -O2 --mem_model:data=far -Idsp -I"$TI_CGT/include" --obj_directory=$O -c dsp/sim/simmain.c || exit 1
printf -- '-c\n-heap 0x2000000\n-stack 0x10000\nMEMORY { ALL: o=0x81000000 l=0x04000000 }\nSECTIONS { .text>ALL .const>ALL .far>ALL .bss>ALL .cinit>ALL .switch>ALL .stack>ALL .sysmem>ALL .cio>ALL }\n' > $O/sim.cmd
"$TI_CGT/bin/lnk6x.exe" $O/simmain.obj $O/obj/*.obj $O/sim.cmd -l "$TI_CGT/lib/rts6400.lib" -o $O/sim.out > $O/simlink.txt 2>&1; grep -iE "error|undefined" $O/simlink.txt && exit 1
"$TI_CGT/bin/dis6x.exe" $O/sim.out $O/sim.dis > /dev/null
for f in calm busy slices; do ( r=$($O/c64sim.exe $O/sim.dis $D/$f.h264 $D/$f.yuv "$@"); s=$?; printf '== %s\n%s\n' $f "$r" > $O/sim-$f.txt; exit $s ) & p="$p $!"; done
x=0; for q in $p; do wait $q || x=1; done; cat $O/sim-calm.txt $O/sim-busy.txt $O/sim-slices.txt; exit $x
