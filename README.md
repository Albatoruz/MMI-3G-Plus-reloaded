# MMI 3G+ reloaded (Beta)

> **Looking for CarPlay?** See [Wired CarPlay](#wired-carplay) or jump to [Build the CarPlay SD card](#build-the-carplay-sd-card). The Android Auto installation instructions and compatibility reports below apply to Android Auto.

> **Beta: a lot of work is still to do.** Expect bugs.

> **Tested mainly with one software version: `HN+R_EU_AU_K0942_4`, in one Audi A8 D4.** A second A8 with `HN+R_EU_AU_K0900` (same menu software) runs the v0.3 Beta over USB: short test, parked. A tester's A4 B8.5 with `HN+_EU_AU3G_K0942_3` runs v0.4 over USB.
> Other versions are not blocked, because we want to know whether it works there too, but it **might not work**. Install it only if you are **100 % sure that you can rescue your MMI yourself**, and make the rescue card first.

> **You need your own Android Auto head unit certificate** (`hu.crt` and `hu.key`). **None is included**, and we cannot give you one or help you find one.
> Without it Android Auto cannot connect, and the install card stops before it changes anything.

Android Auto on the Audi MMI 3G+ (HN+R), running on the MMI itself: no extra box. **Wireless** through the car's own Bluetooth and Wi-Fi (works, tested in 1 car), or with the phone on the AMI port.
Work in progress, tested mainly on **one** car: Audi A8 D4, software `HN+R_EU_AU_K0942_4`. Not affiliated with Audi or Google.

Phones it was tested with: a Xiaomi and a Poco.

Samsung: a Galaxy Z Flip6 worked. A Galaxy S25 Ultra was glitchy with v0.3; with v0.4 a tester's S25 Ultra shows a clean picture over USB.

> **If you bought this software, you have been scammed. It is non-commercial and free for everyone.**

## What works
In the main test car. "Short" = seen working, but not yet proven over many drives.

| | |
|---|---|
| **Wireless Android Auto** | **works, tested in 1 car**: through the car's own Bluetooth and Wi-Fi, no extra box. Starts by itself after the MMI starts; music, Waze voice, assistant and reversing camera worked. One car, two phones so far |
| Android Auto over the USB cable | full screen, sharp and smooth, decoded by the MMI's own video chip |
| Waze and Maps voice | through the car's speakers; the music is turned down and comes back |
| Assistant | with the car's own microphone, also wirelessly. Worked with two phones in two cars, not with a third phone |
| Day and night | from the car's light signal |
| Controls | the knob, BACK, the buttons around the knob, NAV / MEDIA / TEL, the touchpad (A8) and the knob's joystick (A4/A5/A6): see [Buttons](#buttons). Short |
| Steering wheel voice button | a short press starts the phone's assistant, held about a second it starts Audi's own voice control (while a phone is connected). Short |
| Driving or parked | Android Auto gets its driving restrictions above the speed where Audi locks its own video pictures, from the car's own speed signal (no GPS needed). Short |
| Turn arrows in the instrument cluster | arrow, street and distance from Google Maps or Waze, through Audi's own cluster; Audi's own route guidance has priority. Short, roundabouts not tried yet |
| Audi's volume, climate and seat windows | appear over Android Auto. Short |
| Reversing camera | always goes first, Android Auto comes back by itself |
| "App connect" | in Audi's main menu with a Setup page; under Media > Source as "Android Auto" |
| Music, calls, track info | stay on the MMI's own Bluetooth, as before |

## Buttons
While Android Auto is on the screen. The same layout as the [mmi3g-endgame](https://github.com/rtammekivi/mmi3g-endgame#buttons) project for
the MMI 3G, so the keys feel the same across both Audi projects.

| Button | Press | Hold |
|---|---|---|
| **Knob** | turn = scroll / move, press = select | |
| **BACK** | Android Auto's back | 1 s: close Android Auto (back to Audi's menu) |
| **Upper left** (next to the knob) | Android Auto's app menu | |
| **Upper right** | the phone's assistant | |
| **Lower left, lower right** | nothing yet (free) | |
| **NAV** | the phone's navigation app | 0.8 s: Audi's navigation |
| **MEDIA** | the phone's media app | 0.8 s: Audi's media screen |
| **TEL** | Android Auto's phone app | 0.8 s: Audi's phone |
| **Steering wheel voice button** | the phone's assistant | about 1 s, then let go: Audi's own voice control |
| **Touchpad** (A8) | swipe = arrow steps, the lit arrows = one step (held: repeats), double tap in the middle = select | |
| **Joystick** (the knob pushed sideways, A4/A5/A6) | arrows (held: repeats) | |
| RADIO, CAR, SETUP, INFO and Audi's other keys | Audi's, Android Auto goes to the background | |
| Volume, mute, next / previous, the wheel's roller | Audi's, as always (the music plays over Bluetooth) | |

NAV, MEDIA and TEL are Audi's as always when Android Auto is not in front. Android Auto has no key for its split-screen home view.

## Tested cars
| Car | Software | Result |
|---|---|---|
| Audi A8 D4 (main test car) | `HN+R_EU_AU_K0942_4` | everything in the table above; wireless since v0.4. Google Earth switched off |
| Audi A4 B8.5 (a tester) | `HN+_EU_AU3G_K0942_3` | **v0.4 over USB works**, with a Galaxy S25 Ultra. Wireless not yet: the car's own Wi-Fi was not running (see "Good to know") |
| Audi A8 D4 (second car) | `HN+R_EU_AU_K0900` (same menu software) | **works**: v0.3 Beta installed with the install card (started over SSH). App connect, picture, assistant, reversing camera and replugging the phone worked; noticeable lag spikes with Google Earth on. USB only, wireless not tried there |

## Good to know
- **Wireless is off until you switch it on:** App connect > Setup > "Wireless Android Auto", then restart the MMI. **Do not save the car's Wi-Fi on your phone**: if the phone already knows it, Android Auto does not start wirelessly. Forget it in the phone's Wi-Fi settings; the car hands it over by itself
- **Wireless does not connect?** Check the car's own Wi-Fi first: **TEL > Settings > WLAN** must be switched on and set to **visible**. If there is no WLAN entry under TEL, check whether your MMI has the WLAN hardware (in the green menu, "wlan running" stays off without it). Without that hardware, wireless Android Auto is not possible natively on your car; USB still works.
- After a **cold start**, wireless Android Auto connects about **3 min 50 s** after power-on, once the MMI has finished its own busy start-up;
  after a wake from sleep within seconds. Why, and how to switch the waiting off: [docs/WIRELESS-START.md](docs/WIRELESS-START.md)
- **Google Earth:** the second car, with Google Earth on, had noticeable lag spikes; Google Earth used about a tenth of the processor there. The main test car has it switched off
- **Galaxy S25 Ultra:** its picture was glitchy with v0.3, because its full pictures (key frames) were too big. Since v0.4 the program makes room by itself, and a tester's S25 Ultra works over USB. If your picture is glitchy, look for `is too big` in the log and please report your phone
- **Not proven yet:** staying installed over many nights parked (one night: fine), and long drives with the v0.5.5 programs (short drives: fine)
- **Cluster arrows off:** a file `aa-no-cluster` beside `aa.conf`. More settings without a new install (touchpad, swipe sensitivity, picture lead): [docs/TESTERS.md](docs/TESTERS.md#settings-without-a-new-install)
- **Buttons and the screen:** most of the time between a button and the screen is the phone's (it draws the new picture and sends it) and the
  video chip's (it keeps a few pictures in hand). A file `aa-lead` (1-12, the program's default 4) makes the chip keep fewer: quicker, but it may stutter

## What does not work yet
- **Touchpad, held up / down in Waze's free view:** the map moves a little and stops (left and right keep moving; swipes up and down work)
- **The cluster's distance bar** close to a turn is not shown yet. The cluster's street line shows Audi's own street name: in our tests
  Google Maps and Waze sent only the next street, not the one the car is on. We are still looking at other ways
- **The touchpad cannot drag a map smoothly** (Waze's free view moves in steps); swipes are arrow steps for now
- No Android Auto system sounds
- **Dropouts over USB:** the connection sometimes breaks while driving. Sometimes Android Auto comes back by itself, sometimes the phone has to be plugged in again
- **Waze voice:** sometimes it sounded low quality or came late; v0.5.6 has a fix, still to be confirmed over more drives
- **Some cars react more slowly to the buttons** than our test car: v0.5.6 logs every step of a key, so a log from such a car shows where the time goes ([TESTERS.md](docs/TESTERS.md#the-detailed-button-log))
- See [Wired CarPlay](#wired-carplay) for the combined SD menu and in-car results. The [standalone test card](docs/TEMPORARY-CARPLAY.md) is a separate build.
- **Not tried yet:** inserting the install card from the SD card in a car (on the second car the same card was started over SSH), other software versions, other models

## The plan
1. Wireless on more phones and over many drives; a faster start after switching on
2. Fewer dropouts: go on after a short USB error instead of starting again
3. The distance bar and the street name in the cluster
4. The sound through Android Auto instead of Bluetooth (music info and the media keys as Audi has them); smooth map dragging with the touchpad
5. Map in the instrument cluster (arrows work since v0.5)
6. Collect results from other software versions and cars
7. Fix wired CarPlay controls and audio, investigate unexpected exits and verify microphone and camera handoff

## Wired CarPlay

**Experimental, for parked tests only.** The combined SD card offers two
ways to run wired CarPlay through an AMI-to-USB adapter. **Launch CarPlay
from SD** runs the existing RAM-only prototype without changing Audi startup.
**Install CarPlay** adds a persistent launcher and stores the app on the media
disk. Installation changes the MMI startup script. Neither mode replaces the
DSP or supports wireless CarPlay.

The following in-car observations are from the temporary version. The
installer has only been exercised on a simulated head unit with copies of
the saved firmware files. Boot behavior, the shortcut, camera priority and
removal still need confirmation on hardware.

### Current in-car results

- **Video works.** The 800×480 picture and icon size looked good with `mm=170x101`.
- **Waze works over wired CarPlay.** The CarPlay interface generally feels laggy,
  including when using Waze.
- **The MMI buttons and knob do not control CarPlay.** Audi may still respond to them.
- **CarPlay audio does not play through the car speakers.** The audio helper started,
  but the tester heard no sound.
- **One session stopped unexpectedly.** The cause remains unknown.

### What it needs for everyday use

The SD prototype stages the programs and menu pages in RAM. The installed
version reads them from disk, with a small copy of the input listener in RAM.
Both still use CPU and RAM for software video decoding. The effect on lag is
unmeasured. Fixing controls and audio, profiling playback and investigating
unexpected exits remain open.

### Install and remove wired CarPlay

**Before installing**, test the SD launch first. Make a separate FAT32
recovery card by extracting **`out/carplay-recovery.zip`** from the same
build to its root. Alternatively copy the contents of `carplay-recovery/`
from the main card. Keep it out of the MMI until you need to uninstall.
The recovery card automatically attempts removal on insertion. It requires a
working SD script runner and cannot repair arbitrary firmware damage. Keep a
full backup and a separate recovery plan. Do not interrupt power during writes.

1. This installer accepts the inspected 9411 startup and menu file pair only.
   It verifies `lsd.sh` and `lsd.jxe` by checksum. It refuses an existing App
   Connect installation, an unknown startup file or an occupied destination.
   The Android Auto installer remains separate. These installs cannot coexist.
2. On the main SD card, set `display.conf` and supply your own authorized
   identity in `MFI/`. **Installation copies the certificate and private key
   onto the MMI media disk.** Remove the app before transferring the vehicle.
3. With the car parked, choose **Install CarPlay**, then **Confirm installation**.
   Cancel is selected first. Wait for the result and for Audi to return.
   Check `status.txt` on the main card for the result. Keep the matching card
   and its new `carplay-backup/lsd.sh` private.
4. After success, remove the SD card and restart the MMI. Wait at least a
   minute for the stock menu and disk. **Hold BACK for 2–6 seconds, then
   release** to start projection. Connect the unlocked iPhone to AMI USB.
   The shortcut uses the physical MMI button. There is no new Java menu item.
   Disconnect the phone or try MENU to end the session.
5. To uninstall, exit CarPlay, reinsert the same main card and choose
   **Remove CarPlay → Confirm removal**. Alternatively use the matching
   recovery card. Check `status.txt` and restart the MMI after successful removal.
   If a check fails, keep the backup and read the reported reason before retrying.

The installer verifies copies in a staging directory and backs up the stock
startup file on the card and beside the original. It publishes the app under
`/mnt/mediadisk/mmi-carplay-wired` before replacing `lsd.sh` with the original
contents plus a background job. Audi starts first. The job waits 45 seconds,
checks the launcher and listens for BACK. Session state and diagnostics remain
in RAM. Reinstall to change the installed display setting. Removal restores
Audi startup first and preserves unrecognized disk files.

### Run a session

1. Park and wait for the MMI to finish starting. Stop any other projection session.
   Use a prepared test card with your own authorized CarPlay identity in `MFI/`.
   Keep the card private. The package excludes the certificate and private key.
2. Insert the card and choose **Launch CarPlay from SD**. **Install Android Auto** runs the
   original permanent installer. **Extract FS0** saves a flash image to the card.
   Neither is required for CarPlay. **Close** returns to Audi.
3. Connect an unlocked iPhone through the AMI adapter with a USB data cable.
   Accept the trust and CarPlay prompts if requested. Avoid pressing buttons
   that could confirm unseen prompts in the underlying Audi menu.
4. Try MENU to exit or disconnect the iPhone. The session ends automatically after ten minutes.
   Leave the card inserted until Audi returns. Check the stock menu and reversing
   camera before driving.

The launcher verifies the temporary programs and copies them into
`/fs/tmpfs/mmi-cp-test`. The working identity and pairing files live there during
the session. Normal exit removes this directory. The SD card retains `carplay.log`
and `status.txt`. The iPhone may remember the trust decision.

### Display size and icon scaling

The current test card uses **170 × 101 mm (17 × 10.1 cm)**. Set one line in
`display.conf` at the root of the SD card and relaunch CarPlay to apply it.

```ini
mm=170x101
```

**That is about 7.79 inches diagonally.** The receiver sends the two millimetre
values directly to the iPhone. The diagonal is only a reference when using
`mm=`. There is no second setting to update. For a different panel, measure
the visible screen without the bezel. The iPhone uses the advertised dimensions
to lay out icons and text. The video stays at 800×480.

| One line in `display.conf` | How the receiver chooses the size |
|---|---|
| `mm=170x101` | Uses the measured width and height in millimetres. This preserves the measured proportions. |
| `diagonal=7.8` | Estimates width and height from inches assuming square pixels and a 5∶3 aspect ratio. Accepts 5.0–9.9 in tenths. |
| `auto` | Uses the 7-inch fallback of 152 × 91 mm. A missing or invalid file also selects this fallback. |

The viewer checks the primary QNX display with `gf_display_query`. The inspected
FS0 image maps display 0 to NVIDIA head 3 in both `display_single.conf` and
`display_dual.conf`. Both specify 800×480. Neither the query nor these files
gave a reliable physical size. If the query is unavailable, the viewer assumes
800×480. If it reports another resolution, the viewer logs it and exits before
projection. The renderer currently supports only 800×480.

### What changed and what has been tested

- **Connection.** The wired receiver handles USB pairing, NCM networking, iAP2 and AirPlay.
  It passes media to the Audi viewer through pipes.
- **Video.** The Audi viewer uses h264bsd for Baseline CAVLC and the portable C
  implementation of c64avc for Main and High profile CABAC on the MMI CPU.
  It supports progressive 8-bit 4:2:0 H.264 I/P video. B pictures and HEVC are unsupported.
- **In the car.** An iPhone projected wired CarPlay through AMI on one MMI.
  The viewer decoded High profile CABAC video at 800×480 and displayed Waze.
- **On the host.** The simulated phone received 170 × 101 mm with an unchanged
  800×480 view area. Tests covered all three video profiles against FFmpeg,
  disconnects, RAM cleanup, audio sample transfer and microphone input. These
  tests simulate the audio devices. Microphone and camera handoff still need
  in-car verification.

If the starting screen stays up, check `carplay.log` for the display mode,
advertised millimetres, H.264 headers, first video payload, slices and drawn frames.
Headers alone do not confirm a picture. The viewer requests a key frame and
times out after 25 seconds without a picture following the first video packet.
Look for `screen: first picture shown` in `status.txt` to confirm the layer appeared.

### Build the CarPlay SD card

Build the **combined menu** for a 9411 MMI 3G Plus with
[`build-sd.sh`](build-sd.sh). The script initializes the BMW submodule and
its wired dependencies, applies the Audi patch in a temporary directory,
compiles both QNX programs and verifies the resulting ZIP.

#### 1. Get the Audi project and installer

Use Linux with Bash, Git, Python 3.11 or newer, Pillow, DejaVu Sans and a
configured QNX Momentics 6.3 SH4 toolchain with USB support. Use a Git clone
so the script can initialize submodules on the first build.

```sh
git clone https://github.com/d4rpx1/MMI-3G-Plus-reloaded.git
cd MMI-3G-Plus-reloaded
```

Download the original `install-card-v0.5.6-beta.zip` from
[Albatoruz’s v0.5.6-beta release](https://github.com/Albatoruz/MMI-3G-Plus-reloaded/releases/tag/v0.5.6-beta).
Keep it unchanged. The build verifies the installer and reuses its audio helpers.
An unchanged extracted `install-card` directory also works.

#### 2. Build the SD card ZIP

Load your QNX environment so `sh-unknown-nto-qnx6.3.0-gcc` and `ntosh-strip`
are on PATH. If your tools have other names, set `CC` and `STRIP` accordingly.
From the Audi project root, run

```sh
./build-sd.sh "$HOME/Downloads/install-card-v0.5.6-beta.zip"
```

The outputs are **`out/ami-sd-menu.zip`** and **`out/carplay-recovery.zip`**.
A successful build replaces the previous ZIPs. Keep each pair together. Once the pinned submodules are available locally, you can
rebuild offline. The script leaves the patch out of the submodule working tree.

#### 3. Extract and check the card

Extract `ami-sd-menu.zip` directly to the root of an empty FAT32 SD card. Keep the
rescue card separate. Check that `copie_scr.sh`, `run.sh`, `display.conf`
and `bin/` are at the root and `install-card/` is still a subdirectory.
The ZIP uses `mm=170x101`. See [Display size and icon scaling](#display-size-and-icon-scaling)
to adjust it for another panel.

Add your own authorized `MFI/certificate.p7b` and `MFI/identity.pk8` directly
to the private card. Never commit or distribute these files, session logs
or flash images. Safely eject the card.

#### 4. Choose a menu option

If App Connect is installed, disable Android Auto in Setup and restart the
MMI before testing. Insert the card in SD1 while parked. Rotate and press
the knob in the SD menu. See [Run a session](#run-a-session) for the phone steps.

| Menu option | Effect |
|---|---|
| **Close** | Default selection. Return to Audi. |
| **Extract FS0** | Save a private flash image to the card. Optional for CarPlay. |
| **Launch CarPlay from SD** | Run the wired prototype in RAM. Choose this for the first test. |
| **Install CarPlay** / **Remove CarPlay** | Confirm a persistent install or restore Audi startup. |
| **Install Android Auto** | Start the separate permanent Android Auto installer. |

### Acknowledgements

- **[Albatoruz](https://github.com/Albatoruz/MMI-3G-Plus-reloaded)** created the
  original Audi MMI 3G+ Android Auto project. Its QNX display, controls and audio
  work made this Audi adaptation possible.
- **[wdijahah and the CPL-CIC_Plugin contributors](https://github.com/wdijahah/bmw-cic-mmi)**
  developed the BMW CIC CarPlay implementation and c64avc decoder used here.
  Thanks also to **[josemalm32](https://github.com/josemalm32)** for the earlier
  BMW CIC Android Auto work.
- **[rivit98](https://github.com/rivit98/audi-MMI-tools)** documented the SD
  launcher and MMI button interface used as references.

See [the required notices](NOTICE.md) and [third-party credits and licences](THIRD-PARTY.md).

## Android Auto installation warning
**Android Auto thinks the car is parked, so it does not lock anything while you drive. Set everything up before you drive off.**

This changes the software that starts the MMI's menu. A mistake can leave a black screen. Only for people who are 100 % sure they can rescue their MMI.
Install and test **parked**, and check the reversing camera before driving. No warranty.

## Community
Want to talk about the project, ask a quick question or share how it works in your car? Join the Discord: **https://discord.gg/9XNkEPehxb**

Releases, the changelog and bug reports stay here on GitHub. Please report bugs and attach logs as a [GitHub issue](https://github.com/Albatoruz/MMI-3G-Plus-reloaded/issues), so nothing gets lost.

## Contents
| Folder | What |
|---|---|
| [`carplay/native`](carplay/native) | RAM viewer, H.264 decoder integration, display detection, controls and audio |
| [`carplay/tester`](carplay/tester) | SD menu, launcher scripts, packaging and host tests |
| [`carplay/patches`](carplay/patches) | Wired receiver changes applied to the BMW submodule during the build |
| `android-auto/native` | the Android Auto program (C, for the PC and for the MMI's QNX 6.3.2) |
| `android-auto/java` | "App connect" for Audi's menu: our classes and the patcher that adds the hooks |
| `android-auto/tester` | makes install and undo cards for the menu entry from your own MMI update files |
| `android-auto/car` | start script, laptop controls, video chip test |
| `android-auto/pc` | Android Auto test program for the PC (Python) |
| `docs` | [for testers](docs/TESTERS.md), [building](docs/BUILDING.md), hardware, research |

Want to help? Read [CONTRIBUTING.md](CONTRIBUTING.md). Credits: [THIRD-PARTY.md](THIRD-PARTY.md).

What changed when: [CHANGELOG.md](CHANGELOG.md).

**No Audi, QNX or Google files, certificates or keys are in this repository. Please never add any.**

## Licence
**Free for non-commercial use:** [PolyForm Noncommercial 1.0.0](LICENSE.md). You may use, change and share it, but not sell it or use it commercially.
Pass on the [notices](NOTICE.md) with every copy. Parts from others keep their own licences, see [THIRD-PARTY.md](THIRD-PARTY.md).
