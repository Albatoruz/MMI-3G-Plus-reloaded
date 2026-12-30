#!/bin/sh
# Linux PC. Check the directory copied from the card using POSIX cksum.
set -eu
cd "${1:?pass the path to mmi-backup}"
[ -s complete.txt ] && [ -s checksums.txt ] || { echo "Incomplete backup"; exit 1; }
check() {
    actual=$(cksum < "$1")
    [ "$actual" = "$2" ] || { echo "Checksum mismatch for $1"; exit 1; }
}
check checksums.txt "$(cat complete.txt)"
while read -r crc size name; do
    case "$name" in ''|.*|*/*) exit 1 ;; esac
    check "$name" "$crc $size"
    echo "OK $name"
done < checksums.txt
for name in lsd.sh pci-3g_9411.cfg lsd.jxe; do
    [ -s "$name" ] && awk -v n="$name" '$3 == n {found=1} END {exit !found}' checksums.txt >/dev/null || exit 1
done
echo "Verified menu files. This is not a full firmware image."
