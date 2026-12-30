#!/bin/ksh
# Menu backup only. Stay on the inserted card and never source files from the car.
umask 077
case "$1" in /*) ;; *) exit 1 ;; esac
cd "$1" || exit 1
[ -f menu-backup.tag ] && [ -f run.sh ] || exit 1
[ -f /etc/pci-3g_9411.cfg ] || { echo "STOPPED: 9411 marker absent" > status.txt; exit 1; }
mkdir mmi-backup || { echo "STOPPED: backup already exists or card not writable" > status.txt; exit 1; }
echo "INCOMPLETE: copying menu files" > status.txt || exit 1
cd mmi-backup || exit 1
fail() { echo "INCOMPLETE: $*" > ../status.txt; exit 1; }
checksum() {
    line=$(cksum < "$1") || return 1
    set -- $line
    [ -n "$1" ] && [ -n "$2" ] || return 1
    echo "$1 $2"
}
copy_file() {
    source_file=$1
    dest=$2
    if [ ! -f "$source_file" ]; then
        [ "$3" = optional ] || fail "missing $source_file"
        echo "absent $source_file" >> inventory.txt || fail "inventory"
        return
    fi
    [ "$3" = optional ] || [ -s "$source_file" ] || fail "empty $source_file"
    before=$(checksum "$source_file") || fail "read $source_file"
    cat "$source_file" > "$dest" || fail "write $dest"
    after=$(checksum "$dest") || fail "read back $dest"
    [ "$before" = "$after" ] || fail "checksum $dest"
    echo "$before $dest" >> checksums.txt || fail "manifest"
    echo "$dest $source_file" >> inventory.txt || fail "inventory"
}
copy_file /lsd/lsd.sh lsd.sh required
copy_file /lsd/lsd_production.sh lsd_production.sh optional
copy_file /lsd/lsd.sh.mmi3gplus-factory lsd.sh.mmi3gplus-factory optional
copy_file /dev/shmem/sw_trainname.txt sw_trainname.txt optional
copy_file /etc/pci-3g_9411.cfg pci-3g_9411.cfg required
copy_file /lsd/lsd.jxe lsd.jxe required
for icon in 28215 28216 28217; do
    copy_file "/lsd/images/HMIMediaD4/$icon.png" "$icon.png" optional
done
for item in mmi3gplus.jar bundles.properties bin/aa-start.sh appconnect/icon-1.png appconnect/icon-2.png appconnect/icon-3.png; do
    copy_file "/mnt/efs-system/mmi3gplus/$item" "${item##*/}" optional
done
copy_file /mnt/efs-persist/mmi3gplus/aa.conf aa.conf optional
if grep APPCONNECT-WRAPPER lsd.sh >/dev/null; then
    echo "Current lsd.sh is an App connect wrapper. Keep the separate factory copy." >> inventory.txt || fail "inventory"
    [ -s lsd.sh.mmi3gplus-factory ] || fail "App connect present but factory copy missing"
fi
checksum checksums.txt > complete.txt || fail "completion marker"
echo "RESULT: VERIFIED MENU BACKUP" > ../status.txt || exit 1
