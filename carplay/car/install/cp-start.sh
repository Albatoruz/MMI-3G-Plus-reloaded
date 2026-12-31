#!/bin/ksh
# CarPlay, installed on the MMI's hard disk (@VERSION@). Started ONLY by the user, from App connect: nothing starts it when the MMI starts.
# aa-start.sh runs it in the foreground after Android Auto has ended, and starts Android Auto again when it returns.
# Codes: 0 = over, 3 = not possible (the screen said why), 4 = the video chip is not back to Audi's: restart the MMI before anything else uses it.
D="${CPDIR:-/mnt/mediadisk/mmi3gplus/carplay}"
SDPATH="$D"
. "${D}/common.sh" || exit 3
R="${MP_RAM:-/fs/tmpfs/cp}"
LIB="${D}/lib"; STK="${R}/cp-stack.txt"; TICK="${MP_TICK:-1}"
OFF="${DIARY}/cp-disabled"
[ -f "$OFF" ] && exit 3
if [ -f "$LOCK" ]; then read -r _o < "$LOCK"; [ -n "$_o" ] && kill -0 "$_o" 2>/dev/null && exit 3; fi
echo $$ > "$LOCK"
trap '' HUP INT TERM                                   # never leave the video chip half way
[ -d "$R" ] || mkdir "$R" 2>/dev/null
[ -d "$DIARY" ] || mkdir "$DIARY" 2>/dev/null
( echo >> "${DIARY}/diary.log" ) 2>/dev/null || DIARY=
if [ -n "$DIARY" ]; then set -- $(ls -l "${DIARY}/diary.log"); [ "${5:-0}" -gt 16384 ] 2>/dev/null && mv "${DIARY}/diary.log" "${DIARY}/diary.log.1"; fi
hide_rules > "$HIDE"

SHOW=
# one of our pictures, in the background; the next one, or CarPlay's own picture, takes it away
unshow() { [ -n "$SHOW" ] && { kill "$SHOW" 2>/dev/null; wait "$SHOW" 2>/dev/null; }; SHOW=; }
show() { unshow; [ -f "${LIB}/$1.aapic" ] || return 0; ( trap - TERM; exec "${D}/cp-show" "${LIB}/$1.aapic" "$2" ) >/dev/null 2>&1 & SHOW=$!; }
say() { show "$1" "$2"; wait "$SHOW" 2>/dev/null; SHOW=; }
leave() { rm -f "${LOCK:?}" "${HIDE:?}" "${RAW:?}"; exit "$1"; }
no() { diary "not started: $2"; say "$1" 12; leave 3; }

diary "==== CarPlay @VERSION@ opened in App connect, software $(cat "$TRAIN_FILE" 2>/dev/null)"
case "$(cat "$TRAIN_FILE" 2>/dev/null)" in *K0942_4*) ;; *) no failed "made for software K0942_4 only" ;; esac
for _f in cp-stack cp-chip cp-dsp cpdsp.bin blank25.mp4; do [ -f "${D}/$_f" ] || no failed "$_f is missing"; done
[ -f "${D}/identity/identity.pk8" ] && [ -f "${D}/identity/certificate.p7b" ] || no failed "the owner's two Apple files are missing"
pidin ar 2>/dev/null | grep -v grep | grep -e "aa-chip run" -e "cp-chip run" > /dev/null && no failed "the video chip is in use"

# Opened very early: Audi's programs still come up until about 4 minutes after power-on
UP="$("${D}/cp-stack" uptime 2>/dev/null)"; case "$UP" in ""|*[!0-9]*) UP=0 ;; esac
W=$((${MP_SETTLE:-240} - UP))
if [ "$W" -gt 0 ]; then
    diary "the MMI has been on for $UP s: waiting $W s"; show wait $((W + 5))
    while [ "$W" -gt 0 ]; do sleep "$TICK"; W=$((W - 1)); done; unshow
fi
chip_is_audis() { "${D}/cp-dsp" check "${D}/cpdsp.bin" > "$RAW" 2>&1; grep "= Audi's" "$RAW" > /dev/null; }
chip_is_audis || no failed "the video chip is not as expected"

