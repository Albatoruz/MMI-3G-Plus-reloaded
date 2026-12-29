#!/bin/ksh
# Copied into private RAM by the startup hook. Never write to the media disk.
umask 077
ulimit -c 0 2>/dev/null
D=/mnt/mediadisk/mmi-carplay-wired
R=/fs/tmpfs/mmi-cp-watch-v5
session=/fs/tmpfs/mmi-cp-test
[ "$PWD" = "$R" ] || exit 1
sum() {
    [ -f "$1" ] && [ ! -L "$1" ] || return 1
    set -- $(cksum < "$1")
    [ -n "$2" ] && echo "$1 $2"
}
valid() {
    [ ! -L "$D" ] && [ ! -L "$D/MFI" ] &&
    [ "$(cat "$D/owner")" = MMI-wired-v1 ] &&
    [ "$(sum "$D/cp-view")" = "@VIEW@" ] &&
    [ "$(sum "$D/mmi-wired")" = "@WIRED@" ] &&
    [ "$(sum "$D/aa-mic")" = "@MIC@" ] &&
    [ "$(sum "$D/wait.bin")" = "@PAGES@" ] &&
    [ -s "$D/MFI/certificate.p7b" ] && [ -s "$D/MFI/identity.pk8" ]
}
echo checking-files > phase
# Media metadata can appear before all files are readable during startup.
tries=0
until valid; do
    tries=$((tries+1))
    [ "$tries" -lt 12 ] || { echo validation-failed > phase; exit 1; }
    sleep 5
done
mkdir "$R/lockdown" || exit 1
# Run the input listener from RAM, so it never pins the disk during removal.
cp "$D/cp-view" waiter && chmod 700 waiter && [ "$(sum waiter)" = "@VIEW@" ] || exit 1
unset MMI_DISK_RECEIVER MMI_CP_MIC MMI_BACKUP_SD
export MMI_AMI_VIEW=1 MMI_CP_DISPLAY="$D/display.conf" MMI_CP_TRACE="$R/carplay.log"
failures=0
while [ -f "$D/owner" ]; do
    echo listening > phase
    if ! ./waiter --wait-back; then
        echo input-unavailable > phase
        failures=$((failures+1))
        [ "$failures" -lt 60 ] || exit 1
        sleep 5
        continue
    fi
    failures=0
    echo back-released > phase
    echo triggered > back-seen
    [ ! -d /fs/tmpfs/mmi-cp-install ] && [ ! -d /fs/tmpfs/mmi-fs0 ] && [ ! -f /mnt/efs-system/mmi3gplus/enabled ] || continue
    valid || { echo validation-failed > phase; exit 1; }
    mkdir "$session" || continue
    echo preparing-session > phase
    (
        cd "$session" || exit 1
        trap 'cd /; rm -rf "$session"' 0
        # Keep USB trust for retries during this boot only. Never copy it
        # to the SD card, media disk or diagnostics.
        mkdir state && ln -s "$R/lockdown" state/lockdown || exit 1
        cp "$D/cp-view" cp-view && cp "$D/mmi-wired" mmi-wired &&
            chmod 700 cp-view mmi-wired &&
            [ "$(sum cp-view)" = "@VIEW@" ] &&
            [ "$(sum mmi-wired)" = "@WIRED@" ] || exit 1
        for f in MFI aa-mic wait.bin; do
            ln -s "$D/$f" "$f" || exit 1
        done
        echo "Installed wired session" > "$MMI_CP_TRACE"
        ./cp-view "$D/owner" </dev/null >/dev/null 2>&1
    )
    result=$?
    case "$result" in
        0) echo "Session completed" >> "$MMI_CP_TRACE" ;;
        1) echo "Session failed" >> "$MMI_CP_TRACE" ;;
        *) echo "Session interrupted" >> "$MMI_CP_TRACE" ;;
    esac
done
