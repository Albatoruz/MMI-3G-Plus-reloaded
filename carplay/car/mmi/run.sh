#!/bin/ksh
# CarPlay diagnostic card for the Audi MMI 3G+ (@VERSION@).
# RUNS our wired CarPlay: switches the iPhone into CarPlay mode, pairs, proves the car's identity, brings up the network and AirPlay,
# and shows the picture through our decoder on the video chip. No sound and no knob yet. For that it stops the stock iPod driver and
# changes the video chip's memory (put back at the end). Nothing is installed: a power cycle brings the MMI back to normal.
SDPATH="${1:-$SDPATH}"
[ -n "$SDPATH" ] && [ "$SDPATH" != "/" ] && [ -d "$SDPATH" ] || exit 1
if [ -n "$CP_IN_RAM" ]; then . "${MP_TMP:-/tmp}/cp-common.sh"; else . "${SDPATH}/common.sh"; fi
renice 54 -p $$ >/dev/null 2>&1

if [ -z "$CP_IN_RAM" ]; then
    # one at a time (card taken out and put back: the first run goes on and saves to the card again)
    if [ -f "$LOCK" ]; then read -r _o < "$LOCK"; [ -n "$_o" ] && kill -0 "$_o" 2>/dev/null && exit 0; fi
    mkdir "${SDPATH}/logs" 2>/dev/null
    ( echo > "${SDPATH}/logs/probe" ) 2>/dev/null || exit 1       # a locked/read-only card: nowhere to write
    rm -f "${SDPATH:?}/logs/probe"
    echo $$ > "$LOCK"
    # go on from memory: the shell reads its script piece by piece, a card taken out early must not stop the clean-up
    cp "${SDPATH}/run.sh" "${TMP_DIR}/cp-run.sh" && cp "${SDPATH}/common.sh" "${TMP_DIR}/cp-common.sh" && { export CP_IN_RAM=1; exec "${MP_SH:-/bin/ksh}" "${TMP_DIR}/cp-run.sh" "$SDPATH"; }
fi
N=1; while [ -d "${SDPATH}/logs/run-$N" ]; do N=$((N + 1)); done
OUT="${SDPATH}/logs/run-$N"; mkdir "$OUT" || exit 1
exec > "${OUT}/log.txt" 2>&1
echo "==== CarPlay diagnostic card @VERSION@, run $N"; date
echo "software: $(cat "$TRAIN_FILE" 2>/dev/null)"
hide_rules > "$HIDE"
[ -f "$MU_CFG" ] || { echo "NOT DONE: this is not an MMI 3G+ (9411) main unit"; rm -f "${LOCK:?}"; exit 1; }

R="${MP_RAM:-/fs/tmpfs/cp}"
STK="${TMP_DIR}/cp-stack.txt"
for _f in stack show usb; do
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
    rm -f "${TMP_DIR:?}/cp-stack" "${TMP_DIR:?}/cp-show" "${TMP_DIR:?}/cp-usb" "${TMP_DIR:?}/cp-run.sh" "${TMP_DIR:?}/cp-common.sh" "${STK:?}" "${RAW:?}" "${HIDE:?}" "${LOCK:?}"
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

