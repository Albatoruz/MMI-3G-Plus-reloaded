#!/bin/ksh
# Only dispatched after confirmation, or by the separate restore card.
umask 077
SD=$1
action=$2
case "$SD" in /*) ;; *) exit 1 ;; esac
flash=/mnt/efs-system
disk=/mnt/mediadisk
lsd=$flash/lsd
start=$lsd/lsd.sh
factory=$lsd/lsd.sh.carplay-stock
next=$lsd/lsd.sh.carplay-new
dest=$disk/mmi-carplay-wired
stage=$disk/.mmi-carplay-wired-new
tmp=/fs/tmpfs/mmi-cp-install
stock="1355093819 2841"
menu="3713640781 27890368"
flash_rw=no
disk_rw=no
created=no
pending=no
status() { echo "$*" > "$SD/status.txt"; }
fail() { status "CarPlay stopped: $*"; exit 1; }
read_sum() {
    [ -f "$1" ] || return 1
    set -- $(cksum < "$1")
    [ -n "$2" ] && echo "$1 $2"
}
sum() { [ ! -L "$1" ] && read_sum "$1"; }
absent() { [ ! -e "$1" ] && [ ! -L "$1" ]; }
copy() {
    absent "$2" && [ -n "$3" ] && [ "$(sum "$1")" = "$3" ] &&
    cp "$1" "$2" && chmod "$4" "$2" && [ "$(sum "$2")" = "$3" ]
}
# The disk directory belongs solely to this installer. Never remove unknown files.
known() {
    [ -d "$1" ] && [ ! -L "$1" ] && [ ! -L "$1/MFI" ] &&
    [ ! -L "$1/owner" ] && [ "$(cat "$1/owner")" = MMI-wired-v1 ] || return 1
    for p in "$1"/* "$1"/.[!.]* "$1"/..?* "$1"/MFI/* "$1"/MFI/.[!.]* "$1"/MFI/..?*; do
        absent "$p" && continue
        [ ! -L "$p" ] || return 1
        case "${p#"$1"/}" in
            MFI) [ -d "$p" ] || return 1 ;;
            owner|cp-view|mmi-wired|wait.bin|aa-sound|aa-mic|display.conf|installed.sh|MFI/certificate.p7b|MFI/identity.pk8)
                [ -f "$p" ] || return 1 ;;
            *) return 1 ;;
        esac
    done
}
finish() {
    rc=$?
    trap - 0 1 2 15
    [ "$pending" = no ] || rm -f "$next"
    [ "$created" = no ] || rm -rf "$stage"
    rm -rf "$tmp"
    if [ "$flash_rw" = yes ]; then
        mount -u -r "$flash" || { status "Check flash mount, could not restore read-only mode"; rc=1; }
    fi
    if [ "$disk_rw" = yes ]; then
        mount -u -r "$disk" || { status "Check media mount, could not restore read-only mode"; rc=1; }
    fi
    exit "$rc"
}
write_flash() {
    if ! (set -C; : > "$next") 2>/dev/null; then
        mount -uw "$flash" || fail "cannot remount system flash"
        flash_rw=yes
        (set -C; : > "$next") || fail "system flash unavailable"
    fi
    pending=yes
    rm -f "$next" || fail "cannot stage startup"
}
write_disk() {
    if ! mkdir "$stage" 2>/dev/null; then
        mount -uw "$disk" || fail "cannot remount media disk"
        disk_rw=yes
        mkdir "$stage" || fail "media disk unavailable"
    fi
    created=yes
}
[ -f /etc/pci-3g_9411.cfg ] || fail "requires 9411"
[ ! -d /fs/tmpfs/mmi-cp-test ] || fail "exit CarPlay first"
[ ! -L "$flash" ] && [ ! -L "$lsd" ] && [ ! -L "$disk" ] || fail "unexpected storage path"
mount | grep " $flash " >/dev/null || fail "system mount unavailable"
mount | grep " /fs/tmpfs " >/dev/null || fail "RAM unavailable"
mkdir "$tmp" || fail "another installation or interrupted operation"
trap finish 0
trap 'exit 1' 1 2 15
absent "$next" || fail "unexpected startup staging file"
[ "$(sum "$SD/boot-hook.sh")" = "@HOOK@" ] || fail "bad startup hook"
current=$(sum "$start") || fail "unknown startup file"
[ -f /lsd/lsd.sh ] && [ "$(read_sum /lsd/lsd.sh)" = "$current" ] || fail "different active startup"
status "Checking CarPlay. Keep power on." || exit 1

case "$action" in
23)
    [ "$current" = "$stock" ] && [ "$(read_sum /lsd/lsd.jxe)" = "$menu" ] ||
        fail "unsupported menu or modified startup"
    [ ! -e "$flash/mmi3gplus/enabled" ] || fail "App Connect already installed"
    mount | grep " $disk " >/dev/null || fail "media disk unavailable"
    absent "$stage" && absent "$dest" || fail "existing or incomplete installation"
    absent "$factory" || [ "$(sum "$factory")" = "$stock" ] || fail "unknown factory backup"
    for f in certificate.p7b identity.pk8; do
        [ -s "$SD/MFI/$f" ] && [ ! -L "$SD/MFI/$f" ] || fail "missing identity"
    done
    cat "$start" "$SD/boot-hook.sh" > "$tmp/start" || fail "prepare startup"
    combined=$(sum "$tmp/start") || fail "cannot read staged startup"
    [ "$combined" != "$stock" ] || fail "missing startup hook"
    # Preserve the unit's own startup privately on this card.
    backup=$SD/carplay-backup
    [ -d "$backup" ] || mkdir "$backup" || fail "backup folder"
    [ ! -L "$backup" ] || fail "unexpected backup folder"
    [ "$(sum "$backup/lsd.sh")" = "$stock" ] ||
        copy "$start" "$backup/lsd.sh" "$stock" 600 || fail "SD startup backup"
    write_disk
    mkdir "$stage/MFI" || fail "identity directory"
    copy "$SD/bin/cp-view" "$stage/cp-view" "@VIEW@" 700 || fail "viewer"
    copy "$SD/bin/mmi-wired" "$stage/mmi-wired" "@WIRED@" 700 || fail "receiver"
    copy "$SD/fs0-pages.bin" "$stage/wait.bin" "@PAGES@" 600 || fail "pages"
    copy "$SD/install-card/files/program/aa-mic" "$stage/aa-mic" "@MIC@" 700 || fail "microphone"
    copy "$SD/installed.sh" "$stage/installed.sh" "@START@" 700 || fail "launcher"
    for f in MFI/certificate.p7b MFI/identity.pk8 display.conf; do
        copy "$SD/$f" "$stage/$f" "$(sum "$SD/$f")" 600 || fail "private configuration"
    done
    echo MMI-wired-v1 > "$stage/owner" && known "$stage" || fail "installation marker"
    write_flash
    [ "$(sum "$factory")" = "$stock" ] ||
        copy "$start" "$factory" "$stock" 755 || fail "factory backup"
    copy "$tmp/start" "$next" "$combined" 755 || fail "stage startup"
    [ "$(sum "$start")" = "$stock" ] && absent "$dest" || fail "target changed"
    mv "$stage" "$dest" || fail "publish app"
    created=no
    mv "$next" "$start" || fail "startup unchanged, select Remove CarPlay"
    pending=no
    if [ "$(sum "$start")" != "$combined" ] || [ "$(read_sum /lsd/lsd.sh)" != "$combined" ]; then
        copy "$factory" "$next" "$stock" 755 && mv "$next" "$start" &&
            [ "$(sum "$start")" = "$stock" ] || fail "check factory startup before restarting"
        fail "Audi startup restored, select Remove CarPlay to clean up"
    fi
    status "CarPlay installed. Restart MMI, wait one minute, hold BACK for two seconds."
    ;;
24)
    if [ "$current" != "$stock" ]; then
        source=$factory
        [ "$(sum "$source")" = "$stock" ] || source=$SD/carplay-backup/lsd.sh
        [ "$(sum "$source")" = "$stock" ] || fail "no verified factory startup"
        cat "$source" "$SD/boot-hook.sh" > "$tmp/expected" || fail "cannot verify installed startup"
        if [ "$(sum "$tmp/expected")" != "$current" ]; then
            # The first wired installer pinned a different installed.sh.
            # Only accept its exact hook, appended to verified factory startup.
            sed 's/@START@/1972191080 1736/' "$SD/boot-hook.sh" > "$tmp/previous" || fail "previous hook"
            [ "$(sum "$tmp/previous")" = "1752243188 484" ] || fail "unknown startup, use original install card"
            cat "$source" "$tmp/previous" > "$tmp/expected" || fail "previous startup"
            [ "$(sum "$tmp/expected")" = "$current" ] || fail "unknown startup, use original install card"
        fi
        write_flash
        copy "$source" "$next" "$stock" 755 || fail "stage original"
        [ "$(sum "$start")" = "$current" ] && mv "$next" "$start" || fail "restore startup"
        pending=no
        [ "$(sum "$start")" = "$stock" ] || fail "restore verification"
    fi
    if [ "$(sum "$factory")" = "$stock" ]; then
        [ "$flash_rw" = yes ] || write_flash
        rm -f "$factory" || fail "Audi restored, backup retained"
    fi
    mount | grep " $disk " >/dev/null || fail "Audi restored, disk unavailable"
    if ! absent "$dest"; then
        known "$dest" && absent "$stage" || fail "Audi restored, unrecognized disk files preserved"
        write_disk
        known "$dest" && rm -rf "$dest" || fail "Audi restored, disk cleanup failed"
    fi
    status "CarPlay removed. Audi startup restored. Restart the MMI."
    ;;
*) fail "unknown operation" ;;
esac
