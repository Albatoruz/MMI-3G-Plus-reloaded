#!/bin/ksh
# Install and removal require confirmation or the recovery card. Close only checks RAM.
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
old=$disk/.mmi-carplay-wired-old
stage=$disk/.mmi-carplay-wired-new
tmp=/fs/tmpfs/mmi-cp-install
stock="1355093819 2841"
menu="3713640781 27890368"
@PROFILES@
flash_rw=no
disk_rw=no
created=no
pending=no
report=$SD/status.txt
if [ "$action" = listen ] && [ "$3" = resume ]; then
    report=$SD/carplay-listener.txt
    [ ! -L "$report" ] || exit 1
fi
status() { echo "$*" > "$report"; }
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
# Only complete, verified startup images qualify. The two v1 releases
# appended the hook and the first v2 release prepended it.
recognized() {
    [ "$current" = "$combined" ] && return 0
    case "$current" in
        "518639127 3325"|"2670102738 3325"|"486481324 3791"|"967645003 3791"|"1556987330 3790"|"2002019715 3790"|"796767622 3794"|"1472876344 3794"|"2834318687 3794"|"3939019706 3794"|"144515680 3794") return 0 ;;
    esac
    return 1
}
saved=no
published=no
rollback() {
    if [ "$published" = yes ]; then
        absent "$stage" && mv "$dest" "$stage" || return 1
        created=yes
    fi
    if [ "$saved" = yes ]; then
        absent "$dest" && mv "$old" "$dest" || return 1
    fi
    return 0
}
finish() {
    rc=$?
    trap - 0
    trap '' 1 2 15
    rollback || { status "Check installation before restart. Old files retained on disk."; rc=1; }
    [ "$pending" = no ] || rm -f "$next"
    [ "$created" = no ] || rm -rf "$stage"
    cd /
    rm -rf "$tmp"
    if [ "$flash_rw" = yes ]; then
        mount -u -r "$flash" || { status "Check flash mount, could not restore read-only mode"; rc=1; }
    fi
    if [ "$disk_rw" = yes ]; then
        mount -u -r "$disk" || { status "Check media mount, could not restore read-only mode"; rc=1; }
    fi
    profile_finish || { status "Could not restore settings mount"; rc=1; }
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
# Launch from disk only. Accept the last installed release as well as this
# card's build so a failed shortcut never forces a reinstall.
verify_app() {
    [ ! -f "$flash/mmi3gplus/enabled" ] && known "$dest" || fail "check installed app"
    [ "$(sum "$factory")" = "$stock" ] || fail "check Audi backup"
    cat "$SD/boot-hook.sh" "$factory" > "$tmp/expected" || fail "cannot read startup"
    launcher="@START@"
    viewer="@VIEW@"
    pages="@PAGES@"
    receiver="@WIRED@"
    mic="@MIC@"
    watch=/fs/tmpfs/mmi-cp-watch
    if [ "$current" = "144515680 3794" ]; then
        watch=/fs/tmpfs/mmi-cp-watch-v7
        launcher="1415930158 4888"
        viewer="3300767304 235796"
        pages="4093153836 1411546"
        receiver="1947879916 1118372"
        mic="2286901504 10248"
    elif [ "$current" = "3939019706 3794" ]; then
        watch=/fs/tmpfs/mmi-cp-watch-v6
        launcher="1290737458 2852"
        viewer="3300767304 235796"
        pages="4093153836 1411546"
        receiver="975855086 1117836"
        mic="2286901504 10248"
    elif [ "$current" = "2834318687 3794" ]; then
        watch=/fs/tmpfs/mmi-cp-watch-v5
        launcher="4205686341 2849"
        viewer="965265631 220500"
        pages="4093153836 1411546"
        receiver="975855086 1117836"
        mic="2286901504 10248"
    elif [ "$current" = "1472876344 3794" ]; then
        watch=/fs/tmpfs/mmi-cp-watch-v4
        launcher="1247755397 2854"
        viewer="2638454039 216916"
        pages="4093153836 1411546"
        receiver="3624911785 1117836"
        mic="2286901504 10248"
    elif [ "$current" = "796767622 3794" ]; then
        watch=/fs/tmpfs/mmi-cp-watch-v3
        launcher="3758875660 2643"
        viewer="376245417 215980"
        pages="4093153836 1411546"
        receiver="507272290 1117660"
        mic="2286901504 10248"
    elif [ "$current" = "2002019715 3790" ]; then
        launcher="975939947 2427"
        viewer="1747703804 215636"
        pages="4093153836 1411546"
        receiver="507272290 1117660"
        mic="2286901504 10248"
    elif [ "$current" = "1556987330 3790" ]; then
        launcher="387534870 2427"
        viewer="2057467365 214500"
        pages="1863626986 1390460"
        receiver="507272290 1117660"
        mic="2286901504 10248"
    else
        watch=/fs/tmpfs/mmi-cp-watch-v8
        [ "$(sum "$tmp/expected")" = "$current" ] || fail "card and installed startup differ"
    fi
    [ "$(sum "$dest/installed.sh")" = "$launcher" ] &&
    [ "$(sum "$dest/cp-view")" = "$viewer" ] &&
    [ "$(sum "$dest/mmi-wired")" = "$receiver" ] &&
    [ "$(sum "$dest/wait.bin")" = "$pages" ] &&
    [ "$(sum "$dest/aa-mic")" = "$mic" ] &&
    [ -s "$dest/MFI/certificate.p7b" ] && [ -s "$dest/MFI/identity.pk8" ] ||
        fail "installed files do not match startup"
}
if [ "$action" = listen ] || [ "$action" = 25 ]; then
    status "Checking BACK listener."
else
    status "Checking CarPlay. Keep power on." || exit 1
fi

case "$action" in
25)
    verify_app
    # The installer lock excludes the background shortcut for this session.
    # Stage verified installed programs in RAM before opening USB.
    status "Starting installed CarPlay. Keep the SD card inserted."
    cd "$tmp" || fail "session directory"
    ulimit -c 0 2>/dev/null
    unset MMI_DISK_RECEIVER MMI_CP_MIC MMI_BACKUP_SD
    export MMI_CP_TRACE="$tmp/manual.log"
    if [ "$launcher" = "@START@" ]; then
        profile_session || fail "session state"
    elif [ -d "$watch/lockdown" ] && [ ! -L "$watch" ] && [ ! -L "$watch/lockdown" ]; then
        mkdir state && ln -s "$watch/lockdown" state/lockdown || fail "pairing directory"
    else
        mkdir state && mkdir state/lockdown || fail "pairing directory"
    fi
    copy "$dest/cp-view" "$tmp/cp-view" "$viewer" 700 || fail "stage installed viewer"
    copy "$dest/mmi-wired" "$tmp/mmi-wired" "$receiver" 700 || fail "stage installed receiver"
    for f in MFI aa-mic wait.bin; do
        ln -s "$dest/$f" "$f" || fail "installed files unavailable"
    done
    export MMI_AMI_VIEW=1 MMI_CP_DISPLAY="$dest/display.conf"
    ./cp-view "$dest/owner" </dev/null >/dev/null 2>&1
    result=$?
    cd / || exit 1
    if [ -f "$tmp/manual.log" ]; then
        cp "$tmp/manual.log" /fs/tmpfs/mmi-cp-manual.log
    fi
    [ "$result" = 0 ] || fail "installed viewer exited $result"
    status "Installed CarPlay session ended."
    ;;
