# Standalone temporary wired CarPlay test

For the combined SD menu, CABAC playback and display settings, follow [Build the CarPlay SD card](../README.md#build-the-carplay-sd-card). The steps below describe the older standalone test. Prepare the patched BMW checkout as described in the README first.

**Parked or bench use only.** This 9411 MMI 3G Plus build has been tested on Linux with simulated devices and cross-compiled for QNX SH4. It has not been run on a car or a real iPhone. Camera priority and restoration of the Audi display have not been verified on hardware. Driving state is unavailable.

## Keep the two cards separate

- **Rescue card** — Keep it out of the MMI unless undoing a permanent App Connect install. Inserting it can remove that install. It does not create a backup. It cannot recover arbitrary firmware damage. See [the project recovery notes](TESTERS.md).
- **Temporary test card** — Use a different empty FAT32 SD card. Copy the contents of the temporary-card directory to its root. The root must contain copie_scr.sh, run.sh, session.sh, bin and MFI. No install or undo card is required for this mode.
- Place your own authorized certificate.p7b and identity.pk8 in MFI on the test card. FAT32 provides no confidentiality. Keep the card private. Neither file is included in the generated package.

## Run and exit

1. Park, keep the vehicle stationary and wait for the stock MMI to finish starting. Do not run alongside another projection app. Leave the rescue card out.
2. Insert the temporary card into SD1. There is no new Audi menu item. Connect the unlocked iPhone to the MMI USB data port and accept the prompts if you intend to pair. The display stays on Audi until a frame is decoded. The viewer times out after 150 seconds without a first picture and ends after ten minutes in total.
3. Turn the knob to move, press it to select, or press BACK. The input reader observes the stock controls. **Audi can still respond to these controls behind the projection.** Avoid changing settings or confirming unseen prompts.
4. Press MENU to exit. Card removal, phone disconnect, camera activity detected in the system log and loss of the input reader are also exit conditions. Wait for the Audi display to return before removing the card. If the screen is stuck, remove the test card and restart the MMI using the vehicle's normal procedure. Verify the stock menu and camera before driving.
5. The card's status.txt records staging errors and a short result if still inserted on exit. Exit code 0 alone does not establish that a picture appeared. Look for "screen: first picture shown".

This mode tests 800×480 H.264 software decoding and controls. It has no Java menu integration, sound output or microphone. The phone may route audio to a silent output. USB mode changes and trust on the phone can outlast an app session.

The launcher checks the 9411 marker and RAM mount, refuses an enabled App Connect installation and verifies staged copies. It starts the viewer and receiver under /fs/tmpfs/mmi-cp-test. Pairing files and the working identity copy live there. The launcher removes the directory on normal exit. An interrupted launch can leave temporary files until reboot. The receiver's entropy seed lives in /dev/shmem. No startup files, vehicle coding or internal disk installation are changed by the launcher. No backup is performed.

The design follows the [SD runner](https://github.com/rivit98/audi-MMI-tools/blob/main/sd/run.sh) and the [ch8 input documentation](https://github.com/rivit98/audi-MMI-tools/blob/main/src/common/buttons/README.md) from rivit98. The viewer uses this project's own framebuffer and decoder. It never requests the video chip or the camera input.

## Build and test

From the common parent, with a configured QNX SH4 toolchain and populated BMW submodules, build into fresh directories. The card generator refuses to overwrite an existing directory.

```sh
export CC=sh-unknown-nto-qnx6.3.0-gcc
sh bmw-cic-mmi/cpl/mmi/build.sh /tmp/mmi-receiver
A=MMI-3G-Plus-reloaded/android-auto
sh "$A/native/build_temporary.sh" /tmp/mmi-view
python3 -B "$A/tester/make_temporary.py" /tmp/mmi-view/cp-view /tmp/mmi-receiver/mmi-wired out/temporary-card
```

On Linux with host GCC, Python 3 and FFmpeg with libx264, run the test below. It substitutes a memory framebuffer, camera and button channel and uses dummy files in a temporary directory. It requires no MMI, real credentials or USB device.

```sh
unset COMPILER_PATH
python3 -B MMI-3G-Plus-reloaded/android-auto/tester/test/temporary_test.py
```
