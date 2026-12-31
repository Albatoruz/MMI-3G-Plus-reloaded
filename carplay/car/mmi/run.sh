#!/bin/ksh
# CarPlay diagnostic card for the Audi MMI 3G+ (@VERSION@).
# RUNS our wired CarPlay: switches the iPhone into CarPlay mode, pairs, proves the car's identity, brings up the network and AirPlay,
# and shows the picture through our decoder on the video chip. No sound of its own yet, music goes over the car's Bluetooth. For that it stops the stock iPod driver and
# changes the video chip's memory (put back at the end). Nothing is installed: a power cycle brings the MMI
# back to normal. Only a small diary stays (common.sh).
SDPATH="${1:-$SDPATH}"
[ -n "$SDPATH" ] && [ "$SDPATH" != "/" ] && [ -d "$SDPATH" ] || exit 1
if [ -n "$CP_IN_RAM" ]; then . "${MP_TMP:-/tmp}/cp-common.sh"; else . "${SDPATH}/common.sh"; fi
# just below Audi's programs. Never "renice 54": that is priority 1 on the MMI, the keys took 5.5 minutes and the iPhone hung up (tester, test4)
renice 1 -p $$ >/dev/null 2>&1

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
diary_open; diary_copy mmi-before
diary "==== card @VERSION@, run $N, software $(cat "$TRAIN_FILE" 2>/dev/null)"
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

# Not while the MMI is still starting: Audi's main program runs only about 2:40 after power-on and keeps everything busy for another minute
# (measured by the Android Auto project), and its USB programs come up in that time. The card can be in from the start.
UP="$("${TMP_DIR}/cp-stack" uptime 2>/dev/null)"
case "$UP" in ""|*[!0-9]*) UP=0; echo "how long the MMI has been on: unknown, waiting the whole time" ;; esac
echo "the MMI has been on for $UP s"; diary "the MMI has been on for $UP s"
W=$((${MP_SETTLE:-240} - UP))
if [ "$W" -gt 0 ]; then
    echo "it is still starting: waiting $W s"; picture wait "$W" &
    while [ "$W" -gt 0 ]; do sleep "${MP_TICK:-1}"; W=$((W - 1)); done
    echo "-- waited"; date
fi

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

# how far it got, from the furthest point down
far() {
P=done
if   grep "PLAYER HAS STOPPED" "$STK" > /dev/null 2>&1; then V="the picture stopped, Audi's player had ended: restart the MMI"; P=trouble
elif grep "CARPLAY PICTURE ON THE SCREEN" "$STK" > /dev/null 2>&1; then V="CarPlay picture on the screen"
elif grep "FIRST PICTURE from the phone" "$STK" > /dev/null 2>&1; then V="the iPhone sent its picture, but it did not reach the screen"
elif grep "PAIRED:" "$STK" > /dev/null 2>&1; then V="AirPlay paired, no picture came from the iPhone"
elif grep "reached the AirPlay" "$STK" > /dev/null 2>&1; then V="the iPhone connected to AirPlay, pairing did not finish"
elif grep "AUTHENTICATION SUCCEEDED" "$STK" > /dev/null 2>&1; then V="Apple authentication succeeded, no AirPlay connection"
elif grep -e "^paired" -e "\] paired" "$STK" > /dev/null 2>&1; then V="the iPhone trusts the car, Apple authentication did not succeed"
elif grep "usbmux pipes open" "$STK" > /dev/null 2>&1; then V="the iPhone answers over USB, no trust yet"
elif grep "CarPlay configuration" "$STK" > /dev/null 2>&1; then V="the iPhone switched to CarPlay mode, but its data channel did not open"
elif grep -e "iPhone seen" -e "attach to the iPhone" "$STK" > /dev/null 2>&1; then V="the iPhone was seen, no trust yet"
else V="no iPhone seen: try another cable"; P=nophone; fi
}

guard 30 installed; keep "installed.txt"
snap 1-before; diary_run

# Temporarily stop what would take the iPhone: the program that starts Audi's iPod drivers for USB, and the ones it started if an iPhone is in already.
# Never "slay io-fs-media": /fs/tmpfs, the memory our files are in, is an io-fs-media too (test4 lost them that way).
# We do NOT restart it: a power cycle brings it back.
echo "-- stopping the stock iPod driver for this session (a power cycle restores it)"
slay -f -Q vdev-medialaunch 2>/dev/null
sleep 1
pidin ar 2>/dev/null | grep -e "ipod.*usb:" -e "ipod.*busno=" | grep -v grep > "$RAW"
while read -r _p _rest; do
    case "$_p" in ""|*[!0-9]*) continue ;; esac
    echo "stopping Audi's iPod driver $_p: $_rest"; kill "$_p"
done < "$RAW"
rm -f "${RAW:?}"
[ -z "$VIDEO" ] || [ -f "$R/cp-dsp" ] || { VIDEO=; echo "picture: OFF (our files are gone from the memory)"; }
sleep 1

