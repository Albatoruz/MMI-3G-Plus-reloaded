# Wired CarPlay bench build

For a parked test with a stock menu, see [temporary SD CarPlay](TEMPORARY-CARPLAY.md). The following instructions cover the separate App Connect build.

This is an experimental receiver for MMI 3G Plus. It has been cross-compiled for SH4 and tested with synthetic media on Linux. No iPhone, MMI or vehicle test has been done. Use a bench or parked test only. Driving status is not forwarded to the iPhone. Verify camera priority and return to Audi before any further use.

## Architecture

The optional receiver lives in the separate bmw-cic-mmi checkout under `cpl/mmi`. Its QNX process owns iPhone USB selection, usbmux, lockdown pairing, the carkit service, NCM, lwIP, iAP2 and AirPlay. It excludes CIC firmware patches, controller recovery, wireless code and DSP integration. No BMW installer is involved. The Audi program uses its own video player, sound helpers and App connect menu. The two programs communicate through pipes. Build and keep them separate.

The receiver requests 800×480 H.264 at 30 fps. Audi's current player requires Baseline/CAVLC. A stream using another profile may fail to display. The audio path converts LPCM to 16 kHz mono on Audi's navigation prompt output. It does not provide stereo, echo cancellation or mixing of overlapping streams. Microphone capture uses aa-mic when configured and requested by the phone. Siri, calls and audio routing need hardware tests. Existing App connect text still refers to Android Auto.

## Build from the common parent directory

Use a configured QNX 6.3 SH4 SDK with QNX_HOST, QNX_TARGET and the SH4 tools on PATH. The Linux ISO used here supplies GCC 3.3.1, older than the project's 3.3.5. Use clean build directories. The receiver needs the populated BMW submodules. JE should name Jitterentropy 3.7.0 with the qnx632-openssh timer patch applied. JT should name the directory containing qnx-jitter-timer.h. See [Building](BUILDING.md).

```sh
export CC=sh-unknown-nto-qnx6.3.0-gcc
export MB="$PWD/bmw-cic-mmi/aa/third_party/mbedtls"
export PATCH="$PWD/bmw-cic-mmi/aa/patches/mbedtls-3.6.7-x509-utc-offset.patch"
HU_ONLY=1 OUT=/tmp/audi-build sh MMI-3G-Plus-reloaded/android-auto/native/build_qnx.sh
sh bmw-cic-mmi/cpl/mmi/build.sh /tmp/mmi-receiver
```

## One-session test

The binaries require an existing compatible App connect setup. They are not an install card. Leave Audi's boot files intact. Stop the running projection launcher and its aa-hu normally before testing. Do not run two USB owners. With the new executables in a private test directory, use the following from the MMI's usual App connect RAM working directory. Set TEST to the absolute test directory. Set MFI to a private directory containing your authorized certificate.p7b and identity.pk8. Set STATE to a private writable directory with a lockdown subdirectory. Keep all credentials, pairing records and logs off shared cards and out of Git.

```sh
D=/mnt/mediadisk/mmi3gplus/aa
P=/mnt/efs-persist/mmi3gplus
R=/fs/tmpfs/aa
cd "$R" || exit 1
"$TEST/aa-hu" --screen --live /fs/aa/LIVE.mp4 --lead 4 \
  --chip "$D/aa-chip" "$D/blank25.mp4" --sound "$D/aa-sound" 44100 100 \
  --mic "$D/aa-mic" --pages "$D/pages.bin" --settings "$P/aa.conf" --capture "$R" \
  --carplay "$TEST/mmi-wired" "$MFI" "$STATE"
```

Connect an unlocked iPhone to the MMI data port and accept the trust and CarPlay prompts. Check for the first picture, knob, select, back, sound and microphone. Test menu hide and return, camera priority, disconnect and a fresh launch. Quit through the existing command port or SIGTERM to aa-hu. Check that the player stops and Audi's menu returns. A reboot restores the usual launcher if no persistent changes were made.

## Optional launcher selection

With the updated aa-start.sh and aa-hu, Android Auto remains the default. Selection happens once per launcher start. The wired mode requires all of the following relative to the launcher's D and P directories.

- Executable `$D/../carplay/mmi-wired` supplied separately
- Private identity files in `$P/MFI`
- Private writable `$P/carplay` and `$P/carplay/lockdown`
- Marker file `$P/aa-carplay`

Remove the marker and restart the launcher to return to Android Auto. Missing prerequisites select the regular Android Auto path. There is no automatic phone switching. The standard card does not distribute or manage the external receiver, identity, marker or pairing state. Remove separately staged files separately when retiring the test.

## USB-free checks on Linux

Run from the common parent of both checkouts. Use GCC with AddressSanitizer and UndefinedBehaviorSanitizer, Python 3.11 or newer with cryptography 40 or newer, OpenSSL, Bash, GNU timeout and IPv6 loopback. The BMW submodules supply mbed TLS and Monocypher. The suite does not use a connected phone or your identity files.

```sh
sh MMI-3G-Plus-reloaded/android-auto/tester/test/wired_carplay.sh /tmp/mmi-receiver
```

The optional argument names the directory produced by the receiver build above. Omit it for host tests only. Set CPL_DIR to an absolute path to the BMW cpl directory if the checkouts have different names. The receiver build also runs the BMW SH4 interpreter on the actual assembly objects before linking. Its RFC 8439 checks cover ChaCha20, Poly1305, alignment and the SH4 calling convention.

### What the tests exercise

- The Audi launcher, projection pipes, partial input, oversized records, button commands, audio and microphone conversion, and the live player's H.264 parameter-set parser.
- The USB configuration parser shared with the QNX driver, including truncated descriptors, a missing NCM function, alternate interface selection and bulk endpoints.
- The receiver's lockdown XML exchange, first pairing, unlock and trust prompts, denial, invalidated pairing records, and TLS on the lockdown and carkit connections.
- iAP2 link negotiation, identification, test signing callbacks, rejection, subscriptions and the wired session's IPv6 address and port.
- A returning simulated AirPlay controller. The simulator verifies the receiver's signature, completes pair verification, negotiates encrypted RTSP, checks the display and event socket, starts the screen stream, and compares decrypted Annex B output. The synthetic video payload tests framing only.
- Ten reconnect cycles using a fresh receiver process for each session, matching the launcher's restart model. Five disconnects interrupt iAP2 startup and five interrupt active video. The simulator checks shutdown and resource release before reconnecting.

### Limits

The simulator in `bmw-cic-mmi/cpl/mmi/tests` uses temporary keys, a test signing callback and a pre-paired AirPlay controller. It does not validate an Apple identity or exercise initial AirPlay pair-setup. Local sockets replace the USB controller, usbmux transport and NCM network. Actual USB mode switching, QNX driver behavior, in-car decoding, sound, microphone, camera and physical reconnects still need hardware tests. The test executable is Linux-only and is never packaged with the QNX receiver.
