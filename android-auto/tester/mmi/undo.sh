#!/bin/ksh
# App connect undo card (becomes run.sh): Audi's own start file back, then our files away. Works without Audi's menu.
SDPATH="${1:-$SDPATH}"
[ -n "$SDPATH" ] && [ "$SDPATH" != "/" ] && [ -d "$SDPATH" ] || exit 1
. "${SDPATH}/common.sh"
start_log
echo "==== App connect undo card"
KIND="$(start_kind)"
# our start file knows the number of the start file it replaced: so this card also fits other software versions
if [ "$KIND" = ours ]; then
    _n="$(grep "^STOCK_CKSUM=" "${LSD_DIR}/lsd.sh")"; _n="${_n#*=?}"; _n="${_n%?}"
    case "$_n" in *[!0-9\ ]*) ;; [0-9]*\ [0-9]*) STOCK_CKSUM="$_n" ;; esac
fi
case "$KIND" in
    audi|ours) ;;
    foreign) result failed 1 "NOTHING CHANGED: another modification of the menu is installed, use its own card" ;;
    *) # damaged or unknown: only ours to repair if our copy of Audi's file lies beside it
       [ "$(sum_of "$FACTORY")" = "$STOCK_CKSUM" ] || result failed 1 "NOTHING CHANGED: unknown start file" ;;
esac
if [ "$KIND" = audi ] && [ ! -d "$MP_ROOT" ] && [ ! -d "$AA" ]; then
    result undone 0 "NOTHING TO DO: Audi's own start file is there, App connect is not"
fi
[ -d "$STATE" ] && echo "switched off by the undo card" > "${STATE}/disabled"
make_writable "$LSD_DIR" "$FLASH_MNT" || result failed 1 "SWITCHED OFF ONLY: flash not writable"
if [ "$KIND" != audi ]; then
    OK=no
    for _f in "$FACTORY" "${LSD_DIR}/lsd_production.sh" "${SDPATH}/audi-backup/lsd.sh"; do
        [ "$(sum_of "$_f")" = "$STOCK_CKSUM" ] && safe_copy "$_f" "${LSD_DIR}/lsd.sh" "$STOCK_CKSUM" && { OK=yes; break; }
    done
    [ "$OK" = yes ] || result failed 1 "SWITCHED OFF ONLY: no good copy of Audi's start file on this MMI. Use the rescue-card folder of your own install card, it has one"
fi
echo "Audi's own start file is in place"
# our files one by one, never a whole folder that could hold something else
[ -d "$RUN" ] && touch "${RUN}/stop" 2>/dev/null
LEFT=no
if [ -d "$AA" ]; then
    writable "$HDD" || { mount -uw "$HDD" 2>&1; HDD_RW=yes; }
    for _f in aa-hu aa-chip aa-sound aa-mic aa-bt blank25.mp4 lmshow aakeys pages.bin aa-start.sh certs/jvc/hu.crt certs/jvc/hu.key; do rm -f "${AA:?}/${_f:?}"; done
    rmdir "${AA:?}/certs/jvc" "${AA:?}/certs" "${AA:?}" 2>/dev/null
    [ -d "$AA" ] && LEFT=yes
    rmdir "${HDD:?}/mmi3gplus" 2>/dev/null
fi
for _f in enabled mmi3gplus.jar bundles.properties bin/aa-start.sh appconnect/icon-1.png appconnect/icon-2.png appconnect/icon-3.png; do rm -f "${MP_ROOT:?}/${_f:?}"; done
rmdir "${MP_ROOT:?}/bin" "${MP_ROOT:?}/appconnect" "${MP_ROOT:?}" 2>/dev/null
[ -d "$MP_ROOT" ] && LEFT=yes
rm -f "${LSD_DIR:?}/lsd.sh.mmi3gplus-factory"
for _f in 28215 28216 28217; do rm -f "${LSD_DIR:?}/images/HMIMediaD4/${_f}.png"; done      # our Media > Source icon
for _f in marker boot.ok boot.ok.tmp fails short late disabled start.log j9-boot.log aa.conf aa-disabled aa-own-decoder aa-sound aa-no-mic aa-film20 aa-frame-kb aa-last.log aa-diary.log aa-diary.log.1; do rm -f "${STATE:?}/${_f:?}"; done
rmdir "${STATE:?}" 2>/dev/null
[ "$LEFT" = yes ] && result undone 0 "UNDONE: restart the MMI (a folder with other files was left)"
result undone 0 "UNDONE: restart the MMI"
