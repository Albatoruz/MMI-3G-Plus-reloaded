#!/bin/ksh
# iPhone log card for the Audi MMI 3G+. Reads only: nothing on the MMI is changed, installed or restarted.
SDPATH="${1:-$SDPATH}"
[ -n "$SDPATH" ] && [ "$SDPATH" != "/" ] && [ -d "$SDPATH" ] || exit 1
. "${SDPATH}/common.sh"
renice 54 -p $$ >/dev/null 2>&1

# one at a time (the card taken out and put back)
if [ -f "$LOCK" ]; then read -r _o < "$LOCK"; [ -n "$_o" ] && kill -0 "$_o" 2>/dev/null && exit 0; fi
( echo > "${SDPATH}/logs/probe" ) 2>/dev/null || mkdir "${SDPATH}/logs" 2>/dev/null
( echo > "${SDPATH}/logs/probe" ) 2>/dev/null || exit 1        # a locked card: nowhere to write
rm -f "${SDPATH:?}/logs/probe"
echo $$ > "$LOCK"
N=1; while [ -d "${SDPATH}/logs/run-$N" ]; do N=$((N + 1)); done
OUT="${SDPATH}/logs/run-$N"; mkdir "$OUT" || exit 1
exec > "${OUT}/log.txt" 2>&1
echo "==== iPhone log card @VERSION@, run $N"; date
hide_rules > "$HIDE"
U=
clean() {
    [ -n "$U" ] && kill "$U" 2>/dev/null
    rm -f "${TMP_DIR:?}/cp-usb" "${TMP_DIR:?}/cp-show" "${RAW:?}" "${RAW:?}.2" "${HIDE:?}" "${LOCK:?}"
}
finish() {      # picture, message
    [ -n "$U" ] && { kill "$U" 2>/dev/null; sleep "${MP_TICK:-1}"; U=; }
    # the phone's name may only have become known at the end: go over every file once more
    for _f in "${OUT}"/*.txt; do
        [ "${_f##*/}" = log.txt ] && continue
        sed -f "$HIDE" "$_f" > "$RAW" 2>/dev/null && cp "$RAW" "$_f" 2>/dev/null || { rm -f "${_f:?}"; echo "${_f##*/}: could not hide the personal things, not kept"; }
    done
    echo "RESULT: $2"; date
    picture "$1" 15
    clean
    exit 0
}
trap 'clean; exit 1' HUP INT TERM

echo "software: $(cat "$TRAIN_FILE" 2>/dev/null)"
[ -f "$MU_CFG" ] || finish none "NOT DONE: this is not an MMI 3G+ (9411) main unit"
for _f in usb show; do cp "${SDPATH}/bin/iphone-$_f" "${TMP_DIR}/cp-$_f" && chmod 755 "${TMP_DIR}/cp-$_f" || echo "iphone-$_f is missing on the card"; done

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
    sloginfo | grep -i -e medialaunch -e ipod -e iphone -e apple -e iap -e 05ac -e usb -e hci -e io-fs -e io-audio -e deva-ctrl -e i2c -e acp -e mme -e authen -e serfpga3 | grep -v -i -e serusb -e "AT+" -e "Vendor.0x1bc7" | sed -e 's/"[^"]*"/"(text)"/g'
}
info() {        # what Audi's iPod driver says about the phone and about the Apple chip (<authcoproc>)
    for _i in 0 1 2; do
        _d="${SYS}/fs/ipod$_i"
        guard 15 ls "$_d" "$_d/.FS_info."; _rc=$?
        grep "info.xml" "$RAW" >/dev/null 2>&1 || { [ "$_rc" = 0 ] || echo "/fs/ipod$_i: the driver does not answer"; continue; }
        keep "$1-ipod$_i-list.txt"
        guard 20 cat "$_d/.FS_info./info.xml"
        sed -e 's/</\
</g' "$RAW" | sed -e '/^ *$/d' > "${RAW}.2"; mv "${RAW}.2" "$RAW"
        learn "$RAW"
        keep "$1-ipod$_i-info.txt"
        echo "/fs/ipod$_i: the iPod driver is running, info kept"
    done
}
snap() {
    card_there || { clean; exit 0; }
    echo "-- $1"; date
    info "$1"
    guard 10 "${TMP_DIR}/cp-usb" now; keep "$1-usb-now.txt"
    guard 20 programs; keep "$1-programs.txt"
    guard 20 nodes; keep "$1-devices.txt"
    guard 40 messages; keep "$1-messages.txt"
}