listen)
    verify_app
    # A previous release can exit after BACK when its checksums no longer
    # match the newly installed disk files. Its RAM directory survives.
    stale=no
    idle_stale_watch() {
        [ -d "$watch" ] && [ ! -L "$watch" ] &&
            [ -f "$watch/phase" ] && [ ! -L "$watch/phase" ] || return 1
        case "$(cat "$watch/phase")" in
            back-released|validation-failed) ;;
            *) return 1 ;;
        esac
        # A current launcher may still be preparing a session. Only
        # reclaim an obsolete copy, and never kill or replace a process.
        [ "$(sum "$watch/start.sh")" != "$launcher" ] || return 1
        names=$(pidin -F "%n" 2>/dev/null) || return 1
        [ -n "$names" ] && absent /fs/tmpfs/mmi-cp-test || return 1
        if echo "$names" | grep -e waiter -e cp-view -e mmi-wired >/dev/null; then
            return 1
        fi
        return 0
    }
    if ! absent "$watch"; then
        idle_stale_watch || { status "BACK listener left unchanged. See carplay-startup.txt."; exit 0; }
        stale=yes
    fi
    copy "$dest/installed.sh" "$tmp/start.sh" "$launcher" 700 || fail "installed launcher mismatch"
    if [ "$stale" = yes ]; then
        sleep 1
        idle_stale_watch || { status "Listener state changed, left unchanged."; exit 0; }
        # Preserve the old directory for this boot. Do not follow or delete
        # any of its contents, including possible private pairing records.
        prior=$watch.previous
        absent "$prior" && mv "$watch" "$prior" || fail "cannot set aside stale listener"
    fi
    mkdir "$watch" || { status "Listener directory already claimed."; exit 0; }
    mv "$tmp/start.sh" "$watch/start.sh" && cd "$watch" || fail "listener preparation"
    ( trap '' 1; exec /bin/ksh ./start.sh ) </dev/null >/dev/null 2>&1 &
    for delay in 1 2 3; do
        sleep 1
        if [ "$(sum waiter)" = "$viewer" ] && pidin -F "%n" 2>/dev/null | grep waiter >/dev/null; then
            status "BACK listener running. Remove card and hold BACK for three seconds."
            exit 0
        fi
    done
    status "Listener requested but not confirmed. Wait ten seconds and retry BACK."
    ;;
