#!/bin/ksh
# One-shot card, no install. Copy to a private RAM directory, never remount flash.
umask 077
SD=$1
case "$SD" in /*) ;; *) exit 1 ;; esac
RAM=/fs/tmpfs
R=$RAM/mmi-cp-test
status() { echo "$*" > "$SD/status.txt" 2>/dev/null || :; }
fail() { status "STOPPED: $*"; exit 1; }
[ -f "$SD/bin/cp-view" ] || exit 1
[ -f /etc/pci-3g_9411.cfg ] || fail "requires MMI 3G Plus 9411"
mount | grep ' /fs/tmpfs ' >/dev/null || fail "RAM filesystem unavailable"
if [ -f /mnt/efs-system/mmi3gplus/enabled ]; then
    [ -f "$SD/ami-wired.tag" ] && [ -f /mnt/efs-persist/mmi3gplus/aa-disabled ] ||
        fail "App connect already installed. Switch Android Auto off in Setup and restart MMI."
    running=$(pidin -F "%n" 2>/dev/null) || fail "cannot check USB ownership"
    [ -n "$running" ] || fail "missing process list"
    if echo "$running" | grep -e 'aa-hu' -e 'mmi-wired' >/dev/null; then
        fail "USB projection already running"
    fi
fi
[ -s "$SD/MFI/certificate.p7b" ] && [ -s "$SD/MFI/identity.pk8" ] || fail "missing MFI files"
mkdir "$R" || fail "another session or stale RAM directory"
trap 'rm -rf "$R"' 0
trap 'exit 1' 1 2 15
cd "$R" || fail "cannot enter RAM"
mkdir MFI state state/lockdown || fail "RAM setup"
sum_file() {
    set -- $(cksum < "$1")
    [ -n "$2" ] && echo "$1 $2"
}
stage() {
    cp "$SD/$1" "$2" || fail "copy $1"
    got=$(sum_file "$2") || fail "checksum $1"
    [ "$got" = "$3" ] || fail "bad copy of $1"
}
if [ "$MMI_DISK_RECEIVER" = 1 ]; then
    D=/mnt/mediadisk/mmi-carplay
    [ "$(sum_file "$D/cp-view")" = "@VIEW@" ] &&
    [ "$(sum_file "$D/mmi-wired")" = "@WIRED@" ] || fail "installed receiver checksum"
else
    stage bin/cp-view cp-view "@VIEW@"
    stage bin/mmi-wired mmi-wired "@WIRED@"
    chmod 700 cp-view mmi-wired || fail "RAM executables"
fi
if [ -n "@SOUND@" ] && [ -n "@MIC@" ]; then
    stage install-card/files/program/aa-sound aa-sound "@SOUND@"
    stage install-card/files/program/aa-mic aa-mic "@MIC@"
    chmod 700 aa-sound aa-mic || fail "audio helpers"
fi
stage session.sh session.sh "@SESSION@"
if [ -n "@WAIT@" ]; then
    stage fs0-pages.bin wait.bin "@WAIT@"
fi
for f in certificate.p7b identity.pk8; do
    stage "MFI/$f" "MFI/$f" "$(sum_file "$SD/MFI/$f")"
done
status "Ready in RAM. Connect an unlocked iPhone. MENU ends the test."
exec /bin/ksh ./session.sh "$SD"
