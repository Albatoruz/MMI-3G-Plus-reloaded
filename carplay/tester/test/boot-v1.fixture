
# MMI-wired-v1. Audi's start above runs first. No dependencies on this job.
(
    trap '' 1
    umask 077
    sleep 45
    R=/fs/tmpfs/mmi-cp-watch
    D=/mnt/mediadisk/mmi-carplay-wired
    [ -f "$D/owner" ] && [ ! -L "$D" ] && [ ! -L "$D/installed.sh" ] || exit 0
    mkdir "$R" || exit 0
    cd "$R" && cp "$D/installed.sh" start.sh || exit 0
    set -- $(cksum < start.sh)
    [ "$1 $2" = "@START@" ] || exit 0
    exec /bin/ksh ./start.sh
) </dev/null >/dev/null 2>&1 &
