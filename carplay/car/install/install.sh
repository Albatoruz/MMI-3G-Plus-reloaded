#!/bin/ksh
# CarPlay install card @VERSION@ (becomes run.sh). Only our own folder on the hard disk is written, every file is compared.
# No file of Audi's, of Android Auto or of App connect is changed, and nothing is added to the MMI's start.
SDPATH="${1:-$SDPATH}"
[ -n "$SDPATH" ] && [ "$SDPATH" != "/" ] && [ -d "$SDPATH" ] || exit 1
. "${SDPATH}/common.sh"
. "${SDPATH}/disk.sh"
PAY="${SDPATH}/files"; MFI="${SDPATH}/carplay/mfi"
start_log
echo "==== CarPlay install card @VERSION@"; date
refuse() { result failed 1 "NOTHING CHANGED: $*"; }
broken() { : > "${STATE_CP}/cp-disabled"; result failed 1 "NOT INSTALLED, CarPlay stays switched off: $*"; }

# 1. the card
[ -s "${PAY}/manifest.txt" ] || refuse "files/manifest.txt is missing on the card"
N=0
while read -r _c _s _f; do
    case "$_f" in lib/*|cp-*|common.sh|cpdsp.bin|blank25.mp4|VERSION) ;; *) refuse "unknown file $_f" ;; esac
    [ "$(sum_of "${PAY}/$_f")" = "$_c $_s" ] || refuse "$_f is damaged: copy the card again"
    N=$((N + 1))
done < "${PAY}/manifest.txt"
[ "$N" = "@COUNT@" ] || refuse "the file list is not complete"

# 2. the MMI
[ -f "$MU_CFG" ] || refuse "this is not an MMI 3G+ (9411) main unit"
TRAIN="$(cat "$TRAIN_FILE" 2>/dev/null)"; echo "software: ${TRAIN:-unknown}"
case "$TRAIN" in *K0942_4*) ;; *) refuse "made for software K0942_4 only" ;; esac
[ -d "$HDD" ] || refuse "no hard disk"
running && refuse "CarPlay is running: unplug the iPhone, wait until Audi's menu is back, then insert the card again"
ID=
for _f in certificate.p7b identity.pk8; do
    if [ -s "${MFI}/$_f" ]; then ID=card
    elif [ -s "${CPD}/identity/$_f" ]; then ID="${ID:-mmi}"
    else refuse "carplay/mfi/$_f is missing: CarPlay needs your own two Apple files, see README.txt"; fi
done
# does the App connect in this MMI know CarPlay? Without it CarPlay is installed but nobody can open it
OPENER=no
[ -f "$AA_START" ] && grep "cp-start.sh" "$AA_START" > /dev/null 2>&1 && OPENER=yes
echo "App connect that can open CarPlay: $OPENER"

# 3. there already?
id_same() { for _f in certificate.p7b identity.pk8; do [ -s "${CPD}/identity/$_f" ] || return 1; [ ! -s "${MFI}/$_f" ] || [ "$(sum_of "${MFI}/$_f")" = "$(sum_of "${CPD}/identity/$_f")" ] || return 1; done; }
current() {
    [ ! -f "${STATE_CP}/cp-disabled" ] || return 1
    while read -r _c _s _f; do [ "$(sum_of "${CPD}/$_f")" = "$_c $_s" ] || return 1; done < "${PAY}/manifest.txt"
    id_same
}
if current; then [ "$OPENER" = yes ] && result already 0 "ALREADY INSTALLED, nothing changed"; result needsapp 0 "ALREADY INSTALLED, nothing changed. App connect needs its update before CarPlay can be opened"; fi

# 4. switched off while the files are copied: a restart in between leaves nothing half usable
[ -d "$STATE_CP" ] || mkdir "$STATE_CP" 2>/dev/null
writable "$STATE_CP" || refuse "the MMI's storage is not writable"
writable "$HDD" || { mount -uw "$HDD" 2>&1; HDD_RW=yes; }
writable "$HDD" || refuse "the hard disk is not writable"
echo "install running" > "${STATE_CP}/cp-disabled" || refuse "could not write the state"
for _d in "${HDD}/mmi3gplus" "$CPD" "${CPD}/lib" "${CPD}/identity"; do [ -d "$_d" ] || mkdir "$_d" || broken "folder $_d"; done
while read -r _c _s _f; do safe_copy "${PAY}/$_f" "${CPD}/$_f" "$_c $_s" || broken "copy of $_f"; done < "${PAY}/manifest.txt"
for _f in certificate.p7b identity.pk8; do
    [ -s "${MFI}/$_f" ] || continue
    safe_copy "${MFI}/$_f" "${CPD}/identity/$_f" "$(sum_of "${MFI}/$_f")" || broken "copy of your file $_f"
done
chmod 700 "${CPD}/identity" 2>/dev/null
disk_ro
rm -f "${STATE_CP:?}/cp-disabled"; [ -f "${STATE_CP}/cp-disabled" ] && result failed 1 "NOT INSTALLED: switching on"
[ "$OPENER" = yes ] && result ok 0 "INSTALLED: open CarPlay from App connect"
result needsapp 0 "INSTALLED. App connect needs its update before CarPlay can be opened"