23)
    [ "$(read_sum /lsd/lsd.jxe)" = "$menu" ] ||
        fail "unsupported menu or modified startup"
    [ ! -e "$flash/mmi3gplus/enabled" ] || fail "App Connect already installed"
    mount | grep " $disk " >/dev/null || fail "media disk unavailable"
    absent "$stage" && absent "$old" || fail "interrupted installation, use recovery card"
    absent "$factory" || [ "$(sum "$factory")" = "$stock" ] || fail "unknown factory backup"
    source=$start
    identity=$SD/MFI
    replacing=no
    if [ "$current" != "$stock" ]; then
        source=$factory
        [ "$(sum "$source")" = "$stock" ] || fail "missing verified Audi backup"
    fi
    if ! absent "$dest"; then
        known "$dest" || fail "unknown media disk files"
        replacing=yes
        if [ -s "$dest/MFI/certificate.p7b" ] && [ -s "$dest/MFI/identity.pk8" ]; then
            identity=$dest/MFI
        fi
    fi
    [ ! -L "$identity" ] || fail "unexpected identity directory"
    for f in certificate.p7b identity.pk8; do
        [ -s "$identity/$f" ] && [ ! -L "$identity/$f" ] || fail "missing identity"
    done
    cat "$SD/boot-hook.sh" "$source" > "$tmp/start" || fail "prepare startup"
    combined=$(sum "$tmp/start") || fail "cannot read staged startup"
    [ "$combined" != "$stock" ] || fail "missing startup hook"
    [ "$current" = "$stock" ] || recognized || fail "unknown startup, use original install card"
    # Preserve the unit's own startup privately on this card.
    backup=$SD/carplay-backup
    [ -d "$backup" ] || mkdir "$backup" || fail "backup folder"
    [ ! -L "$backup" ] || fail "unexpected backup folder"
    [ "$(sum "$backup/lsd.sh")" = "$stock" ] ||
        copy "$source" "$backup/lsd.sh" "$stock" 600 || fail "SD startup backup"
    write_disk
    mkdir "$stage/MFI" || fail "identity directory"
    copy "$SD/bin/cp-view" "$stage/cp-view" "@VIEW@" 700 || fail "viewer"
    copy "$SD/bin/mmi-wired" "$stage/mmi-wired" "@WIRED@" 700 || fail "receiver"
    copy "$SD/fs0-pages.bin" "$stage/wait.bin" "@PAGES@" 600 || fail "pages"
    copy "$SD/install-card/files/program/aa-mic" "$stage/aa-mic" "@MIC@" 700 || fail "microphone"
    copy "$SD/installed.sh" "$stage/installed.sh" "@START@" 700 || fail "launcher"
    for f in certificate.p7b identity.pk8; do
        copy "$identity/$f" "$stage/MFI/$f" "$(sum "$identity/$f")" 600 || fail "private identity"
    done
    copy "$SD/display.conf" "$stage/display.conf" "$(sum "$SD/display.conf")" 600 || fail "display settings"
    echo MMI-wired-v1 > "$stage/owner" && known "$stage" || fail "installation marker"
    if [ "$current" != "$combined" ]; then
        copy "$start" "$tmp/before" "$current" 600 || fail "save current startup"
        write_flash
        [ "$(sum "$factory")" = "$stock" ] ||
            copy "$start" "$factory" "$stock" 755 || fail "factory backup"
        copy "$tmp/start" "$next" "$combined" 755 || fail "stage startup"
    fi
    [ "$(sum "$start")" = "$current" ] && absent "$old" || fail "target changed"
    # Both directory renames are on one filesystem. Defer signals until
    # either the new startup is verified or the exit handler rolls back.
    trap '' 1 2 15
    if [ "$replacing" = yes ]; then
        known "$dest" && mv "$dest" "$old" || fail "cannot retain previous app"
        saved=yes
    fi
    absent "$dest" && mv "$stage" "$dest" || fail "cannot publish app"
    created=no
    published=yes
    if [ "$current" != "$combined" ]; then
        mv "$next" "$start" || fail "startup unchanged"
        pending=no
        if [ "$(sum "$start")" != "$combined" ] || [ "$(read_sum /lsd/lsd.sh)" != "$combined" ]; then
            copy "$tmp/before" "$next" "$current" 755 && mv "$next" "$start" &&
                [ "$(sum "$start")" = "$current" ] || fail "check startup before restarting"
            fail "previous startup restored"
        fi
    fi
    published=no
    saved=no
    if [ "$replacing" = yes ]; then
        known "$old" && rm -rf "$old" || fail "installed, previous files retained"
    fi
    status "CarPlay installed. Restart MMI, wait one minute, hold BACK for two seconds."
    ;;