# The program that starts Audi's iPod drivers would take the iPhone. Its own command line is kept and it is started again at the end.
# Never "slay io-fs-media": /fs/tmpfs is one of them too.
ML=
pidin ar 2>/dev/null | grep "/vdev-medialaunch " | grep -v grep > "$RAW"
while read -r _p _c; do
    case "$_p" in ""|*[!0-9]*) continue ;; esac
    case "$_c" in *[!A-Za-z0-9\ /._,=-]*) ;; /*vdev-medialaunch\ *) ML="$_c" ;; esac
done < "$RAW"
if [ -n "$ML" ]; then
    slay -f -Q vdev-medialaunch 2>/dev/null; sleep "$TICK"
else diary "vdev-medialaunch not found: left alone"; fi
pidin ar 2>/dev/null | grep -e "ipod.*usb:" -e "ipod.*busno=" | grep -v grep > "$RAW"
while read -r _p _c; do case "$_p" in ""|*[!0-9]*) continue ;; esac; kill "$_p"; done < "$RAW"
rm -f "${RAW:?}"; sleep "$TICK"

# No CP_KEYS folder of Android Auto here: it has ended by itself, nobody is asked to stop.
export MFI_DIR="${D}/identity" CP_VIDEO="$D" CP_SECONDS="${MP_SECONDS:-86400}" CP_PLUG="${MP_PLUG:-120}" CP_KEYS=/none CP_WAIT_KEYS=1 CP_TRUST="$(trust_file)"
"${D}/cp-stack" > "$STK" 2>&1 &
S=$!; T=0; AT=; AGAIN=0; ON=
while :; do
    if ! kill -0 "$S" 2>/dev/null; then
        wait "$S" 2>/dev/null; C=$?
        # the link broke before the picture: again, three times at most
        [ "$C" = 1 ] && [ -z "$ON" ] && [ "$AGAIN" -lt 3 ] && grep "usbmux pipes open" "$STK" > /dev/null 2>&1 || break
        AGAIN=$((AGAIN + 1)); diary "the link broke after $T s, again ($AGAIN)"; echo "(the link broke: again, $AGAIN)" >> "$STK"
        show replug 30; AT=; sleep "$TICK"; "${D}/cp-stack" >> "$STK" 2>&1 &
        S=$!
    fi
    # only until the picture is there: afterwards nothing here costs the MMI time
    if [ -z "$ON" ]; then
        if grep "CARPLAY PICTURE ON THE SCREEN" "$STK" > /dev/null 2>&1; then ON=1; unshow; diary "the picture is on the screen after $T s"
        elif grep -e "iPhone seen" -e "CarPlay configuration" "$STK" > /dev/null 2>&1; then [ "$AT" = connect ] || [ "$AGAIN" -gt 0 ] || { AT=connect; show connect 60; }
        elif grep "plug in the iPhone\.\.\." "$STK" > /dev/null 2>&1; then [ "$AT" = start ] || { AT=start; show start 125; }
        elif grep "making the car" "$STK" > /dev/null 2>&1; then [ "$AT" = keys ] || { AT=keys; show keys 430; }; fi
    fi
    sleep "$TICK"; T=$((T + 1))
done
unshow
diary "CarPlay ended after $T s, code $C"

BACK=1
chip_is_audis || { "${D}/cp-dsp" off > /dev/null 2>&1; "${D}/cp-chip" off > /dev/null 2>&1; chip_is_audis || BACK=; }
if [ -n "$ML" ]; then
    pidin ar 2>/dev/null | grep "/vdev-medialaunch " | grep -v grep > /dev/null || {
        # as Audi starts it: our own "ignore signals" must not be handed down, else nothing could stop it later
        ( trap - HUP INT TERM; set -f; exec $ML ) > /dev/null 2>&1 < /dev/null &
        sleep "$TICK"; pidin ar 2>/dev/null | grep "/vdev-medialaunch " | grep -v grep > /dev/null && diary "Audi's iPod program runs again" || diary "Audi's iPod program did NOT start again: it comes back with the next MMI start"; }
fi
# the whole log once, at the end, personal things hidden. A very long one: its start and its end
if [ -n "$DIARY" ]; then
    diary_last "$STK"
    [ -d "${DIARY}/last-run" ] || mkdir "${DIARY}/last-run" 2>/dev/null
    [ -f "${DIARY}/last-run/stack.txt" ] && mv "${DIARY}/last-run/stack.txt" "${DIARY}/last-run/stack-before.txt"
    _l="$(sed -n '$=' "$STK")"; _l="${_l:-0}"
    if [ "$_l" -gt 3000 ]; then { sed -n '1,500p' "$STK"; echo "(left out)"; sed -n "$((_l - 2400)),\$p" "$STK"; } > "$RAW"; else sed '' "$STK" > "$RAW"; fi
    sed -f "$HIDE" "$RAW" > "${DIARY}/last-run/stack.txt" 2>/dev/null || rm -f "${DIARY:?}/last-run/stack.txt"
fi
if [ -z "$BACK" ] || [ "$C" = 3 ]; then diary "the video chip or Audi's player needs a restart"; rm -f "${STK:?}"; say trouble 15; leave 4; fi
grep "no CarPlay mode in" "$STK" > /dev/null 2>&1 && { rm -f "${STK:?}"; say nophone 10; leave 0; }
[ -n "$ON" ] || { [ "$C" = 0 ] || { rm -f "${STK:?}"; say broken 12; leave 0; }; }
rm -f "${STK:?}"; leave 0
