#!/bin/ksh
# App connect install card (becomes run.sh). All checks come first, every copy is compared, Audi's start file is swapped last.
SDPATH="${1:-$SDPATH}"
[ -n "$SDPATH" ] && [ "$SDPATH" != "/" ] && [ -d "$SDPATH" ] || exit 1
. "${SDPATH}/common.sh"
# Apple CarPlay on the same card (folder carplay-card = CarPlay's own install card, with your own Apple files in carplay-card/carplay/mfi):
# after Android Auto and App connect, CarPlay's own install runs; it changes only its own folder. Without the folder: nothing happens.
carplay_part() {
    [ -f "${SDPATH}/carplay-card/run.sh" ] || return 0
    echo "== Apple CarPlay's own install (carplay-card)"
    ${MP_SH:-/bin/ksh} "${SDPATH}/carplay-card/run.sh" "${SDPATH}/carplay-card" < /dev/null
    _r=$?; echo "Apple CarPlay install: $([ $_r = 0 ] && echo done || echo "NOT done ($_r), see carplay-card/log.txt")"
    CP_NOTE=" (Apple CarPlay: $([ $_r = 0 ] && echo installed || echo 'NOT installed, see carplay-card/log.txt'))"
}
CP_NOTE=
PAY="${SDPATH}/files"
start_log
echo "==== App connect install card"
refuse() { clean; result failed 1 "NOTHING CHANGED: $*"; }
# After the first change: leave Audi's start in charge.
broken() { clean; echo "switched off: the install stopped" > "${STATE}/disabled"; result stopped 1 "NOT INSTALLED: $*"; }
want_of() { while read -r _c _s _f; do [ "$_f" = "$1" ] && { echo "$_c $_s"; return 0; }; done < "${PAY}/manifest.txt"; return 1; }
dest_of() { case "$1" in program/*) echo "${AA}/${1#program/}" ;; flash/*) echo "${MP_ROOT}/${1#flash/}" ;; images/*) echo "${LSD_DIR}/${1}" ;; wrapper.sh) echo "${LSD_DIR}/lsd.sh" ;; esac; }

# The menu files are put together here from the MMI's own menu software if the card holds only the differences (menu.aap).
src_of() { case "$1" in flash/mmi3gplus.jar|flash/bundles.properties) [ -f "${PAY}/menu.aap" ] && { echo "${TMP_DIR}/${1#flash/}"; return 0; } ;; esac; echo "${PAY}/$1"; }
made() { case "$(src_of "$1")" in "${PAY}/$1") return 1 ;; esac; return 0; }
clean() {
    [ -f "${PAY}/menu.aap" ] || return 0
    rm -f "${TMP_DIR:?}/mmi3gplus.jar" "${TMP_DIR:?}/bundles.properties" "${TMP_DIR:?}/aa-make"
}

# 1. the card
[ -s "${PAY}/manifest.txt" ] || refuse "files/manifest.txt is missing on the card"
N=0
while read -r _c _s _f; do
    [ -n "$(dest_of "$_f")" ] || refuse "unknown file $_f"
    made "$_f" || [ "$(sum_of "${PAY}/$_f")" = "$_c $_s" ] || refuse "$_f is damaged: copy the card again"
    N=$((N + 1))
done < "${PAY}/manifest.txt"
[ "$N" = "@COUNT@" ] || refuse "the file list is not complete"

# 2. the MMI
[ -f "$MU_CFG" ] || refuse "this is not an MMI 3G+ (9411) main unit"
# The version name does not block anything, the menu software itself must be the one the changes were made for: on any other the menu would stay black.
TRAIN="$(cat "$TRAIN_FILE" 2>/dev/null)"
echo "software: ${TRAIN:-unknown}, card made for: @TRAINNAME@"
MENU="$(sum_of "$JXE")"
echo "menu software: ${MENU:-not found}"
[ "$MENU" = "@MENU@" ] || refuse "this MMI has other menu software (${MENU:-not found}). Make a card from your own update files, see TESTERS.md"
KIND="$(start_kind)"
case "$KIND" in
    audi) ;;
    ours) [ "$(sum_of "$FACTORY")" = "$STOCK_CKSUM" ] || refuse "Audi's start file beside ours is missing or changed" ;;
    *) refuse "the menu's start file is not Audi's: another modification is installed" ;;
esac
[ -d "$HDD" ] || refuse "no hard disk"

# your own certificate: in the folder "certificate" of the card, or already on the MMI. PC-made cards have it among their files.
CERT=files
if [ -z "$(want_of program/certs/jvc/hu.crt)" ]; then
    CERT=card
    for _f in hu.crt hu.key; do
        if [ -s "${SDPATH}/certificate/$_f" ]; then grep -e "-----BEGIN" "${SDPATH}/certificate/$_f" >/dev/null 2>&1 || refuse "certificate/$_f is not a PEM file"
        elif [ -s "${AA}/certs/jvc/$_f" ]; then CERT=mmi
        else refuse "certificate/$_f is missing: Android Auto needs your own head unit certificate, see README.txt"; fi
    done
fi
cert_there() {
    [ "$CERT" = files ] && return 0
    for _f in hu.crt hu.key; do
        [ -s "${AA}/certs/jvc/$_f" ] || return 1
        [ ! -s "${SDPATH}/certificate/$_f" ] || [ "$(sum_of "${SDPATH}/certificate/$_f")" = "$(sum_of "${AA}/certs/jvc/$_f")" ] || return 1
    done
}

# 3. the same version is there already?
current() {
    [ "$KIND" = ours ] && [ -f "${MP_ROOT}/enabled" ] || return 1
    while read -r _c _s _f; do [ "$(sum_of "$(dest_of "$_f")")" = "$_c $_s" ] || return 1; done < "${PAY}/manifest.txt"
    cert_there
}
if current; then
    [ -f "${STATE}/disabled" ] || { carplay_part; result already 0 "ALREADY INSTALLED, nothing changed${CP_NOTE}"; }
    if [ -f "${TMP_DIR}/aa.retry" ]; then
        rm -f "${TMP_DIR:?}/aa.retry" "${STATE:?}/fails" "${STATE:?}/short" "${STATE:?}/late" "${STATE:?}/marker" "${STATE:?}/boot.ok" "${STATE:?}/disabled"
        [ -f "${STATE}/disabled" ] && result failed 1 "COULD NOT SWITCH ON"
        carplay_part; result ok 0 "SWITCHED ON AGAIN: restart the MMI${CP_NOTE}"
    fi
    echo 1 > "${TMP_DIR}/aa.retry"
    result off 0 "INSTALLED BUT SWITCHED OFF. To switch it on, take the card out and insert it once more"
fi

if [ -f "${PAY}/menu.aap" ]; then
    echo "putting the menu files together"
    cp "${SDPATH}/bin/aamake" "${TMP_DIR}/aa-make" && chmod 755 "${TMP_DIR}/aa-make" || refuse "bin/aamake is missing on the card"
    "${TMP_DIR}/aa-make" "$JXE" "${PAY}/menu.aap" "$TMP_DIR" || refuse "the menu files could not be put together"
    for _f in flash/mmi3gplus.jar flash/bundles.properties; do
        [ "$(sum_of "$(src_of "$_f")")" = "$(want_of "$_f")" ] || refuse "$_f did not come out right: copy the card again"
    done
fi

# our Media > Source pictures go into Audi's media picture folder: it must be there, and our numbers must not be Audi's own pictures
while read -r _c _s _f; do
    case "$_f" in images/*) ;; *) continue ;; esac
    _d=$(dest_of "$_f"); [ -d "${_d%/*}" ] || refuse "Audi's picture folder for $_f is not there"
    [ ! -f "$(dest_of "$_f")" ] || [ "$(sum_of "$(dest_of "$_f")")" = "$_c $_s" ] || refuse "Audi has its own picture where $_f would go"
done < "${PAY}/manifest.txt"

# 4. room to write
make_writable "$LSD_DIR" "$FLASH_MNT" || refuse "the menu's flash is not writable"
[ -d "$STATE" ] || mkdir "$STATE" 2>/dev/null || { mount -uw "$PERSIST_MNT"; mkdir "$STATE"; }
make_writable "$STATE" "$PERSIST_MNT" || refuse "the state folder is not writable"
writable "$HDD" || { mount -uw "$HDD" 2>&1; HDD_RW=yes; }
writable "$HDD" || refuse "the hard disk is not writable"

# 5. keep Audi's file, on the MMI and on this card, before anything else
mkdir "${SDPATH}/audi-backup" 2>/dev/null
if [ "$KIND" = audi ]; then safe_copy "${LSD_DIR}/lsd.sh" "$FACTORY" "$STOCK_CKSUM" || refuse "could not keep Audi's start file"; fi
safe_copy "$FACTORY" "${SDPATH}/audi-backup/lsd.sh" "$STOCK_CKSUM" || refuse "could not copy Audi's start file to the card"
if [ -d "${SDPATH}/rescue-card" ]; then       # this MMI's own rescue card, see README.txt there
    mkdir "${SDPATH}/rescue-card/audi-backup" 2>/dev/null
    safe_copy "$FACTORY" "${SDPATH}/rescue-card/audi-backup/lsd.sh" "$STOCK_CKSUM" || echo "note: the rescue-card folder got no copy of Audi's start file"
fi

# 6. our files; a restart in between = Audi's own start
echo "switched off: install running" > "${STATE}/disabled" || refuse "could not write the state"
rm -f "${MP_ROOT:?}/enabled" 2>/dev/null
for _d in "$MP_ROOT" "${MP_ROOT}/bin" "${MP_ROOT}/appconnect" "${HDD}/mmi3gplus" "$AA" "${AA}/certs" "${AA}/certs/jvc"; do
    [ -d "$_d" ] || mkdir "$_d" || broken "folder $_d"
done
while read -r _c _s _f; do
    [ "$_f" = wrapper.sh ] && continue
    safe_copy "$(src_of "$_f")" "$(dest_of "$_f")" "$_c $_s" || broken "copy of $_f"
done < "${PAY}/manifest.txt"
if [ "$CERT" != files ]; then
    for _f in hu.crt hu.key; do
        [ -s "${SDPATH}/certificate/$_f" ] || continue
        safe_copy "${SDPATH}/certificate/$_f" "${AA}/certs/jvc/$_f" "$(sum_of "${SDPATH}/certificate/$_f")" || broken "copy of $_f"
    done
fi
clean
disk_ro

# 7. last: the start file
safe_copy "${PAY}/wrapper.sh" "${LSD_DIR}/lsd.sh" "$(want_of wrapper.sh)" || { safe_copy "$FACTORY" "${LSD_DIR}/lsd.sh" "$STOCK_CKSUM"; broken "start file"; }
echo 1 > "${MP_ROOT}/enabled"
[ -f "${MP_ROOT}/enabled" ] || broken "switching on"
rm -f "${STATE:?}/fails" "${STATE:?}/short" "${STATE:?}/late" "${STATE:?}/marker" "${STATE:?}/boot.ok" "${STATE:?}/disabled" "${TMP_DIR:?}/aa.retry"
[ -f "${STATE}/disabled" ] && result stopped 1 "NOT INSTALLED: switching on"
carplay_part; result ok 0 "INSTALLED: restart the MMI${CP_NOTE}"
