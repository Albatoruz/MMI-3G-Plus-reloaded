#!/bin/ksh
# CarPlay rescue card @VERSION@ (becomes run.sh): switches CarPlay off, then removes our files one by one. Works without Audi's menu and without a picture.
# App connect, Android Auto and Audi's files are not touched.
SDPATH="${1:-$SDPATH}"
[ -n "$SDPATH" ] && [ "$SDPATH" != "/" ] && [ -d "$SDPATH" ] || exit 1
. "${SDPATH}/common.sh"
. "${SDPATH}/disk.sh"
start_log
echo "==== CarPlay rescue card @VERSION@"; date
if [ ! -d "$CPD" ] && [ ! -d "$STATE_CP" ] && [ ! -d "$TRUST" ]; then result undone 0 "NOTHING TO DO: CarPlay is not installed"; fi
[ -d "$STATE_CP" ] || mkdir "$STATE_CP" 2>/dev/null
echo "switched off by the rescue card" > "${STATE_CP}/cp-disabled"
# its programs are in use: only switched off now, away after the restart
running && result restart 0 "SWITCHED OFF. CarPlay is still running: restart the MMI, then insert the card once more to remove it"
diary_copies
LEFT=no
if [ -d "$CPD" ]; then
    writable "$HDD" || { mount -uw "$HDD" 2>&1; HDD_RW=yes; }
    writable "$HDD" || result failed 1 "SWITCHED OFF ONLY: the hard disk is not writable"
    for _f in @FILES@ identity/certificate.p7b identity/identity.pk8; do rm -f "${CPD:?}/${_f:?}" "${CPD:?}/${_f:?}.cp-new"; done
    rmdir "${CPD:?}/lib" "${CPD:?}/identity" "${CPD:?}" 2>/dev/null
    [ -d "$CPD" ] && LEFT=yes
    rmdir "${HDD:?}/mmi3gplus" 2>/dev/null
fi
rm -f "${TRUST:?}/trust.xml"; rmdir "${TRUST:?}" 2>/dev/null
for _d in last-run older-run; do for _f in "${STATE_CP:?}/$_d"/*; do [ -f "$_f" ] && rm -f "$_f"; done; rmdir "${STATE_CP:?}/$_d" 2>/dev/null; done
rm -f "${STATE_CP:?}/diary.log" "${STATE_CP:?}/diary.log.1" "${STATE_CP:?}/last.log"
if [ "$LEFT" = no ]; then rm -f "${STATE_CP:?}/cp-disabled"; rmdir "${STATE_CP:?}" 2>/dev/null; result undone 0 "UNDONE: CarPlay is removed"; fi
result undone 0 "UNDONE: CarPlay is removed (a folder with other files was left, it stays switched off)"
