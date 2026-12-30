#!/bin/ksh
# Called from the SD menu after the viewer has released the display.
umask 077
SD=$1
action=$2
disk=/mnt/mediadisk
dest=$disk/mmi-carplay
stage=$disk/.mmi-carplay-new
old=$disk/.mmi-carplay-remove
files="cp-view mmi-wired mmi-wlan wlan-probe"
owner=MMI-CarPlay-v1
rw=no
created=no
status() { echo "$*" > "$SD/status.txt"; }
fail() { status "CarPlay stopped: $*"; exit 1; }
sum() {
    [ -f "$1" ] && [ ! -L "$1" ] || return 1
    set -- $(cksum < "$1")
    [ -n "$2" ] && echo "$1 $2"
}
verify() {
    [ ! -L "$1" ] &&
    [ "$(sum "$1/cp-view")" = "@VIEW@" ] &&
    [ "$(sum "$1/mmi-wired")" = "@WIRED@" ] &&
    [ "$(sum "$1/mmi-wlan")" = "@WLAN@" ] &&
    [ "$(sum "$1/wlan-probe")" = "@PROBE@" ]
}
# First public disk build. Permit its removal only, never run it as this build.
previous() {
    [ ! -L "$1" ] && [ ! -L "$1/owner" ] && [ -f "$1/owner" ] &&
    [ "$(cat "$1/owner")" = "$owner" ] &&
    [ "$(sum "$1/cp-view")" = "2873562797 149896" ] &&
    [ "$(sum "$1/mmi-wired")" = "3451166519 1336011" ] &&
    [ "$(sum "$1/mmi-wlan")" = "624480259 1061778" ] &&
    [ "$(sum "$1/wlan-probe")" = "1114827393 20582" ]
}
owned() {
    [ -d "$1" ] && [ ! -L "$1" ] && [ ! -L "$1/owner" ] &&
    [ -f "$1/owner" ] && [ "$(cat "$1/owner")" = "$owner" ] && verify "$1"
}
clean() {
    for name in $files owner; do rm -f "$1/$name" || return 1; done
    rmdir "$1"
}
finish() {
    rc=$?
    trap - 0 1 2 15
    if [ "$created" = yes ]; then clean "$stage" || rc=1; fi
    if [ "$rw" = yes ]; then
        mount -u -r "$disk" || { status "CarPlay: restoring read-only disk failed"; exit 1; }
    fi
    if [ "$rc" = 0 ]; then status "$result"; fi
    exit "$rc"
}
case "$SD" in /*) ;; *) exit 1;; esac
[ -f /etc/pci-3g_9411.cfg ] || fail "unsupported MMI"
[ -f "$SD/combined-menu.tag" ] || fail "wrong card"
[ ! -L "$disk" ] && mount | grep " $disk " >/dev/null || fail "media disk unavailable"
case "$action" in
    check) owned "$dest"; exit $? ;;
    23) verify "$SD/bin" || fail "damaged installer"
        [ ! -e "$dest" ] && [ ! -L "$dest" ] || fail "existing directory" ;;
    24) owned "$dest" || previous "$dest" || fail "unrecognized installation"
        for path in "$dest"/* "$dest"/.[!.]* "$dest"/..?*; do
            [ -e "$path" ] || [ -L "$path" ] || continue
            case "${path##*/}" in cp-view|mmi-wired|mmi-wlan|wlan-probe|owner) ;; *) fail "unexpected file" ;; esac
        done ;;
    *) exit 1 ;;
esac
for path in "$old" "$stage"; do
    [ ! -e "$path" ] && [ ! -L "$path" ] || fail "previous operation incomplete"
done
trap finish 0
trap 'exit 1' 1 2 15
status "Updating CarPlay on media disk. Keep power on." || exit 1
if ! mkdir "$stage" 2>/dev/null; then
    mount -uw "$disk" || fail "media disk not writable"
    rw=yes
    mkdir "$stage" || fail "staging directory"
fi
created=yes
if [ "$action" = 23 ]; then
    for name in $files; do
        cp "$SD/bin/$name" "$stage/$name" && chmod 700 "$stage/$name" || fail "copy $name"
    done
    echo "$owner" > "$stage/owner" && owned "$stage" || fail "copy verification"
    [ ! -e "$dest" ] && [ ! -L "$dest" ] && mv "$stage" "$dest" || fail "publish"
    created=no
    owned "$dest" || fail "disk verification"
    result="CarPlay installed. Reinsert card to launch."
else
    mv "$dest" "$old" || fail "removal"
    clean "$old" || fail "removal incomplete"
    result="CarPlay removed. Factory files unchanged."
fi
exit 0
