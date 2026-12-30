#!/bin/sh
# Links our decoder and the link to Audi's program into one block for the start of the chip's largest memory pool:
# Audi's memory manager gives memory out from the end. The first 128 bytes stay free, the manager's own note is there.
cd "$(dirname "$0")/.." || exit 1
TI_CGT=${TI_CGT:-C:/ti/c6000_7.4.24}; O=out/dsp
sh dsp/build-dsp.sh || exit 1
printf -- '-cr\n-e _cp_hook_table\n-u _cp_hook_stat\nMEMORY { OURS: o=0x81470080 l=0x0007ff80 }\nSECTIONS { .text>OURS .const>OURS .far>OURS .bss>OURS .switch>OURS .cinit>OURS }\n' > $O/hook.cmd
"$TI_CGT/bin/lnk6x.exe" $O/hook/*.obj $O/obj/*.obj $O/hook.cmd -l "$TI_CGT/lib/rts6400.lib" -m $O/hook.map -o $O/hook.out > $O/hooklink.txt 2>&1
grep -iE "error|undefined" $O/hooklink.txt && exit 1
"$TI_CGT/bin/dis6x.exe" $O/hook.out $O/hook.dis > /dev/null
python -I dsp/mkimage.py $O/hook.out $O/hook.map $O/cpdsp.bin $O/hook.dis $O/hook-code.dis
