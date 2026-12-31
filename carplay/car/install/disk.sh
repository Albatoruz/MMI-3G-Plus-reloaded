# CarPlay install and rescue card: shared parts, used after common.sh. pdksh, only commands the MMI has.
HDD="${SYS}/mnt/mediadisk"
CPD="${HDD}/mmi3gplus/carplay"
STATE_CP="${SYS}/mnt/efs-persist/mmi3gplus-carplay"
AA_START="${SYS}/mnt/efs-system/mmi3gplus/bin/aa-start.sh"
HDD_RW=no
sum_of() { [ -f "$1" ] || return 1; set -- $(cksum "$1" 2>/dev/null); [ -n "$2" ] && echo "$1 $2"; }
# copy beside the target, compare, then swap in. $3 = expected "cksum size"
safe_copy() {
    if cp "$1" "$2.cp-new" 2>/dev/null && [ "$(sum_of "$2.cp-new")" = "$3" ]; then
        chmod 755 "$2.cp-new" 2>/dev/null; mv "$2.cp-new" "$2" 2>/dev/null && [ "$(sum_of "$2")" = "$3" ] && return 0
    fi
    rm -f "${2:?}.cp-new" 2>/dev/null; return 1
}
writable() { ( echo probe > "${1:?}/cp.probe" ) 2>/dev/null && rm -f "${1:?}/cp.probe" 2>/dev/null; }
disk_ro() { [ "$HDD_RW" = yes ] && mount -u -r "$HDD" 2>&1; HDD_RW=no; }
running() { [ -f "$LOCK" ] || return 1; read -r _o < "$LOCK"; [ -n "$_o" ] && kill -0 "$_o" 2>/dev/null; }
start_log() {
    renice 1 -p $$ >/dev/null 2>&1
    if ( echo >> "${SDPATH}/log.txt" ) 2>/dev/null; then exec >> "${SDPATH}/log.txt" 2>&1; else exec >> "${TMP_DIR}/cp-card-log.txt" 2>&1; fi
}
# CarPlay's own logs onto the card, personal things are hidden in them already. Never the trust, never the Apple files.
diary_copies() {
    mkdir "${SDPATH}/logs" 2>/dev/null
    for _f in diary.log diary.log.1 last.log last-run/stack.txt last-run/stack-before.txt; do [ -f "${STATE_CP}/$_f" ] && cp "${STATE_CP}/$_f" "${SDPATH}/logs/${_f##*/}.txt" 2>/dev/null; done
    return 0
}
result() {          # picture, exit code, message
    disk_ro; diary_copies
    echo "RESULT: $3"; date
    if [ -f "${SDPATH}/bin/cp-show" ] && [ -f "${SDPATH}/lib/$1.aapic" ]; then
        cp "${SDPATH}/bin/cp-show" "${TMP_DIR}/cp-card-show" && chmod 755 "${TMP_DIR}/cp-card-show" && "${TMP_DIR}/cp-card-show" "${SDPATH}/lib/$1.aapic" 12 >/dev/null 2>&1
        rm -f "${TMP_DIR:?}/cp-card-show"
    fi
    exit "$2"
}
