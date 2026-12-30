#!/bin/ksh
# SD menu. Disk changes require explicit confirmation.
original_mask=$(umask)
umask 077
SD=$1
case "$SD" in /*) ;; *) exit 1 ;; esac
RAM=/fs/tmpfs
R=$RAM/mmi-fs0
status() { echo "$*" > "$SD/status.txt" 2>/dev/null || :; }
fail() { status "STOPPED: $*"; exit 1; }
[ -f "$SD/bin/cp-view" ] || exit 1
[ -f /etc/pci-3g_9411.cfg ] || fail "requires MMI 3G Plus 9411"
mount | grep ' /fs/tmpfs ' >/dev/null || fail "RAM filesystem unavailable"
# Snapshot before opening the menu. A failed launch leaves evidence only
# in RAM. Never copy a process list, firmware, identity or raw session log.
boot_snapshot() (
    D=/mnt/mediadisk/mmi-carplay-wired
    W=$RAM/mmi-cp-watch-v8
    [ -d "$W" ] || W=$RAM/mmi-cp-watch-v7
    [ -d "$W" ] || W=$RAM/mmi-cp-watch-v6
    [ -d "$W" ] || W=$RAM/mmi-cp-watch-v5
    [ -d "$W" ] || W=$RAM/mmi-cp-watch-v4
    [ -d "$W" ] || W=$RAM/mmi-cp-watch-v3
    [ -d "$W" ] || W=$RAM/mmi-cp-watch
    check() {
        label=$1
        shift
        if "$@"; then echo "$label yes"; else echo "$label no"; fi
    }
    matches() {
        [ -f "$1" ] && [ -f "$2" ] &&
        a=$(cksum < "$1") && b=$(cksum < "$2") && [ "$a" = "$b" ]
    }
    check active-startup matches /lsd/lsd.sh /mnt/efs-system/lsd/lsd.sh
    check legacy-hook grep -q '^# MMI-wired-v2' /lsd/lsd.sh
    check previous-hook grep -q '^# MMI-wired-v7' /lsd/lsd.sh
    check current-hook grep -q '^# MMI-wired-v8' /lsd/lsd.sh
    check original-hook grep -q '^# MMI-wired-v1' /lsd/lsd.sh
    check back-seen test -f "$W/back-seen"
    if [ -f "$W/back-state" ]; then
        key_state=$(cat "$W/back-state")
        case "$key_state" in
            waiting|input-ready|pressed|short|double|too-long|interrupted|held|triple|open-failed|read-failed)
                echo "back-state $key_state" ;;
        esac
    fi
    if [ -f "$W/phase" ]; then
        phase=$(cat "$W/phase")
        case "$phase" in
            waiting-media|media-timeout|checking-launcher|starting-launcher|checking-files|validation-failed|listening|input-unavailable|back-released|preparing-session)
                echo "phase $phase" ;;
        esac
    fi
    check media-owner test -f "$D/owner"
    check installed-launcher matches "$D/installed.sh" "$SD/installed.sh"
    check installed-viewer matches "$D/cp-view" "$SD/bin/cp-view"
    check executable test -x "$D/cp-view"
    check input-channel test -r /dev/ipc/ch8
    check watch-directory test -d "$W"
    check copied-launcher matches "$W/start.sh" "$SD/installed.sh"
    check copied-listener matches "$W/waiter" "$SD/bin/cp-view"
    check session-directory test -d "$RAM/mmi-cp-test"
    check install-lock test -d "$RAM/mmi-cp-install"
    check menu-lock test -d "$R"
    check app-connect test -f /mnt/efs-system/mmi3gplus/enabled
    names=$(pidin -F "%n" 2>/dev/null) || names=
    if [ -n "$names" ]; then
        for proc in waiter cp-view mmi-wired; do
            echo "$names" | grep "$proc" >/dev/null && echo "$proc running" || echo "$proc absent"
        done
    else
        echo "process check unavailable"
    fi
    session_events "$W/carplay.log"
)
# Keep the last audio test across later SD insertions without playback.
# Input has already passed through the exact event allowlist.
save_audio_report() {
    [ ! -L "$SD/carplay-audio.txt" ] || return 0
    if grep -e '^SBC ' -e '^PCM ' -e '^Audio ' "$1" >/dev/null; then
        grep -e '^SBC ' -e '^PCM ' -e '^Audio ' "$1" > "$SD/carplay-audio.txt"
    fi
}
session_events() {
    if [ -f "$1" ]; then
        # Keep event ordering and repeats. Only export exact fixed labels.
        while IFS= read -r event; do
            case "$event" in
                "Persistent phone profiles"|"Temporary phone profiles"|"USB phone profile saved"|\
                "Installed wired session"|"Opening display"|"Display open failed"|"Waiting screen shown"|"No input reader"|"First frame decoded"|"Session timeout"|"Input or display exit"|\
                "SBC attach failed"|"SBC player failed"|"SBC output failed"|"SBC input failed"|"SBC play failed"|"SBC stream opened"|\
                "SBC stream past one second"|"SBC buffer ran dry"|"SBC stream stalled"|"SBC stream fallback"|"Audio helper started"|\
                "PCM stream opened"|"PCM stream past one second"|"PCM stream stalled"|"PCM stream fallback"|"PCM media playback requested"|\
                "PCM media player failed"|"PCM staging failed"|"PCM pipe full or short write"|"Audio output unavailable"|"Audio helper launch failed"|\
                "Wheel detected"|"Select detected"|"Key detected"|"Wheel sent"|"Button sent"|"Release sent"|"Maps requested"|"Control send failed"|\
                "Phone requested Audi"|"iAP2 link closed"|"Control pipe closed"|"Receiver pipe closed or invalid"|"Viewer signalled"|"Viewer error"|"Viewer returned"|\
                "Session completed"|"Session failed"|"Session interrupted"|\
                "Exit MENU"|"Exit source key"|"Exit input closed"|"Exit display watchdog"|"Exit BACK before picture"|"Exit camera"|\
                "Connecting 15s"|"Connecting 30s"|"Connecting 60s"|"Connecting 120s"|"Connecting 240s"|\
                "Waiting for USB"|"AMI USB host ready"|"iPhone attached on AMI"|"USB mux and NCM open"|"USB host identity"|"USB mux starting"|"USB lockdown connecting"|\
                "USB device key requested"|"USB preparing new pairing"|"USB trust requested"|"USB unlock required"|"USB trust pending"|"USB trust accepted"|"USB trust declined"|\
                "USB trust reconnect"|"USB pairing save failed"|"USB pair request failed"|"USB pairing timed out"|"USB cached pairing loaded"|"USB cached pairing rejected"|\
                "USB session starting"|"USB session reconnect"|"USB session rejected"|"USB Carkit requested"|"Carkit service open"|"NCM network failed"|"USB session open"|\
                "USB session failed"|"iAP2 client started"|"Wired session ended before first picture") echo "$event" ;;
            esac
        done < "$1"
    fi
}
if [ -f "$SD/ami-wired.tag" ] && [ ! -L "$SD/carplay-startup.txt" ]; then
    boot_snapshot > "$SD/carplay-startup.txt" 2>/dev/null || :
    save_audio_report "$SD/carplay-startup.txt"
fi
if [ -f /mnt/efs-system/mmi3gplus/enabled ]; then
    [ -f "$SD/ami-wired.tag" ] && [ -f /mnt/efs-persist/mmi3gplus/aa-disabled ] ||
        fail "App connect already installed. Switch Android Auto off in Setup and restart MMI."
    running=$(pidin -F "%n" 2>/dev/null) || fail "cannot check USB ownership"
    [ -n "$running" ] || fail "missing process list"
    if echo "$running" | grep -e 'aa-hu' -e 'mmi-wired' >/dev/null; then
        fail "USB projection already running"
    fi
fi
[ ! -d "$RAM/mmi-cp-test" ] || fail "Exit CarPlay before using this card"
mkdir "$R" || fail "another session or stale RAM directory"
clear_filter() {
    [ -f "$R/pf.owned" ] || return 0
    (cd "$R" && /bin/ksh ./wlan_filter.sh close >> wireless.log 2>&1)
}
trap 'clear_filter && rm -rf "$R"' 0
trap 'exit 1' 1 2 15
cd "$R" || fail "cannot enter RAM"
[ -f "$SD/fs0-backup.tag" ] || fail "missing backup marker"
sum_file() {
    set -- $(cksum < "$1")
    [ -n "$2" ] && echo "$1 $2"
}
stage() {
    cp "$SD/$1" "$2" || fail "copy $1"
    got=$(sum_file "$2") || fail "checksum $1"
    [ "$got" = "$3" ] || fail "bad copy of $1"
}
stage bin/cp-view cp-view "@VIEW@"
stage extract.sh extract.sh "@COPY@"
stage fs0-pages.bin fs0-pages.bin "@PAGES@"
chmod 700 cp-view || fail "RAM executable"
if [ -n "@PROBE@" ]; then
    stage wlan_filter.sh wlan_filter.sh "@FILTER@"
    stage bin/wlan-probe wlan-probe "@PROBE@"
    chmod 700 wlan-probe || fail "WLAN probe"
fi
unset MMI_DISK_PROBE MMI_DISK_RECEIVER
if [ -n "@MANAGE@" ] && [ -f "$SD/combined-menu.tag" ]; then
    stage carplay_disk.sh disk.sh "@MANAGE@"
    echo manage > manage.tag || fail "RAM marker"
    if [ -f "$SD/ami-wired.tag" ]; then
        if [ -f /mnt/mediadisk/mmi-carplay-wired/owner ] || [ -f /mnt/efs-system/lsd/lsd.sh.carplay-stock ]; then
            echo installed > installed.tag || fail "RAM marker"
        fi
    elif [ -f /mnt/mediadisk/mmi-carplay/owner ]; then
        echo installed > installed.tag || fail "RAM marker"
        if /bin/ksh ./disk.sh "$SD" check; then
            export MMI_DISK_PROBE=1 MMI_DISK_RECEIVER=1
        fi
    fi
fi
export MMI_BACKUP_SD="$SD"
if [ -f "$SD/combined-menu.tag" ]; then
    echo combined > combined.tag || fail "RAM marker"
    installed_id=/mnt/mediadisk/mmi-carplay-wired/MFI
    if { [ -s "$SD/MFI/certificate.p7b" ] && [ -s "$SD/MFI/identity.pk8" ]; } ||
       { [ -f "$SD/ami-wired.tag" ] && [ -f installed.tag ] &&
         [ -s "$installed_id/certificate.p7b" ] && [ -s "$installed_id/identity.pk8" ]; }; then
        echo ready > identity.tag || fail "RAM marker"
    fi
fi
status "Opening menu. No new backup confirmed."
./cp-view fs0-pages.bin
rc=$?
if ! clear_filter; then
    cp wireless.log "$SD/wireless.log" 2>/dev/null
    fail "Temporary WLAN rule cleanup failed. Restart MMI."
fi
if [ -f wireless.log ] && [ -f "$SD/combined-menu.tag" ]; then
    if [ -s "$SD/wireless.log" ]; then
        cp "$SD/wireless.log" "$SD/wireless-previous.log" || fail "archiving WLAN log"
    fi
    cp wireless.log "$SD/wireless.log" || fail "saving wireless.log"
fi
if [ "$rc" = 22 ]; then
    status "Menu closed. Preparing flash copy."
    sleep 2
    /bin/ksh ./extract.sh "$SD" "$R/cp-view"
    exit $?
fi
[ -f combined.tag ] && [ -f "$SD/combined-menu.tag" ] || exit "$rc"
# Give BACK a chance to work immediately after an upgrade or direct launch.
# The separate report preserves the install/session result in status.txt.
resume_listener() {
    [ -f "$SD/ami-wired.tag" ] && [ "$(sum_file disk.sh)" = "@MANAGE@" ] || return 0
    /bin/ksh ./disk.sh "$SD" listen resume
}
case "$rc" in
    0) if [ -f "$SD/ami-wired.tag" ] && [ -f installed.tag ] && [ -f manage.tag ] &&
          [ "$(sum_file disk.sh)" = "@MANAGE@" ]; then
            /bin/ksh ./disk.sh "$SD" listen
        fi
        exit 0 ;;
    25) [ -f "$SD/ami-wired.tag" ] && [ -f installed.tag ] && [ -f manage.tag ] &&
            [ "$(sum_file disk.sh)" = "@MANAGE@" ] || fail "installed launcher"
        rm -f "$RAM/mmi-cp-manual.log"
        /bin/ksh ./disk.sh "$SD" 25
        result=$?
        if [ -f "$RAM/mmi-cp-manual.log" ] && [ ! -L "$SD/carplay-manual.txt" ]; then
            session_events "$RAM/mmi-cp-manual.log" > "$SD/carplay-manual.txt"
            save_audio_report "$SD/carplay-manual.txt"
            rm -f "$RAM/mmi-cp-manual.log"
        fi
        resume_listener
        exit "$result" ;;
    23|24) [ -f manage.tag ] && [ "$(sum_file disk.sh)" = "@MANAGE@" ] || fail "installer"
        [ "$rc" != 24 ] || [ ! -f "$SD/ami-wired.tag" ] || fail "use recovery card for removal"
        /bin/ksh ./disk.sh "$SD" "$rc"
        result=$?
        if [ -f "$SD/ami-wired.tag" ]; then
            echo result > result.tag
            [ "$result" = 0 ] || echo failed > failed.tag
            ./cp-view fs0-pages.bin
            if [ "$rc" = 23 ] && [ "$result" = 0 ]; then resume_listener; fi
        fi
        exit "$result" ;;
@PROBE_LAUNCH@
    21) [ ! -f "$R/installed.tag" ] || fail "Remove CarPlay before installing Android Auto"
        [ ! -f /mnt/efs-system/mmi3gplus/enabled ] || fail "App connect already installed"
        dir=$SD/install-card; entry=run.sh; expected="@AAENTRY@"
        [ "$(sum_file "$dir/common.sh")" = "@COMMON@" ] || fail "Android Auto common.sh"
        [ "$(sum_file "$dir/files/manifest.txt")" = "@MANIFEST@" ] || fail "Android Auto manifest" ;;
    *) exit "$rc" ;;
esac
[ -n "$expected" ] && [ "$(sum_file "$dir/$entry")" = "$expected" ] || fail "invalid launcher"
cd "$dir" || fail "missing folder"
rm -rf "$R"
trap - 0 1 2 15
unset MMI_BACKUP_SD
umask "$original_mask"
status "Starting $entry in $dir"
exec /bin/ksh "$dir/$entry" "$dir"