# ---- what the MMI itself says: Audi's side, for finding out why something failed ----
# What is installed: names, sizes, checksums and a few settings lines, no Audi file is copied.
installed() {
    for _f in /sbin/io-usb /sbin/io-fs-media /mnt/ifs-root/usr/bin/vdev-medialaunch /mnt/ifs-root/usr/bin/usbcheck /mnt/ifs-root/usr/bin/dev-i2c-hbfpga \
              /lib/dll/iofs-ipod.so /lib/dll/iofs-usb-ipod.so /lib/dll/iofs-ser-ipod.so /lib/dll/deva-ctrl-ipod.so /etc/ipod.cfg; do
        [ -f "${SYS}$_f" ] && cksum "${SYS}$_f" || echo "not there: $_f"
    done
    echo "-- drivers that could talk to an Apple chip"
    ls "${SYS}/lib/dll" "${SYS}/mnt/ifs-root/lib/dll" "${SYS}/mnt/efs-system/lib/dll" 2>/dev/null | grep -i -e ipod -e iofs -e i2c -e acp -e auth
    echo "-- how the MMI starts them"
    grep -i -e "0x05ac,device=0x12ff" "${SYS}/etc/umass-enum.cfg" "${SYS}/mnt/ifs-root/etc/umass-enum_def.cfg" "${SYS}/mnt/ifs-root/etc/umass-enum_hub.cfg" 2>/dev/null
    grep -i -e "d ipod" -e medialaunch -e "i2c" "${SYS}/etc/mmi3g-srv-starter.cfg" "${SYS}/mnt/ifs-root/etc/mmi3g-srv-starter.cfg" 2>/dev/null
    grep -i -e "^cta" -e "^hardware" -e "^model" "${SYS}/etc/ipod.cfg" 2>/dev/null
}
# Never "pidin fds" or "pidin mem" for all programs: that hangs on this MMI.
programs() { pidin ar | grep -i -e ipod -e fs-media -e io-audio -e io-usb -e medialaunch -e mme -e i2c -e usbcheck -e usbpower | grep -v grep; }
nodes() {
    for _d in i2c0 i2c1 i2c2 medialauncher serfpga3 usbPowerMonitor io-sdc; do [ -e "${SYS}/dev/$_d" ] && echo "there: /dev/$_d" || echo "not there: /dev/$_d"; done
    ls "${SYS}/dev/io-usb" "${SYS}/dev/snd" "${SYS}/fs"
}
# Only lines about USB, the iPod software and Apple's chip; the phone module's lines are left out. Text in "..." can be the
# phone's name or a song: hidden here, also when the iPod driver never told us the name.
messages() {
    sloginfo | grep -i -e medialaunch -e ipod -e iphone -e apple -e iap -e 05ac -e usb -e hci -e io-fs -e io-audio -e deva-ctrl -e i2c -e acp -e mme -e authen -e serfpga3 -e nvidia -e io-media -e dsp -e layermanager -e procnto -e "SIGSEGV" | grep -v -i -e serusb -e "AT+" -e "Vendor.0x1bc7" | sed -e 's/"[^"]*"/"(text)"/g'
}
snap() {
    card_there || return 0
    echo "-- the MMI's state: $1"; date
    guard 10 "${TMP_DIR}/cp-usb" now; keep "$1-usb.txt"
    guard 20 programs; keep "$1-programs.txt"
    guard 20 nodes; keep "$1-devices.txt"
    guard 40 messages; keep "$1-messages.txt"
}
# our program's log so far, personal things hidden. Whole file each time: what is on the card is never half a line old.
save_stack() {
    card_there || return 1
    if sed -f "$HIDE" "$STK" > "${OUT}/stack.new" 2>/dev/null; then mv "${OUT}/stack.new" "${OUT}/stack.txt" 2>/dev/null
    else rm -f "${OUT:?}/stack.new"; return 1; fi
}

guard 30 installed; keep "installed.txt"
snap 1-before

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
"${TMP_DIR}/cp-stack" > "$STK" 2>&1 &
S=$!; T=0; NEXT=10; MARKS="60 180 420 780"
# The log goes to the card while CarPlay runs: every 20 s, after 5 minutes every minute. The MMI's own messages at MARKS (they are overwritten in time).
while kill -0 "$S" 2>/dev/null; do
    [ "$T" -ge "${MP_MAX:-1220}" ] && { kill -9 "$S" 2>/dev/null; echo "STOPPED: no end after $T s"; echo "(stopped by the card after $T s)" >> "$STK"; break; }
    sleep "${MP_TICK:-1}"; T=$((T + 1))
    [ "$T" -ge "$NEXT" ] && { save_stack; [ "$T" -ge 300 ] && NEXT=$((T + 60)) || NEXT=$((T + 20)); }
    for _m in $MARKS; do [ "$T" = "$_m" ] && card_there && { guard 40 messages; keep "2-after-${_m}s-messages.txt"; }; done
done
wait "$S" 2>/dev/null; echo "-- CarPlay ended, code $?"; date
_n=0; while ! card_there && [ "$_n" -lt 60 ]; do sleep "${MP_TICK:-1}"; _n=$((_n + 1)); done      # taken out: put it back within a minute
card_there && exec >> "${OUT}/log.txt" 2>&1       # after that the old open file writes nowhere
save_stack || echo "could not save our log with the personal things hidden: not kept"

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
elif grep -e "^paired" -e "\] paired" "$L" > /dev/null 2>&1; then V="the iPhone trusts the car, Apple authentication did not succeed"
elif grep "iPhone" "$L" 2>/dev/null | grep -v "plug in the iPhone" > /dev/null; then V="the iPhone was seen, no trust yet"
else V="no iPhone seen: try another cable"; P=nophone; fi
[ -n "$BACK" ] || P=trouble
snap 3-end
# App connect's own logs, if Android Auto is installed
for _f in "${RUN}/aa.log" "${RUN}/aa-bt.log" "${STATE}/aa-diary.log" "${STATE}/aa-last.log" "${STATE}/start.log" "${STATE}/aa.conf"; do
    [ -f "$_f" ] || continue
    cp "$_f" "$RAW" 2>/dev/null && keep "appconnect-${_f##*/}.txt"
done
echo "RESULT: $V"; { echo "$V"; grep "PHONE: " "$L" 2>/dev/null; } > "${OUT}/RESULT.txt"; date
picture "$P" 20
clean; exit 0
