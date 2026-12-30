If you bought this software, you have been scammed. It is non-commercial and free for everyone.

Audi MMI 3G Plus HN+R_EU_AU_P0358 only | Experimental wired CarPlay | Parked testing only

Check the firmware version before installing. Use an
unlocked iPhone, an AMI USB adapter and a USB data cable. Supply your own
authorized MFI/certificate.p7b and MFI/identity.pk8. Keep this card private.
The working test display setting is mm=170x101 in display.conf.
Controls and sound need in-car verification. Start at low volume.
Turn/press the knob to navigate/select. NAV requests maps. MENU exits.
Audio may replace the radio during playback and may have gaps.
The session ends after 10 minutes. Disconnect USB to leave projection.

Installation changes Audi startup and stores the identity on the media disk.
The installed version has only been tested in simulation. Keep a backup and
a recovery plan. Prepare another blank FAT32 card with only the CONTENTS of
carplay-recovery/ at its root. Keep that card out of the MMI unless removing
CarPlay. Inserting that separate card automatically attempts removal.

Choose Install CarPlay for a new installation or to replace an older one.
Reinstalling keeps the installed identity and applies this card's display.conf.
If BACK fails, choose Install CarPlay then Start installed CarPlay.
Keep the card inserted until Audi returns. Check carplay-manual.txt.
The card checks BACK after installation and manual sessions. See carplay-listener.txt.
For listener recovery, insert the main card before restarting, select Close and
check carplay-startup.txt. Close also tries to start the installed listener
if missing or stopped after an upgrade. Check status.txt for the result.
Remove the card, wait ten seconds and retry BACK.
Approve Trust once for each iPhone. Profiles stay in the MMI settings
partition across restarts and reinstalls. Use this build's removal card
to erase them before transferring the vehicle. Keep flash backups private.

1. With stable power select Install CarPlay and confirm. Do not remove the
   main SD card or interrupt power. The installer refuses unknown startup
   and menu files. Install Android Auto is separate and cannot coexist.
2. Wait for the result and the Audi display. Read status.txt on the card.
   Retain this card, including carplay-backup/lsd.sh, for removal.
3. After success remove the card and restart. Wait at least one minute.
   Hold BACK for 2 to 6 seconds and release, or tap BACK three times quickly
   after installing this build. Connect the iPhone over USB.
4. To uninstall, exit projection and insert the separate CarPlay recovery
   card. Removal starts automatically. Wait for success and restart.
   The recovery card also requires the MMI SD script runner to work.

Verify Audi menu and camera operation before driving. Never share private
keys, identity files, firmware backups, flash images or session logs.

CarPlay saves three iPhones. Trusting a fourth replaces the oldest pairing.
Reconnecting a saved iPhone does not change the order.

Local build only. Do not redistribute cp-view or this combined ZIP while
the GPLv3 decoder and PolyForm Audi code are linked together.
The resale warning concerns the PolyForm components. See licenses/NOTICE.md,
licenses/THIRD-PARTY.md and licenses/BMW-NOTICE.txt for attribution and scope.
source.zip contains the matching sources and offline rebuild instructions
in README.md. Verify source and binaries with sha256sum -c SHA256SUMS.
