#!/bin/ksh
umask 077
SD=$1
case "$SD" in /*) ;; *) exit 1 ;; esac
[ -f "$SD/fs0-backup.tag" ] || exit 1
status() { echo "$*" > "$SD/bt-status.txt"; }
fail() { status "Stopped: $*"; exit 1; }
[ -f /etc/pci-3g_9411.cfg ] || fail "requires MMI 3G Plus 9411"
mount | grep ' /fs/tmpfs ' >/dev/null || fail "RAM filesystem unavailable"
[ ! -f /mnt/efs-system/mmi3gplus/enabled ] || fail "App connect already installed"
R=/fs/tmpfs/mmi-fs0
mkdir "$R" || fail "another session or stale RAM directory"
trap 'rm -rf "$R"' 0
trap 'exit 1' 1 2 15
cd "$R" || fail "RAM directory"
stage() {
    cp "$SD/bt-test/$1" "$1" || fail "copy $1"
    expected=$2
    set -- $(cksum < "$1")
    [ "$1 $2" = "$expected" ] || fail "card integrity check"
}
stage cp-view "@VIEW@"
stage bss-link "@LINK@"
stage fs0-pages.bin "@PAGES@"
chmod 700 cp-view bss-link || fail "permissions"
export MMI_BACKUP_SD="$SD"
status "Menu open" || exit 1
./cp-view fs0-pages.bin </dev/null >viewer.log 2>&1
rc=$?
if [ -s bluetooth.log ]; then
    if [ -s "$SD/bluetooth.log" ]; then
        cp "$SD/bluetooth.log" "$SD/bluetooth-previous.log" || fail "archive log"
    fi
    cp bluetooth.log "$SD/bluetooth.log" || fail "save log"
    status "Test ended. See bluetooth.log"
elif [ "$rc" = 0 ]; then
    status "Menu closed without a test"
else
    fail "viewer exited $rc"
fi
