#!/bin/bash
# The iPhone's own recorded pictures (private, work/own-iphone) through Audi's program and our decoder in the chip simulator. phone.sh TAG
cd "$(dirname "$0")/../../.." || exit 1
O=src/out/dsp; G=work/own-iphone; T=${1:-now}; P=$O/phone-$T; mkdir -p $P; cp $O/hook-code.dis $O/cpdsp.bin $P/
one() { ALL=$P/$1.all PROF=$2 $O/audi_link.exe work/dsp/audi-dsp.dis $P/hook-code.dis $P/cpdsp.bin $G/$1-player.h264 $G/$1-live.yuv $3 > $P/$1.txt 2>&1; echo "== $1: exit $?"; grep -E "RESULT|clocks a picture|a picture:|status|wrong|heavy" $P/$1.txt | cut -c1-150; grep "M a picture," $P/$1.txt | head -${TOP:-22}; }
one map1 45 ${N:-70} > $P/a.txt & one drive 5 25 > $P/b.txt & wait; cat $P/a.txt $P/b.txt
