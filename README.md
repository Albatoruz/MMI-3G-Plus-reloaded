# MMI 3G+ reloaded (Beta)

> **Beta: a lot of work is still to do.** Expect bugs.

> **Tested mainly with one software version: `HN+R_EU_AU_K0942_4`, in one Audi A8 D4.** A second A8 with `HN+R_EU_AU_K0900` (same menu software) runs the v0.3 Beta over USB: short test, parked.
> Other versions are not blocked, because we want to know whether it works there too, but it **might not work**. Install it only if you are **100 % sure that you can rescue your MMI yourself**, and make the rescue card first.

> **You need your own Android Auto head unit certificate** (`hu.crt` and `hu.key`). **None is included**, and we cannot give you one or help you find one.
> Without it Android Auto cannot connect, and the install card stops before it changes anything.

Android Auto on the Audi MMI 3G+ (HN+R), running on the MMI itself: no extra box. **Wireless** through the car's own Bluetooth and Wi-Fi (works, tested in 1 car), or with the phone on the AMI port.
Work in progress, tested mainly on **one** car: Audi A8 D4, software `HN+R_EU_AU_K0942_4`. Not affiliated with Audi or Google.

Phones it was tested with: a Xiaomi and a Poco.

Samsung: a Galaxy Z Flip6 worked. **A Galaxy S25 Ultra connected and Android Auto loaded, but the picture was glitchy** (v0.3). The reason is known and v0.4 should fix it, see "What does not work yet".

> **If you bought this software, you have been scammed. It is non-commercial and free for everyone.**

## What works
In that one car. "Short" = seen working, but not yet proven over many drives.

| | |
|---|---|
| **Wireless Android Auto** | **works, tested in 1 car**: through the car's own Bluetooth and Wi-Fi, no extra box. Starts by itself after the MMI starts; music, Waze voice, assistant and reversing camera worked. One car, one phone so far |
| Android Auto over the USB cable | full screen, sharp and smooth, decoded by the MMI's own video chip |
| Waze and Maps voice | through the car's speakers; the music is turned down and comes back |
| Assistant | with the car's own microphone. Short: worked with one phone, not with another |
| Day and night | from the car's light signal |
| Controls | the car's knob and the four buttons around it (back, up, home, down) |
| Audi's volume, climate and seat windows | appear over Android Auto. Short |
| Reversing camera | always goes first, Android Auto comes back by itself |
| "App connect" | in Audi's main menu and under Media > Source, with a Setup page |
| Music, calls, track info | stay on the MMI's own Bluetooth, as before |

## What does not work yet
- **Wireless is new (v0.4)**: it works and is tested in 1 car, with one phone. It is **off** until you switch it on (App connect > Setup, then restart the MMI). **Do not save the car's Wi-Fi on your phone**: if the phone already knows it, Android Auto does not start. Forget it in the phone's Wi-Fi settings; the car hands it over by itself
- **Wireless start takes about 80 seconds** after the MMI is switched on: the car's own programs start first. Short sound cuts are possible, because the phone shares one radio between Bluetooth and the car's 2.4 GHz Wi-Fi
- **Not proven yet:** staying switched on over many nights parked (one night: fine), and the v0.3 fixes for a grey picture and gaps in the Waze voice over long drives (short drives: fine)
- **Dropouts:** the USB connection sometimes breaks while driving. Android Auto comes back by itself after about 12 seconds (seen once)
- **The install card has run once, on the second car**, started over SSH instead of from the SD card; the result was the same as from a card. Inserting the card in a car is still untested
- **Not every phone works:** on a Samsung Galaxy S25 Ultra the picture was glitchy: its full pictures (key frames) are 82 to 103 KB, more than the 80 KB each that v0.3 had room for. **v0.4 makes room by itself** when a picture does not fit (up to 160 KB), and keeps it for the next start; not yet tried with that phone. Other phones can have the same problem: look for `is too big` in the log, and please report which phone you used and what happened
- **Google Earth:** in the main test car it is switched off. With it running (as in most cars) Android Auto is not properly tested yet and may have lag spikes: the second car, with Google Earth on, had noticeable ones, and it used about a tenth of the processor there
- Android Auto always believes the car is parked, also while driving
- No system sounds; the assistant has no button of its own
- **Apple CarPlay does not work yet.** It is planned for the future; no work on it has started
- Other software versions and other cars are untested

## The plan
1. Wireless on more phones and over many drives; a faster start after switching on
2. Fewer dropouts: go on after a short USB error instead of starting again
3. Try the room for bigger pictures with the Galaxy S25 Ultra
4. Tell Android Auto when the car is driving; a steering wheel button for the assistant
5. Collect results from other software versions and cars
6. **Apple CarPlay**, once Android Auto is stable
7. Later: the map in the instrument cluster (only ideas so far)

## Warning
**Android Auto thinks the car is parked, so it does not lock anything while you drive. Set everything up before you drive off.**

This changes the software that starts the MMI's menu. A mistake can leave a black screen. Only for people who are 100 % sure they can rescue their MMI.
Install and test **parked**, and check the reversing camera before driving. No warranty.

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
