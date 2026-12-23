# reads only: is this the same software as on the PC, and does the video chip hold the expected values?
date; cd /fs/tmpfs/vchip-test || exit 1; chmod 755 vchiptest
for f in sbin/io-media-nvidia etc/NvDspCodecs.elf; do cksum /mnt/efs-system/$f; done
pidin ar | grep -e "aa-hu --"
./vchiptest check
