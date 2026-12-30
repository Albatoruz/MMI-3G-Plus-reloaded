# MMI 3G Plus SD menu

For 9411 units. Tested with simulated devices on Linux and built for QNX SH4.
No vehicle, phone or permanent installation test was performed with this package.
Use only when parked with stable power. Keep the rescue card separate.

Extract mmi-sd-menu.zip directly to an empty FAT32 SD card with at least
256 MiB free. Leave install-card inside its folder. Do not copy its contents
to the card root. Wait for the MMI to boot fully, then insert in SD1.
Rotate the dial and press to select. Audi can also respond to knob inputs.
BACK exits. The menu closes 60 seconds after startup if no action has started.
Reinsert the card for a new session. Check status.txt for startup errors.
The menu refuses to start while App Connect is enabled to avoid competing
for the display or USB. Test temporary CarPlay before installing Android Auto.

* Close is selected by default.
* Extract FS0 returns to the Audi display before starting a low-priority
  copy. Leave the SD inserted with stable power. Allow several minutes.
  Progress goes to fs0-backup/progress.txt every MiB. There is no on-screen
  completion signal. Wait for full MMI shutdown before removing the card.
  Check status.txt on the PC. The copier computes POSIX cksum during a
  single flash read and checks the saved image against it. The root gets
  fs0.img after
  matching checksums and the expected 134217728-byte size. Keep fs0-backup/
  with it. An existing image or backup directory blocks a repeat. Verify on
  Linux with sh verify_fs0.sh /path/to/card. Keep both private. A live read
  can span changes and excludes the HDD and separate EEPROM.
* Launch CarPlay opens a submenu. Wireless connection test runs the WLAN
  probe. The stock Bluetooth stack does not expose an iAP2 channel.
  Launch wired CarPlay runs the installed viewer and receiver if verified,
  otherwise it uses the temporary build. Supply your
  own authorized MFI/certificate.p7b and MFI/identity.pk8. Connect an unlocked
  iPhone. MENU exits. The test ends after 150 seconds without a first frame
  or ten minutes total. No sound or microphone. Camera priority is unverified.
* Select Launch CarPlay, then Install CarPlay and Confirm installation.
  This saves cp-view, mmi-wired, mmi-wlan and wlan-probe under
  /mnt/mediadisk/mmi-carplay. The disk is made writable only if necessary.
  The viewer uses software decoding. Startup, DSP and Bluetooth files stay
  untouched. Credentials stay on SD and session state stays in RAM.
  Leave power on and keep the card inserted. Audi returns during the copy.
  Check status.txt before reinserting the card. Use this same card to
  launch after reboot or select Remove CarPlay and Confirm removal.
  Remove this build before changing card versions or enabling App Connect.
  A conflicting folder or damaged installation is left alone. There is
  no automatic startup. Installing mmi-wlan does not enable wireless CarPlay.
* Install Android Auto asks for confirmation with Cancel selected. Turning to
  Confirm installation and pressing the dial runs the unmodified installer.
  It permanently changes the MMI startup files and can leave the display
  black. Only proceed with a working recovery plan. Read install-card/README.txt.
  Place your own hu.crt and hu.key in install-card/certificate/. Follow the
  installer screen and check install-card/log.txt for RESULT: INSTALLED.
  The original installer handles compatibility checks and restart instructions.

Credentials are excluded. Never share a populated card or extracted flash.

## Rebuild

Use the original install-card-v0.5.6-beta.zip from
https://github.com/Albatoruz/MMI-3G-Plus-reloaded/releases/tag/v0.5.6-beta
and the receiver built as described in WIRED-CARPLAY.md. From android-auto/tester
with the SH4 toolchain, Pillow and DejaVu Sans installed, run

    sh ../native/build_temporary.sh /tmp/mmi-combined
    python3 -B make_sd_menu.py /tmp/mmi-combined/cp-view /path/to/mmi-wired /path/to/install-card-v0.5.6-beta.zip /path/to/new-card --probe /path/to/wlan-probe --wireless /path/to/mmi-wlan
