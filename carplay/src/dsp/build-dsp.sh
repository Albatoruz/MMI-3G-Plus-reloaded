#!/bin/sh
# Builds our decoder for the MMI's video chip (TI DM642 = plain C64x, little endian). TI_CGT = compiler folder, 7.4.x only.
cd "$(dirname "$0")/.." || exit 1
TI_CGT=${TI_CGT:-C:/ti/c6000_7.4.24}; AV=../third_party/libavc; O=out/dsp; mkdir -p "$O/obj" "$O/log"
[ -x "$TI_CGT/bin/cl6x.exe" ] || { echo "no TI compiler in $TI_CGT"; exit 1; }
FL="-mv6400 --abi=coffabi --gcc -O3 --opt_for_speed=4 --mem_model:data=far --mem_model:const=far -k -mw -mo"
fail=0
for f in $AV/common/*.c $AV/decoder/*.c dsp/cp_avc.c dsp/cp_avc_port.c dsp/cp_avc_c64.c dsp/cp_avc_c64b.c dsp/cp_mem.c dsp/cp_avc_cabac.c dsp/cp_dress.c; do
    b=$(basename "$f" .c); [ "$O/obj/$b.obj" -nt "$f" ] && [ "$O/obj/$b.obj" -nt dsp/ih264_platform_macros.h ] && continue
    ( "$TI_CGT/bin/cl6x.exe" $FL -I"$TI_CGT/include" -Idsp -I$AV/common -I$AV/decoder --obj_directory="$O/obj" --asm_directory="$O/log" \
        --temp_directory="$O/log" -c "$f" >"$O/log/$b.txt" 2>&1 || echo "FAILED $b" ) &
    [ "$(jobs -r | wc -l)" -ge 6 ] && wait -n
done; wait
# the link to Audi's program is kept apart: it brings its own malloc
mkdir -p "$O/hook"; for f in dsp/cp_hook.c dsp/cp_hook_asm.asm; do
    "$TI_CGT/bin/cl6x.exe" $FL -I"$TI_CGT/include" -Idsp --obj_directory="$O/hook" --asm_directory="$O/log" --temp_directory="$O/log" -c "$f" || exit 1
done
n=$(ls "$O"/obj/*.obj 2>/dev/null | wc -l); echo "$n files built for the chip"
