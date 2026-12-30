#!/bin/ksh
# MMI-wired-v4. Start a separate shell before J9. Audi continues immediately.
/bin/ksh -c '
    trap "" 1
    umask 077
    PATH=$PATH:/bin:/usr/bin:/proc/boot
    export PATH
    R=/fs/tmpfs/mmi-cp-watch-v4
    D=/mnt/mediadisk/mmi-carplay-wired
    n=0
    until mount | grep " /fs/tmpfs " >/dev/null; do
        n=$((n+1))
        [ "$n" -lt 150 ] || exit 0
        sleep 2
    done
    mkdir "$R" && cd "$R" || exit 0
    echo waiting-media > phase
    n=0
    until [ -f "$D/owner" ] && [ -s "$D/installed.sh" ]; do
        n=$((n+1))
        [ "$n" -lt 150 ] || { echo media-timeout > phase; exit 0; }
        sleep 2
    done
    echo checking-launcher > phase
    [ ! -L "$D" ] && [ ! -L "$D/installed.sh" ] || exit 0
    cp "$D/installed.sh" start.sh || exit 0
    set -- $(cksum < start.sh)
    [ "$1 $2" = "@START@" ] || exit 0
    echo starting-launcher > phase
    exec /bin/ksh ./start.sh
' </dev/null >/dev/null 2>&1 &