24)
    if [ "$current" != "$stock" ]; then
        source=$factory
        [ "$(sum "$source")" = "$stock" ] || source=$SD/carplay-backup/lsd.sh
        [ "$(sum "$source")" = "$stock" ] || fail "no verified factory startup"
        cat "$SD/boot-hook.sh" "$source" > "$tmp/expected" || fail "cannot verify installed startup"
        combined=$(sum "$tmp/expected") || fail "cannot read expected startup"
        recognized || fail "unknown startup, use original install card"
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
    # Also handle a power loss between the two directory renames.
    for dir in "$dest" "$old" "$stage"; do
        absent "$dir" && continue
        known "$dir" || fail "Audi restored, unrecognized disk files preserved"
        if [ "$disk_rw" = no ]; then
            if (set -C; : > "$disk/.mmi-carplay-write-test") 2>/dev/null; then
                rm -f "$disk/.mmi-carplay-write-test" || fail "media write test"
            else
                mount -uw "$disk" || fail "cannot remount media disk"
                disk_rw=yes
            fi
        fi
        known "$dir" && rm -rf "$dir" || fail "Audi restored, disk cleanup failed"
    done
    profile_mount || fail "Audi restored, settings unavailable. Check saved profiles"
    if ! absent "$profiles"; then
        profile_known && profile_writable "$persist" && profile_known &&
            rm -rf "$profiles" || fail "Audi restored, phone profiles retained"
    fi
    status "CarPlay removed. Audi startup restored. Restart the MMI."
    ;;
*) fail "unknown operation" ;;
esac
