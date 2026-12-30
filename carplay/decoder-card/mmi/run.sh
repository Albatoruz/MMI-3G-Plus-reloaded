#!/bin/ksh
# Decoder test card for the Audi MMI 3G+: plays three films through our own decoder on the video chip. No phone.
# Changes only memory: the chip's program (put back at the end) and MP_RAM. Nothing is installed or restarted.
SDPATH="${1:-$SDPATH}"
[ -n "$SDPATH" ] && [ "$SDPATH" != "/" ] && [ -d "$SDPATH" ] || exit 1
. "${SDPATH}/common.sh"
R="${MP_RAM:-/fs/tmpfs/cp}"
if [ -f "$LOCK" ]; then read -r _o < "$LOCK"; [ -n "$_o" ] && kill -0 "$_o" 2>/dev/null && exit 0; fi
[ -d "${SDPATH}/logs" ] || mkdir "${SDPATH}/logs" 2>/dev/null
( echo > "${SDPATH}/logs/probe" ) 2>/dev/null || exit 1        # a locked card: nowhere to write
rm -f "${SDPATH:?}/logs/probe"
echo $$ > "$LOCK"
N=1; while [ -d "${SDPATH}/logs/run-$N" ]; do N=$((N + 1)); done
OUT="${SDPATH}/logs/run-$N"; mkdir "$OUT" || exit 1
exec > "${OUT}/log.txt" 2>&1
echo "==== decoder test card @VERSION@, run $N"; date
hide_rules > "$HIDE"
FILES="cp-chip cp-dsp cp-video-replay cpdsp.bin blank25.mp4 film.ksh"
clean() {
    for _f in $FILES film.mp4 film.h264 chip.log load.log status.log end.log live.log; do rm -f "${R:?}/$_f"; done
    rm -f "${TMP_DIR:?}/cp-show" "${RAW:?}" "${HIDE:?}" "${LOCK:?}"
}
finish() { echo "RESULT: $2"; date; picture "$1" 15; clean; exit 0; }
# Taken out early or stopped: never leave the chip half way.
trap '' HUP INT TERM

echo "software: $(cat "$TRAIN_FILE" 2>/dev/null)"
cp "${SDPATH}/bin/cp-show" "${TMP_DIR}/cp-show" && chmod 755 "${TMP_DIR}/cp-show"
[ -f "$MU_CFG" ] || finish none "NOT DONE: this is not an MMI 3G+ (9411) main unit"
case "$(cat "$TRAIN_FILE" 2>/dev/null)" in *K0942_4*) ;; *) finish stopped "NOT DONE: made for software K0942_4 only" ;; esac
pidin ar 2>/dev/null | grep -v grep | grep -e "aa-chip run" -e "cp-chip run" > /dev/null && finish stopped "NOT DONE: Android Auto is using the video chip"
[ -d "$R" ] || mkdir "$R" || finish stopped "NOT DONE: no room in memory"
for _f in $FILES; do cp "${SDPATH}/bin/$_f" "$R/$_f" && chmod 755 "$R/$_f" || finish stopped "NOT DONE: $_f could not be copied"; done
cd "$R" || exit 1
"$R/cp-dsp" check "$R/cpdsp.bin" > "$RAW" 2>&1; _rc=$?; cat "$RAW"
[ "$_rc" = 0 ] && grep "= Audi's" "$RAW" > /dev/null || finish stopped "NOT DONE: the video chip is not as expected, nothing was changed (restart the MMI and try again)"
picture start "${MP_SHOW:-12}"

BAD=; SUM="${OUT}/RESULT.txt"
say() { echo "$*"; echo "$*" >> "$SUM"; }
say "Decoder test @VERSION@. Before (2026-12-30): 22 to 23 pictures a second, 26 M clocks a picture. 30 a second needs 20 M."
put_back() {    # after each film: Audi's own again, compared
    grep "= Audi's" "$1" > /dev/null || { "$R/cp-dsp" off; "$R/cp-chip" off; "$R/cp-dsp" check "$R/cpdsp.bin" > "$RAW" 2>&1; cat "$RAW"; grep "= Audi's" "$RAW" > /dev/null || { say "Audi's decoder is NOT back: restart the MMI"; BAD=1; return 1; }; }
}
film() {        # name, seconds
    echo "-- film $1"; cp "${SDPATH}/films/$1.mp4" "$R/film.mp4" || { say "$1: film missing"; BAD=1; return; }
    CP_RAM="$R" CP_BLANK="$R/blank25.mp4" /bin/ksh "$R/film.ksh" film.mp4 "$2"
    for _f in chip load status end; do [ -f "$R/$_f.log" ] && grep -v "^@t" "$R/$_f.log" > "$RAW" && keep "$1-$_f.txt"; done
    _s="$(grep "^speed" "$R/status.log" 2>/dev/null | sed -n '$p')"
    grep "^@shown" "$R/chip.log" > /dev/null 2>&1 && [ -n "$_s" ] && say "film $1: ${_s#speed: } in $2 s" || { say "film $1: no picture"; BAD=1; }
    grep "^opened" "$R/status.log" 2>/dev/null | grep -v "errors 0 " > /dev/null && { say "film $1: the decoder reported errors"; BAD=1; }
    put_back "$R/end.log"; _r=$?; rm -f "${R:?}/film.mp4"; return $_r
}
live() {        # seconds
    echo "-- live"; cp "${SDPATH}/films/live.h264" "$R/film.h264" || { say "live: film missing"; BAD=1; return; }
    "$R/cp-video-replay" "$R/film.h264" "$R/cp-chip" "$R/blank25.mp4" "$R/cpdsp.bin" 30 "$1" > "$R/live.log" 2>&1
    grep -v "^@t" "$R/live.log" > "$RAW"; keep live.txt
    _s="$(grep "^LIVE" "$R/live.log")"; [ -n "$_s" ] && grep "^RESULT: live picture shown" "$R/live.log" > /dev/null && say "live, as from a phone: ${_s#LIVE: }" || { say "live: no picture"; BAD=1; }
    case "$_s" in ""|*" 0 errors"*) ;; *) say "live: the decoder reported errors"; BAD=1 ;; esac
    "$R/cp-chip" off; "$R/cp-dsp" blank "$R/blank25.mp4"; "$R/cp-dsp" check "$R/cpdsp.bin" > "$R/end.log" 2>&1; cat "$R/end.log"
    put_back "$R/end.log"
}
maths() {       # what pairing with an iPhone will need: right answers, and how fast this processor is
    cp "${SDPATH}/bin/cp-crypto-test" "$R/cp-crypto-test" && chmod 755 "$R/cp-crypto-test" && guard 90 "$R/cp-crypto-test"
    _s="$(grep "^TIME" "$RAW")"; if grep "^RESULT: PASS" "$RAW" > /dev/null 2>&1; then say "pairing maths: right, ${_s#TIME: }"; else say "pairing maths: WRONG or too slow"; BAD=1; fi
    keep maths.txt; rm -f "${R:?}/cp-crypto-test"
}
film car "${MP_FILM:-20}" && sleep "${MP_PAUSE:-3}" && film busy "${MP_FILM:-20}" && sleep "${MP_PAUSE:-3}" && live "${MP_LIVE:-30}"
maths
if [ -z "$BAD" ]; then finish done "DONE: all three played, Audi's decoder is back"; else finish trouble "DONE, WITH TROUBLE: see RESULT.txt"; fi
