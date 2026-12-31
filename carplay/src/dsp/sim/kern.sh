#!/bin/sh
# Our C64x steps against the plain ones, on random data, in the chip simulator.
cd "$(dirname "$0")/../.." || exit 1
TI_CGT=${TI_CGT:-C:/ti/c6000_7.4.24}; O=out/dsp; AV=../third_party/libavc; K=$O/kern; mkdir -p $K
sh dsp/build-dsp.sh || exit 1
"$TI_CGT/bin/cl6x.exe" -mv6400 --abi=coffabi -O2 --mem_model:data=far -Idsp -I$AV/common -I$AV/decoder -I"$TI_CGT/include" --obj_directory=$K -c dsp/sim/kerntest.c || exit 1
printf -- '-c\n-heap 0x100000\n-stack 0x10000\nMEMORY { ALL: o=0x81000000 l=0x04000000 }\nSECTIONS { .text>ALL .const>ALL .far>ALL .bss>ALL .cinit>ALL .switch>ALL .stack>ALL .sysmem>ALL .cio>ALL }\n' > $K/k.cmd
"$TI_CGT/bin/lnk6x.exe" $K/kerntest.obj $O/obj/*.obj $K/k.cmd -l "$TI_CGT/lib/rts6400.lib" -o $K/k.out > $K/link.txt 2>&1; grep -iE "error|undefined" $K/link.txt && exit 1
"$TI_CGT/bin/dis6x.exe" $K/k.out $K/k.dis > /dev/null
GCC=${GCC:-/c/QNX632-work/winlibs/mingw64/bin/gcc.exe}; "$GCC" -O2 -w -static -o $K/sim.exe dsp/sim/c64sim.c || exit 1      # a program of its own: others may be using c64sim.exe
python -I - $K > $K/run.txt 2>&1 <<'P'
import os, subprocess, sys      # started by its full path: from here sh gives 127 and no output
k = sys.argv[1]; p = subprocess.run([os.path.abspath(k + '/sim.exe'), k + '/k.dis', '../docs/CARPLAY.md', '../docs/CARPLAY.md', '9', '1'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
print(p.stdout.decode('latin1'))
P
 tail -4 $K/run.txt
# its own "RESULT" is about pictures, there are none here
grep "decoder reports error 0x0" $K/run.txt > /dev/null && { echo "KERNELS: PASS (every step like the plain one)"; exit 0; }; echo "KERNELS: FAIL"; exit 1
