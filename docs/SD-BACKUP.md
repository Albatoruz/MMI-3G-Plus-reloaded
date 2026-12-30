# MMI 3G Plus SD backup

For units with /etc/pci-3g_9411.cfg and the project's SD launcher support.
Tested with simulated files on Linux only. No restore function.

From android-auto/tester run
`python3 -B make_backup.py --fs0 /path/to/new-folder` for raw flash.
Omit --fs0 for the separate menu backup. Copy the contents of one folder
(or extract one prepared ZIP) directly to an empty FAT32 SD card.
Allow at least 256 MiB free. Never mix with rescue, installer or CarPlay files.

Park with stable power. Wait for the MMI to boot fully, then insert in SD1.
The launcher starts automatically on compatible units. There is no screen
prompt. Allow several minutes, longer if the card is busy. Time alone cannot
confirm completion. Avoid removing the card during writes. Use the normal
safe eject procedure when available or wait for full MMI shutdown before removal.

On a PC inspect status.txt. Missing status means there is no confirmation
the script ran. Keep the whole backup directory privately outside git.
Run the matching check on the PC copy from the folder with the verifier.

- Raw flash expects MATCHING READS and fs0-backup/fs0.bin.
  Run `sh verify_fs0.sh /path/to/fs0-backup` and save the printed SHA-256.
  The script streams /dev/fs0 to EOF. It compares POSIX cksum and byte count
  of the SD copy against a second device read. Only 134217728 bytes with
  matching checksums are promoted. For a different size inspect card.txt
  and source.txt if present. Keep fs0.partial for review. Never flash it.
  A live read can span changes. It cannot guarantee a consistent snapshot.
  This covers only the exposed device and excludes the HDD and separate EEPROM.
- Menu backup expects VERIFIED MENU BACKUP. Run
  `sh verify_menu_backup.sh /path/to/mmi-backup`. See inventory.txt for
  launcher, menu, saved factory launcher and other selected project files.

An existing backup directory blocks a repeat. Archive it before retrying
on a clean card. Images may contain personal data and device secrets.

## Interactive Extract FS0 card

Use fs0-menu-card.zip on its own empty card. This variant replaces automatic
copying with an on-screen prompt. It requires the 9411 marker, a free display
layer, camera monitoring, knob input and RAM. It refuses an enabled App Connect
install. No phone or MFi files are needed.

With the car parked and fully booted, insert in SD1. Close starts selected.
Turn clockwise to Extract FS0 and press the knob. BACK closes the prompt.
The prompt closes after 60 seconds. Selecting extraction restores Audi
before a paced read. Keep power stable and leave the card inserted for
several minutes. Progress goes to fs0-backup/progress.txt. Wait for full
shutdown before removing the card. The interactive version checks the
saved file against the checksum computed while reading flash once.
Use the same PC verification procedure as above.

To rebuild from android-auto/tester with the QNX SH4 compiler configured,
Pillow and DejaVu Sans installed, run

    sh ../native/build_temporary.sh /tmp/mmi-view
    python3 -B make_fs0_menu.py /tmp/mmi-view/cp-view /tmp/new-fs0-menu-card
