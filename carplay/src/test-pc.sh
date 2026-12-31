#!/bin/sh
# Runs every PC test at the same time, the ones with random keys six times. Build first: build-pc.sh, dsp/link-hook.sh
cd "$(dirname "$0")/.." || exit 1; P=src/out/pc; R=$P/run; mkdir -p $R; rm -f $R/*
one() { t=$1; n=$2; shift 2; timeout 100 $P/$t.exe "$@" > $R/$t.$n.txt 2>&1 && echo ok > $R/$t.$n.ok || echo "FAILED $t (run $n): $(tail -1 $R/$t.$n.txt)"; }
k=0; for f in $P/test_*.exe; do t=$(basename $f .exe); n=1; case $t in test_pair|test_tls|test_carkit|test_session) n=6;; esac
    for i in $(seq $n); do case $t in test_mfi|test_iap2_auth) one $t $i Certs & ;; test_roleswitch) FAKE_PHONE=6 one $t 6 & FAKE_REPLUG=1 one $t replug 15000 & FAKE_LATE=1 one $t late 15000 & FAKE_STALL=1500 one $t stall 30000 & FAKE_DEAF=900 one $t deaf 30000 & FAKE_PICKY=1 one $t picky 60000 & one $t $i & ;; test_cpdsp) one $t $i src/out/dsp/cpdsp.bin & ;; test_session) one $t $i Certs src/out/pc/avcfilms/car.h264 & ;; test_slow) one $t $i src/out/pc/avcfilms/car.h264 & ;; test_live) D=src/out/pc/avcfilms; one $t $i $D/car.h264 $D/car.yuv $R/live.h264 $R/live.yuv 24 & ;; *) one $t $i & ;; esac; k=$((k+1)); [ $((k % 6)) = 0 ] && wait; done
done; wait; a=$(ls $R/*.txt | wc -l); g=$(ls $R/*.ok 2>/dev/null | wc -l); echo "$g of $a runs passed, $(ls $P/test_*.exe | wc -l) tests"; [ "$a" = "$g" ]
