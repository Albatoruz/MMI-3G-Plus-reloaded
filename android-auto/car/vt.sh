#!/bin/bash
# Video chip test from the laptop (docs/VIDEO-CHIP-TEST.md): vt.sh check|aaoff|chip F N|own F N|log|off . Each needs the user's OK in the car.
H="$(cd "$(dirname "$0")" && pwd)"; O="$H/../work/car-test7"; mkdir -p "$O"
case "$1" in check) s=1-check;; aaoff) s=2-aaoff;; chip) s=3-chip;; own) s=4-own;; log) s=5-log;; size) s=8-size;; off) s=6-off;; live) s=7-live; N="$H/../native/out/qnx";; *) echo "check | aaoff | chip F N | own F N | live | size | log | off"; exit 2;; esac
case "$1$2" in chipchart|chipwaze|chipmenus|ownwaze|ownmenus|check|aaoff|log|off|live|size) ;; *) echo "which film?"; exit 2;; esac
t="$O/$(date +%H%M%S)-$1$2"; { echo "F=$2; N=$(( ${3:-20} )); LEAD=$LEAD; ONLY='$ONLY'; SIZE='$(cksum < "$H/../work/size/size.mp4")'"; [ -n "$N" ] && echo "SUMS='$(cksum < "$N/aa-hu") $(cksum < "$N/vchiptest")'"; cat "$H/vt-steps/common.ksh" "$H/vt-steps/$s.ksh"; } > "$t.ksh"
timeout 58 bash "${VT_RUN:-$H/mmirun.sh}" "$t.ksh" 2>&1 | grep -av debug1 | tee "$t.txt"
grep -a -q "^RESULT" "$t.txt" || { echo "NO RESULT: connection lost? Run 'log', then 'off'"; exit 1; }
