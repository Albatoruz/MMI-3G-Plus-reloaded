# MMI 3G+ reloaded (Beta)

> **Beta: a lot of work is still to do.** Expect bugs.

> **Tested mainly with one software version: `HN+R_EU_AU_K0942_4`, in one Audi A8 D4.** A second A8 with `HN+R_EU_AU_K0900` (same menu software) runs the v0.3 Beta over USB: short test, parked. A tester's A4 B8.5 with `HN+_EU_AU3G_K0942_3` runs v0.4 over USB.
> Other versions are not blocked, because we want to know whether it works there too, but it **might not work**. Install it only if you are **100 % sure that you can rescue your MMI yourself**, and make the rescue card first.

> **You need your own Android Auto head unit certificate** (`hu.crt` and `hu.key`). **None is included**, and we cannot give you one or help you find one.
> Without it Android Auto cannot connect, and the install card stops before it changes anything.

Android Auto on the Audi MMI 3G+ (HN+R), running on the MMI itself: no extra box. **Wireless** through the car's own Bluetooth and Wi-Fi (works, tested in 3 cars), or with the phone on the AMI port.
Work in progress, tested mainly on **one** car: Audi A8 D4, software `HN+R_EU_AU_K0942_4`. Not affiliated with Audi or Google.

Phones it was tested with: a Xiaomi and a Poco.

Samsung: a Galaxy Z Flip6 worked. A Galaxy S25 Ultra was glitchy with v0.3; with v0.4 a tester's S25 Ultra shows a clean picture over USB.

> **If you bought this software, you have been scammed. It is non-commercial and free for everyone.**

## What works
In the main test car. "Short" = seen working, but not yet proven over many drives.

| | |
|---|---|
| **Wireless Android Auto** | **works, tested in 3 cars**: through the car's own Bluetooth and Wi-Fi, no extra box. Starts by itself after the MMI starts; music, Waze voice, assistant and reversing camera worked. One car, two phones so far |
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
| Audi A4 B8.5 (a tester) | `HN+_EU_AU3G_K0942_3` | **USB works** (since v0.4), with a Galaxy S25 Ultra. **Wireless works** with the v0.5.7 fix (no Audi handset in the car), after switching the car's Wi-Fi on and pairing the phone again once; the first start after the update did not connect, the next ones did |
| Audi A6 C7 (a tester) | `HN+R_EU_AU_K0942_4` | **wireless works** with the v0.5.7 fix (no Audi handset, no USB port for the phone): 3 cold starts in a row |
| Audi A8 D4 (a tester) | `HN+R_EU_AU_K0942_4` | **USB works**. Wireless not yet: this car has two Audi handsets, which use the Bluetooth service that wireless needs |
| Audi A8 D4 (second car) | `HN+R_EU_AU_K0900` (same menu software) | **works**: v0.3 Beta installed with the install card (started over SSH). App connect, picture, assistant, reversing camera and replugging the phone worked; noticeable lag spikes with Google Earth on. USB only, wireless not tried there |

## Good to know
- **Wireless is off until you switch it on:** App connect > Setup > "Wireless Android Auto", then restart the MMI. **Do not save the car's Wi-Fi on your phone**: if the phone already knows it, Android Auto does not start wirelessly. Forget it in the phone's Wi-Fi settings; the car hands it over by itself
- **Wireless does not connect?** Check the car's own Wi-Fi first: **TEL > Settings > WLAN** must be switched on and set to **visible**. If there is no WLAN entry under TEL, check whether your MMI has the WLAN hardware (in the green menu, "wlan running" stays off without it). Without that hardware, wireless Android Auto is not possible natively on your car; USB still works. **WLAN entry missing although the hardware is there?** A tester (A6 C7, `HN+R_EU_AU3G_K0942_4`) got it by switching on **"NAD activation"** and **"NAD operation mode"** in the green menu, **Settings > TEL_Settings** (NAD is the car's built-in mobile data module; the 3G+ shows its WLAN with it). Not tried in our test car; without a data module the MMI may show messages about it.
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
- **Apple CarPlay is experimental (v0.5.8, not yet tested in a car in this form):** an optional part of the install card, started from App connect's CarPlay tile. It needs your own two Apple identity files (none are included) and runs only on `K0942_4`. No CarPlay sound, Siri or calls yet. Source: the `carplay` branch
- **Not tried yet:** inserting the install card from the SD card in a car (on the second car the same card was started over SSH), other software versions, other models

## The plan
1. Wireless on more phones and over many drives; a faster start after switching on
2. Fewer dropouts: go on after a short USB error instead of starting again
3. The distance bar and the street name in the cluster
4. The sound through Android Auto instead of Bluetooth (music info and the media keys as Audi has them); smooth map dragging with the touchpad
5. Map in the instrument cluster (arrows work since v0.5)
6. Collect results from other software versions and cars
7. **Apple CarPlay**: sound, Siri, calls and a smoother moving map

## Warning
**Android Auto thinks the car is parked, so it does not lock anything while you drive. Set everything up before you drive off.**

This changes the software that starts the MMI's menu. A mistake can leave a black screen. Only for people who are 100 % sure they can rescue their MMI.
Install and test **parked**, and check the reversing camera before driving. No warranty.

## Community
Want to talk about the project, ask a quick question or share how it works in your car? Join the Discord: **https://discord.gg/9XNkEPehxb**

Releases, the changelog and bug reports stay here on GitHub. Please report bugs and attach logs as a [GitHub issue](https://github.com/Albatoruz/MMI-3G-Plus-reloaded/issues), so nothing gets lost.

## Contents
| Folder | What |
|---|---|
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
