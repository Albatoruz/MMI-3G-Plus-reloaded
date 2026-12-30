#!/bin/ksh
# CarPlay diagnostic card for the Audi MMI 3G+ (@VERSION@).
# RUNS our wired CarPlay: switches the iPhone into CarPlay mode, pairs, proves the car's identity, brings up the network and AirPlay,
# and shows the picture through our decoder on the video chip. No sound and no knob yet. For that it stops the stock iPod driver and
# changes the video chip's memory (put back at the end). Nothing is installed: a power cycle brings the MMI back to normal.
SDPATH="${1:-$SDPATH}"
[ -n "$SDPATH" ] && [ "$SDPATH" != "/" ] && [ -d "$SDPATH" ] || exit 1
. "${SDPATH}/common.sh"
renice 54 -p $$ >/dev/null 2>&1

# one at a time (card taken out and put back)
if [ -f "$LOCK" ]; then read -r _o < "$LOCK"; [ -n "$_o" ] && kill -0 "$_o" 2>/dev/null && exit 0; fi
mkdir "${SDPATH}/logs" 2>/dev/null
( echo > "${SDPATH}/logs/probe" ) 2>/dev/null || exit 1       # a locked/read-only card: nowhere to write
rm -f "${SDPATH:?}/logs/probe"
echo $$ > "$LOCK"
N=1; while [ -d "${SDPATH}/logs/run-$N" ]; do N=$((N + 1)); done
OUT="${SDPATH}/logs/run-$N"; mkdir "$OUT" || exit 1
exec > "${OUT}/log.txt" 2>&1
echo "==== CarPlay diagnostic card @VERSION@, run $N"; date
echo "software: $(cat "$TRAIN_FILE" 2>/dev/null)"
hide_rules > "$HIDE"
[ -f "$MU_CFG" ] || { echo "NOT DONE: this is not an MMI 3G+ (9411) main unit"; rm -f "${LOCK:?}"; exit 1; }

R="${MP_RAM:-/fs/tmpfs/cp}"
for _f in stack show; do
    cp "${SDPATH}/bin/cp-$_f" "${TMP_DIR}/cp-$_f" && chmod 755 "${TMP_DIR}/cp-$_f" || echo "cp-$_f is missing on the card"
done
[ -x "${TMP_DIR}/cp-stack" ] || { echo "NOT DONE: cp-stack missing"; rm -f "${LOCK:?}"; exit 1; }

# MFi identity: the OWNER copies their own certificate.p7b + identity.pk8 into <card>/carplay/mfi BEFORE the
# run. It is NEVER part of the card image and is read only from the card. Without it the stack still runs and
# stops at authentication (which already proves the whole USB + pairing + TLS + IP chain on the car).
MFI="${SDPATH}/carplay/mfi"
if [ -f "${MFI}/identity.pk8" ] && [ -f "${MFI}/certificate.p7b" ]; then
    echo "MFi identity present on the card"
else
    echo "no MFi identity on the card: the stack will stop at authentication (still a useful result)"
fi

VFILES="cp-chip cp-dsp cpdsp.bin blank25.mp4"
clean() {
    for _f in $VFILES; do rm -f "${R:?}/$_f"; done
    rm -f "${TMP_DIR:?}/cp-stack" "${TMP_DIR:?}/cp-show" "${RAW:?}" "${HIDE:?}" "${LOCK:?}"
}
# Taken out early or stopped: never leave the video chip half way.
trap '' HUP INT TERM

# The picture: only on the software we know, with the chip as Audi left it and Android Auto not using it. Otherwise only the connection is tested.
chip_is_audis() { "$R/cp-dsp" check "$R/cpdsp.bin" > "$RAW" 2>&1; cat "$RAW"; grep "= Audi's" "$RAW" > /dev/null; }
VIDEO=; WHY=
case "$(cat "$TRAIN_FILE" 2>/dev/null)" in *K0942_4*) ;; *) WHY="made for software K0942_4 only" ;; esac
pidin ar 2>/dev/null | grep -v grep | grep -e "aa-chip run" -e "cp-chip run" > /dev/null && WHY="Android Auto is using the video chip"
if [ -z "$WHY" ]; then
    [ -d "$R" ] || mkdir "$R"
    for _f in $VFILES; do cp "${SDPATH}/bin/$_f" "$R/$_f" && chmod 755 "$R/$_f" || WHY="$_f could not be copied"; done
    [ -z "$WHY" ] && { chip_is_audis || WHY="the video chip is not as expected"; }
fi
if [ -z "$WHY" ]; then VIDEO="$R"; echo "picture: through the video chip"; else echo "picture: OFF ($WHY)"; fi

# Temporarily stop the stock iPod driver so our stack can claim the iPhone (it grabs 05ac first otherwise).
# We do NOT restart it: a power cycle brings it back. This is the only thing the card changes on the MMI.
echo "-- stopping the stock iPod driver for this session (a power cycle restores it)"
slay -f -Q vdev-medialaunch 2>/dev/null
slay -f -Q io-fs-media 2>/dev/null
sleep 1

picture start 15 &
echo "-- running CarPlay (up to 15 minutes, ends when the iPhone is unplugged)"
date
export MFI_DIR="$MFI" CP_VIDEO="$VIDEO" CP_SECONDS="${MP_SECONDS:-900}"
guard 1220 "${TMP_DIR}/cp-stack"
echo "-- finished"; date

# redact personal things from the stack's output before it is kept
if sed -f "$HIDE" "$RAW" > "${OUT}/stack.txt" 2>/dev/null; then
    rm -f "${RAW:?}"
else
    rm -f "${RAW:?}" "${OUT:?}/stack.txt"; echo "could not hide personal things in the stack log: not kept"
fi

# Audi's own decoder back, compared
BACK=1
if [ -n "$VIDEO" ]; then chip_is_audis || { "$R/cp-dsp" off; "$R/cp-chip" off; chip_is_audis || { BACK=; echo "Audi's decoder is NOT back: RESTART THE MMI"; }; }; fi

# how far it got, from the furthest point down
L="${OUT}/stack.txt"; P=done
if   grep "CARPLAY PICTURE ON THE SCREEN" "$L" > /dev/null 2>&1; then V="CarPlay picture on the screen"
elif grep "FIRST PICTURE from the phone" "$L" > /dev/null 2>&1; then V="the iPhone sent its picture, but it did not reach the screen"
elif grep "PAIRED:" "$L" > /dev/null 2>&1; then V="AirPlay paired, no picture came from the iPhone"
elif grep "reached the AirPlay" "$L" > /dev/null 2>&1; then V="the iPhone connected to AirPlay, pairing did not finish"
elif grep "AUTHENTICATION SUCCEEDED" "$L" > /dev/null 2>&1; then V="Apple authentication succeeded, no AirPlay connection"
elif grep "^paired" "$L" > /dev/null 2>&1; then V="the iPhone trusts the car, Apple authentication did not succeed"
elif grep "iPhone" "$L" 2>/dev/null | grep -v "plug in the iPhone" > /dev/null; then V="the iPhone was seen, no trust yet"
else V="no iPhone seen: try another cable"; P=nophone; fi
[ -n "$BACK" ] || P=trouble
echo "RESULT: $V"; echo "$V" > "${OUT}/RESULT.txt"; date
picture "$P" 20
clean
exit 0
