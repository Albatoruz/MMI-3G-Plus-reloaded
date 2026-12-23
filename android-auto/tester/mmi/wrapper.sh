#!/bin/ksh
# APPCONNECT-WRAPPER v1
# Installed as /lsd/lsd.sh. Audi's own start file is kept beside it as lsd.sh.mmi3gplus-factory.
# Rule: anything missing, unclear, switched off or failed before = Audi's own start, unchanged. Otherwise a copy of
# Audi's file (in /tmp) that adds our jar and our bundle list.
# Safe start: "marker" is written before, our bundle writes boot.ok once the menu is up. Three starts in a row
# without it switch us off ("disabled") until the install card is used again. A start cut short by switching the MMI off
# within two minutes counts apart: only ten of those in a row switch us off.
# QNX 6.3.2 pdksh, only commands the MMI has. MP_* change the paths for tests on a PC.
LSD_DIR="${MP_LSD_DIR:-/lsd}"
MP_ROOT="${MP_ROOT:-/mnt/efs-system/mmi3gplus}"
STATE="${MP_STATE:-/mnt/efs-persist/mmi3gplus}"
PERSIST_MNT="${MP_PERSIST_MOUNT:-/mnt/efs-persist}"
TMP_DIR="${MP_TMP:-/tmp}"
KSH="${MP_KSH:-/bin/ksh}"
FACTORY="${LSD_DIR}/lsd.sh.mmi3gplus-factory"
STOCK_CKSUM="@STOCK@"
JAR="${MP_ROOT}/mmi3gplus.jar"
BUNDLES="${MP_ROOT}/bundles.properties"
GEN="${TMP_DIR}/mmi3gplus-lsd.sh"
LOG="${STATE}/start.log"

note() { [ -d "$STATE" ] && echo "[start] $*" >> "$LOG" 2>/dev/null; }
sum_of() {
    [ -f "$1" ] || return 1
    set -- $(cksum "$1" 2>/dev/null)
    [ -n "$2" ] && echo "$1 $2"
}
factory_file() {
    for _f in "$FACTORY" "${LSD_DIR}/lsd_production.sh"; do      # Audi keeps the same file twice
        if [ -s "$_f" ] && [ "$(sum_of "$_f")" = "$STOCK_CKSUM" ]; then echo "$_f"; return 0; fi
    done
    return 1
}
run_factory() {
    note "Audi's own start: $*"
    _ff="$(factory_file)"
    [ -n "$_ff" ] && exec "$KSH" "$_ff"
    if [ -s "$FACTORY" ] && grep "de.dreisoft.lsd.LSD" "$FACTORY" >/dev/null 2>&1; then exec "$KSH" "$FACTORY"; fi
    exit 1
}

[ -f "${MP_ROOT}/enabled" ] || run_factory "not switched on"
[ -f "${STATE}/disabled" ] && run_factory "switched off"
[ -s "$JAR" ] || run_factory "jar missing"
[ -s "$BUNDLES" ] || run_factory "bundle list missing"
FACTORY_SRC="$(factory_file)"
[ -n "$FACTORY_SRC" ] || run_factory "Audi's start file is not the known one"

# the safe start needs a writable state folder
probe() { ( echo probe > "${STATE:?}/probe" ) 2>/dev/null && rm -f "${STATE:?}/probe" 2>/dev/null; }
[ -d "$PERSIST_MNT" ] || waitfor "$PERSIST_MNT" 10 >/dev/null 2>&1
[ -d "$STATE" ] || mkdir "$STATE" 2>/dev/null
if ! probe; then
    mount -uw "$PERSIST_MNT" >/dev/null 2>&1
    [ -d "$STATE" ] || mkdir "$STATE" 2>/dev/null
    probe || run_factory "state folder not writable"
fi
echo "[start] App connect wrapper v1" > "$LOG" 2>/dev/null

