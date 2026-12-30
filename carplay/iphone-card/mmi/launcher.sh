#!/bin/ksh
# Becomes copie_scr.sh (encoded): the MMI runs it when the card is inserted, with the card's folder as $1.
SDPATH="$1"
[ -n "$SDPATH" ] && [ -f "${SDPATH}/run.sh" ] || exit 0
mount -u "$SDPATH" >/dev/null 2>&1
cd "$SDPATH" || exit 0
exec /bin/ksh "${SDPATH}/run.sh" "$SDPATH"
