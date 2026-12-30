# Used by both cards. MP_* change the paths for tests on a PC. pdksh, only commands the MMI has.
LSD_DIR="${MP_LSD_DIR:-/lsd}"
FLASH_MNT="${MP_FLASH_MOUNT:-/mnt/efs-system}"
PERSIST_MNT="${MP_PERSIST_MOUNT:-/mnt/efs-persist}"
MP_ROOT="${MP_ROOT:-/mnt/efs-system/mmi3gplus}"
STATE="${MP_STATE:-/mnt/efs-persist/mmi3gplus}"
HDD="${MP_HDD:-/mnt/mediadisk}"
AA="${HDD}/mmi3gplus/aa"
RUN="${MP_RUN:-/fs/tmpfs/aa}"
TMP_DIR="${MP_TMP:-/tmp}"
TRAIN_FILE="${MP_TRAIN_FILE:-/dev/shmem/sw_trainname.txt}"
JXE="${MP_JXE:-/lsd/lsd.jxe}"
MU_CFG="${MP_MU_CFG:-/etc/pci-3g_9411.cfg}"
FACTORY="${LSD_DIR}/lsd.sh.mmi3gplus-factory"
STOCK_CKSUM="@STOCK@"
HDD_RW=no

sum_of() {
    [ -f "$1" ] || return 1
    set -- $(cksum "$1" 2>/dev/null)
    [ -n "$2" ] && echo "$1 $2"
}
# copy beside the target, compare, then swap in. $3 = expected "cksum size"
safe_copy() {
    if cp "$1" "$2.aa-new" 2>/dev/null && [ "$(sum_of "$2.aa-new")" = "$3" ]; then
        chmod 755 "$2.aa-new" 2>/dev/null
        mv "$2.aa-new" "$2" 2>/dev/null && [ "$(sum_of "$2")" = "$3" ] && return 0
    fi
    rm -f "${2:?}.aa-new" 2>/dev/null
    return 1
}
writable() { ( echo probe > "${1:?}/aa.probe" ) 2>/dev/null && rm -f "${1:?}/aa.probe" 2>/dev/null; }
make_writable() { writable "$1" || { mount -uw "$2" 2>&1; writable "$1"; }; }
disk_ro() { [ "$HDD_RW" = yes ] && mount -u -r "$HDD" 2>&1; HDD_RW=no; }
start_kind() {      # what /lsd/lsd.sh is
    if [ "$(sum_of "${LSD_DIR}/lsd.sh")" = "$STOCK_CKSUM" ]; then echo audi
    elif grep "APPCONNECT-WRAPPER" "${LSD_DIR}/lsd.sh" >/dev/null 2>&1; then echo ours
    elif grep "MMI3GPLUS-WRAPPER" "${LSD_DIR}/lsd.sh" >/dev/null 2>&1; then echo foreign
    else echo other; fi
}
report() {
    {
        echo "==== App connect report"; date
        echo "software: $(cat "$TRAIN_FILE" 2>/dev/null)"
        echo "start file: $(start_kind), Audi's copy: $(sum_of "$FACTORY")"
        for _f in marker boot.ok fails disabled start.log j9-boot.log aa.conf; do
            [ -f "${STATE}/$_f" ] && { echo "-- $_f"; cat "${STATE}/$_f"; }
        done
        ls -l "$MP_ROOT" "$AA"
        df -k
        [ -f "${RUN}/aa.log" ] && cp "${RUN}/aa.log" "${SDPATH}/aa-log.txt"
    } >> "${SDPATH}/report.txt" 2>/dev/null
    save_logs
}
# All our logs in one folder on the card (logs/), ready to send. Bluetooth addresses become "(address)"; the Wi-Fi password is never logged.
HX='[0-9A-Fa-f][0-9A-Fa-f]'
save_logs() {
    _ld="${SDPATH}/logs"
    mkdir -p "$_ld" 2>/dev/null || return 0
    for _f in "${RUN}/aa.log" "${RUN}/aa-bt.log" "${RUN}/aa-bt.log.1" "${RUN}/aa-wifi.txt" "${STATE}/aa-diary.log" "${STATE}/aa-diary.log.1" \
              "${STATE}/aa-last.log" "${STATE}/start.log" "${STATE}/aa.conf" "${SDPATH}/report.txt" "${SDPATH}/log.txt"; do
        [ -f "$_f" ] || continue
        _n="${_f##*/}"; case "$_n" in *.txt) ;; *) _n="${_n}.txt" ;; esac
        sed -e "s/${HX}:${HX}:${HX}:${HX}:${HX}:${HX}/(address)/g" "$_f" > "${_ld}/${_n}" 2>/dev/null || rm -f "${_ld}/${_n}"
    done
    { echo "App connect logs, $(date)"; echo "Send this whole folder. Bluetooth addresses are hidden; read the files first if you want: they can name your phone."; } > "${_ld}/README.txt" 2>/dev/null
    return 0
}
# One result picture: with our own aa-show, or with the picture program of the tester's own update media, which holds the screen until it is stopped.
show_result() {
    _sp="${SDPATH}/bin/aa-show"; _pic="${SDPATH}/lib/$1.aapic"
    [ -f "$_sp" ] || { _sp="${SDPATH}/bin/showScreen"; _pic="${SDPATH}/lib/$1.png"; }
    [ -f "$_sp" ] && [ -f "$_pic" ] || return 0
    cp "$_sp" "${TMP_DIR}/aa-show" 2>/dev/null && chmod 755 "${TMP_DIR}/aa-show" || return 0
    "${TMP_DIR}/aa-show" "$_pic" 12 >/dev/null 2>&1 &
    _p=$!
    sleep "${MP_HOLD:-14}"
    kill "$_p" 2>/dev/null; sleep "${MP_KILL:-1}"; kill -9 "$_p" 2>/dev/null
    rm -f "${TMP_DIR:?}/aa-show"
}
result() {          # picture, exit code, message
    disk_ro
    echo "RESULT: $3"
    report
    show_result "$1"
    exit "$2"
}
start_log() {
    renice 54 -p $$ >/dev/null 2>&1
    if ( echo >> "${SDPATH}/log.txt" ) 2>/dev/null; then exec >> "${SDPATH}/log.txt" 2>&1; else exec >> "${TMP_DIR}/aa-card-log.txt" 2>&1; fi
}
