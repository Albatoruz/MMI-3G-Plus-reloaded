#!/bin/sh
set -eu
cd "${1:?pass the path to fs0-backup}"
image=fs0.bin
if [ -d fs0-backup ]; then
    cd fs0-backup
fi
if [ ! -f "$image" ]; then image=../fs0.img; fi
actual=$(cksum < "$image")
case "$actual" in *' 134217728') ;; *) echo "Unexpected image size"; exit 1 ;; esac
for record in card.txt source.txt; do
    expected=$(cat "$record")
    [ "$actual" = "$expected" ] || { echo "Mismatch with $record"; exit 1; }
done
echo "Both checksums match the 128 MiB file."
sha256sum "$image"