ssh_state "before CarPlay"
ASKED=   # "plug in the iPhone" only when CarPlay is ready for it: the first time it makes its keys first, up to 5 minutes
echo "-- running CarPlay (6 minutes to plug in the iPhone, then up to 15 minutes; ends when the iPhone is unplugged)"
date
export MFI_DIR="$MFI" CP_VIDEO="$VIDEO" CP_SECONDS="${MP_SECONDS:-900}" CP_TRUST="$(trust_file)"
"${TMP_DIR}/cp-stack" > "$STK" 2>&1 &
_p=$!
diary "CarPlay started, picture ${VIDEO:+on}${WHY:+off: $WHY}"
S=$_p; WAS=; T=0; KEYS=; AGAIN=0; NEXT=10; MARKS="60 180 420 780 1140"
# The log goes to the card while CarPlay runs: every 20 s, after 5 minutes every minute. The MMI's own messages at MARKS (they are overwritten in time).
while :; do
    if ! kill -0 "$S" 2>/dev/null; then
        # the link broke before the session (code 1, the iPhone had answered): once more, three times at most. test9 run 1: the iPhone was still in an old session.
        wait "$S" 2>/dev/null; _c=$?
        [ "$_c" = 1 ] && [ "$AGAIN" -lt 3 ] && [ "$T" -lt 600 ] && grep "usbmux pipes open" "$STK" > /dev/null 2>&1 || break
        AGAIN=$((AGAIN + 1)); echo "(the link broke: CarPlay starts again, $AGAIN)" >> "$STK"; echo "-- code $_c, CarPlay starts again ($AGAIN)"; diary "the link broke after $T s, CarPlay starts again ($AGAIN)"
        picture replug 15 &
        sleep "${MP_TICK:-1}"; "${TMP_DIR}/cp-stack" >> "$STK" 2>&1 &
        S=$!
    fi
    [ "$T" -ge "${MP_MAX:-1560}" ] && { kill -9 "$S" 2>/dev/null; wait "$S" 2>/dev/null; _c=$?; echo "STOPPED: no end after $T s"; echo "(stopped by the card after $T s)" >> "$STK"; break; }
    sleep "${MP_TICK:-1}"; T=$((T + 1))
    if [ -z "$ASKED" ]; then
        if grep "plug in the iPhone\.\.\." "$STK" > /dev/null 2>&1; then ASKED=1; echo "-- ready for the iPhone after $T s"; diary "ready for the iPhone after $T s"; picture start 30 &
        elif grep "making the car" "$STK" > /dev/null 2>&1; then      # in turns of 10 s, waited for: two of our pictures never at once
            [ -n "$KEYS" ] || { KEYS=1; echo "-- making the keys first"; }; picture keys 10; T=$((T + 10)); fi
    fi
    [ "$T" -ge "$NEXT" ] && { save_stack; far; [ "$V" = "$WAS" ] || { WAS="$V"; diary "$V"; diary_last "$STK"; ssh_state "after $T s"; }; [ "$T" -ge 300 ] && NEXT=$((T + 60)) || NEXT=$((T + 20)); }
    [ -n "$ASKED" ] && case "$T" in 90|180|270) grep -e "iPhone seen" -e "CarPlay configuration" "$STK" > /dev/null 2>&1 || picture start 15 & ;; esac      # nothing plugged in yet: say it again
    for _m in $MARKS; do [ "$T" = "$_m" ] && card_there && { guard 40 messages; keep "2-after-${_m}s-messages.txt"; diary_last "$STK"; diary_run; ssh_state "after $T s"; }; done
done
echo "-- CarPlay ended, code $_c"; date; diary "CarPlay ended after $T s, code $_c"; diary_last "$STK"
_n=0; while ! card_there && [ "$_n" -lt 60 ]; do sleep "${MP_TICK:-1}"; _n=$((_n + 1)); done      # taken out: put it back within a minute
card_there && exec >> "${OUT}/log.txt" 2>&1       # after that the old open file writes nowhere
save_stack || echo "could not save our log with the personal things hidden: not kept"

# Audi's own decoder back, compared
BACK=1
if [ -n "$VIDEO" ]; then chip_is_audis || { "$R/cp-dsp" off; "$R/cp-chip" off; chip_is_audis || { BACK=; echo "Audi's decoder is NOT back: RESTART THE MMI"; }; }; fi

L="${OUT}/stack.txt"; far; [ "$V" = "$WAS" ] || diary "$V"
[ -n "$BACK" ] || P=trouble
snap 3-end
# App connect's own logs, if Android Auto is installed
for _f in "${RUN}/aa.log" "${RUN}/aa-bt.log" "${STATE}/aa-diary.log" "${STATE}/aa-last.log" "${STATE}/start.log" "${STATE}/aa.conf"; do
    [ -f "$_f" ] || continue
    cp "$_f" "$RAW" 2>/dev/null && keep "appconnect-${_f##*/}.txt"
done
ssh_state "at the end"
diary "finished, Audi's decoder $([ -n "$BACK" ] && echo "is back" || echo "is NOT back")"
echo "RESULT: $V"; { echo "$V"; grep "PHONE: " "$L" 2>/dev/null; } > "${OUT}/RESULT.txt"; date; diary_copy mmi; diary_run
picture "$P" 20
clean; exit 0