guard 30 installed; keep "installed.txt"
snap 0-before
"${TMP_DIR}/cp-usb" 2400 > "${OUT}/usb.txt" 2>&1 &
U=$!
picture start 12 &

# Every time the iPhone is plugged in its clock starts again: pictures of the MMI's state at AT seconds after it. Unplugged too early:
# wait for it to come back. NOW = seconds since the start, counted in steps: the MMI may set its clock in between.
AT="${MP_AT:-5 20 60 120 180 300}"
NOW=0; LAST=$SECONDS; K=0; ON=; T0=0; OFF=0; BEST=0; FULL=; NEXT=; WAS=none
tick() { _d=$((SECONDS - LAST)); LAST=$SECONDS; [ "$_d" -lt 0 ] || [ "$_d" -gt 300 ] && _d=2; NOW=$((NOW + _d)); }
count() { _c="$(grep -c "$1" "${OUT}/usb.txt" 2>/dev/null)"; echo "${_c:-0}"; }
# only when something changes. "ls /fs" asks the system, not the iPod driver: a driver that hangs cannot stop it.
watch() {
    _s="$(ls "${SYS}/fs" "${SYS}/dev/snd" 2>/dev/null | grep ipod)"; _s="$(echo $_s)"; _s="${_s:-none}"
    [ "$_s" = "$WAS" ] || { echo "plug-in $K, +$((NOW - T0)) s: iPod parts of the MMI: $_s" >> "${OUT}/timeline.txt"; WAS="$_s"; }
}
echo "start, iPod parts of the MMI at each change (ipod0 = the iPod driver is ready, ipod-... = its sound device)" > "${OUT}/timeline.txt"
while :; do
    card_there || { clean; exit 0; }
    tick; C="$(count "^APPLE DEVICE described")"; G="$(count "^APPLE DEVICE GONE")"
    if [ "$C" -gt "$K" ]; then
        [ "$((C - K))" -gt 1 ] && echo "$((C - K)) quick plug-ins, following the last one"
        K="$C"; ON=1; T0="$NOW"; NEXT="$AT"
        echo "iPhone plugged in (no. $K) at $NOW s"; echo "plug-in $K, +0 s: iPhone there" >> "${OUT}/timeline.txt"
    fi
    P=$((NOW - T0))
    [ -n "$ON" ] && [ "$P" -gt "$BEST" ] && BEST="$P"
    watch
    if [ -n "$ON" ] && [ "$G" -ge "$C" ]; then
        ON=; OFF="$NOW"; echo "iPhone gone after $P s"; echo "plug-in $K, +$P s: iPhone gone" >> "${OUT}/timeline.txt"
        [ "$K" -le 6 ] && snap "plug$K-gone"
        picture again 10 &
    elif [ -n "$ON" ]; then
        _m=
        for _t in $NEXT; do [ "$P" -ge "$_t" ] && _m="$_t"; done
        if [ -n "$_m" ]; then
            _n=; for _t in $NEXT; do [ "$_t" -gt "$_m" ] && _n="$_n $_t"; done; NEXT="$_n"
            [ "$K" -le 6 ] && snap "plug$K-${_m}s"
            [ -z "$NEXT" ] && { FULL=1; break; }
        fi
    elif [ "$K" = 0 ]; then [ "$NOW" -ge "${MP_WAIT:-300}" ] && break
    else [ "$((NOW - OFF))" -ge "${MP_AGAIN:-120}" ] && break
    fi
    [ "$NOW" -ge "${MP_MAX:-1500}" ] && { echo "long enough"; break; }
    sleep "${MP_STEP:-2}"
done
[ "$K" = 0 ] && { echo "no Apple device on USB in $NOW s"; snap 9-no-iphone; }

# App connect's own logs, if it is installed
for _f in "${RUN}/aa.log" "${RUN}/aa-bt.log" "${STATE}/aa-last.log" "${STATE}/aa-diary.log" "${STATE}/start.log" "${STATE}/aa.conf"; do
    [ -f "$_f" ] || continue
    cp "$_f" "$RAW" 2>/dev/null && keep "appconnect-${_f##*/}.txt"
done
if [ -n "$FULL" ]; then finish done "DONE: iPhone watched to the end, plug-in no. $K"
elif [ -n "$ON" ]; then finish done "DONE, TIME LIMIT: at most $BEST s, $K plug-ins"
elif [ "$K" -gt 0 ]; then finish done "DONE, BUT UNPLUGGED EARLY: at most $BEST s, $K plug-ins"
else finish nophone "DONE, BUT NO IPHONE SEEN"; fi