FAILS=0
if [ -f "${STATE}/marker" ]; then
    if grep "ok" "${STATE}/boot.ok" >/dev/null 2>&1; then
        rm -f "${STATE:?}/fails" "${STATE:?}/short" 2>/dev/null
    elif [ ! -f "${STATE}/late" ]; then
        [ -f "${STATE}/fails" ] && FAILS="$(cat "${STATE}/fails" 2>/dev/null)"
        case "$FAILS" in ''|*[!0-9]*) FAILS=0 ;; esac
        SHORT=0
        [ -f "${STATE}/short" ] && SHORT="$(cat "${STATE}/short" 2>/dev/null)"
        case "$SHORT" in ''|*[!0-9]*) SHORT=0 ;; esac
        SHORT=$((SHORT + 1))
        echo "$SHORT" > "${STATE}/short" 2>/dev/null
        note "the start before was switched off early (in a row: ${SHORT})"
        [ "$SHORT" -ge 10 ] && FAILS=3
    else
        [ -f "${STATE}/fails" ] && FAILS="$(cat "${STATE}/fails" 2>/dev/null)"
        case "$FAILS" in ''|*[!0-9]*) FAILS=0 ;; esac
        FAILS=$((FAILS + 1))
        echo "$FAILS" > "${STATE}/fails" 2>/dev/null
        note "the start before did not report ok (in a row: ${FAILS})"
    fi
fi
if [ "$FAILS" -ge 3 ]; then
    echo "switched off after ${FAILS} failed starts" > "${STATE}/disabled" 2>/dev/null
    rm -f "${STATE:?}/marker" "${STATE:?}/fails" "${STATE:?}/short" "${STATE:?}/late" 2>/dev/null
    run_factory "3 failed starts in a row"
fi

sed -e "s|^BOOTCLASSPATH=-Xbootclasspath\$|BOOTCLASSPATH=-Xbootclasspath:${JAR}|" -e "s|^MODULAR=no\$|MODULAR=yes|" "$FACTORY_SRC" > "$GEN" 2>/dev/null || run_factory "could not write the start file"
GEN_OK=yes
grep "^BOOTCLASSPATH=-Xbootclasspath:${JAR}\$" "$GEN" >/dev/null 2>&1 || GEN_OK=no
grep "^MODULAR=yes\$" "$GEN" >/dev/null 2>&1 || GEN_OK=no
grep "^MODULAR=no\$" "$GEN" >/dev/null 2>&1 && GEN_OK=no
grep "de.dreisoft.lsd.LSD &" "$GEN" >/dev/null 2>&1 || GEN_OK=no
[ "$GEN_OK" = "yes" ] || run_factory "could not build the start file"

if [ "$FAILS" -ge 1 ]; then       # after a failed start keep the menu's own messages
    if sed -e "s|de.dreisoft.lsd.LSD &\$|de.dreisoft.lsd.LSD >${STATE}/j9-boot.log 2>\&1 \&|" "$GEN" > "${GEN}.diag" 2>/dev/null \
       && grep "j9-boot.log" "${GEN}.diag" >/dev/null 2>&1; then
        mv "${GEN}.diag" "$GEN" 2>/dev/null
    fi
fi

rm -f "${STATE:?}/boot.ok" "${STATE:?}/late" 2>/dev/null
[ -f "${STATE}/boot.ok" ] && run_factory "could not clear boot.ok"
echo "starting" > "${STATE}/marker" 2>/dev/null
[ -f "${STATE}/marker" ] || run_factory "could not write the marker"
VMOPTIONS="-Dlsd.bundles=${BUNDLES} -Dmmi3gplus.alivefile=${STATE}/boot.ok"
export VMOPTIONS
note "start with App connect (failed before: ${FAILS})"
# No "ok" after two minutes: this start really failed
( sleep "${MP_LATE:-120}"; [ -f "${STATE}/boot.ok" ] || echo late > "${STATE}/late" ) > /dev/null 2>&1 &
# Android Auto waits in the background for the hard disk
[ -s "${MP_ROOT}/bin/aa-start.sh" ] && "$KSH" "${MP_ROOT}/bin/aa-start.sh" > /dev/null 2>&1 &
exec "$KSH" "$GEN"
