#!/bin/ksh
# Read the entire exposed flash device. All output paths are on the SD card.
umask 077
case "$1" in /*) ;; *) exit 1 ;; esac
cd "$1" || exit 1
[ -f fs0-backup.tag ] && [ -f run.sh ] || exit 1
target=fs0.bin
if [ -f combined-menu.tag ]; then
    target=../fs0.img
    [ ! -e fs0.img ] || { echo "STOPPED: fs0.img already exists" > status.txt; exit 1; }
fi
mkdir fs0-backup || { echo "STOPPED: existing backup or card not writable" > status.txt; exit 1; }
cd fs0-backup || exit 1
fail() { echo "INCOMPLETE: $*" > ../status.txt; sync; exit 1; }
[ -f /etc/pci-3g_9411.cfg ] || fail "9411 marker absent"
device=/dev/fs0
[ -r "$device" ] || fail "cannot read fs0"
checksum() {
    line=$(cksum < "$1") || return 1
    set -- $line
    case "$1" in ''|*[!0-9]*) return 1 ;; esac
    case "$2" in ''|*[!0-9]*) return 1 ;; esac
    [ "$2" -gt 0 ] || return 1
    echo "$1 $2"
}
echo "INCOMPLETE: copying fs0" > ../status.txt || exit 1
if [ -n "$2" ]; then
    "$2" --copy-fs0 > source.txt 2> progress.txt || fail "copy code $? (see progress.txt)"
else
    cat "$device" > fs0.partial || fail "device read or card write"
fi
sync || fail "sync"
echo "INCOMPLETE: checking copy" > ../status.txt || exit 1
saved=$(checksum fs0.partial) || fail "reading SD copy"
echo "$saved" > card.txt || fail "card checksum"
if [ -n "$2" ]; then
    live=$(cat source.txt) || fail "source checksum"
else
    live=$(checksum "$device") || fail "second flash read"
    echo "$live" > source.txt || fail "source checksum"
fi
[ "$live" = "$saved" ] || fail "reads differ, flash may have changed"
set -- $saved
[ "$2" = 134217728 ] || fail "unexpected size $2 bytes, retained fs0.partial for review"
[ ! -e "$target" ] || fail "existing image"
mv fs0.partial "$target" || fail "rename"
sync || fail "sync"
echo "RESULT: MATCHING READS, $2 bytes" > ../status.txt || exit 1
sync
