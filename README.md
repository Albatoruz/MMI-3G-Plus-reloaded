# MMI 3G+ reloaded (Beta)

> **Beta: a lot of work is still to do.** Expect bugs.

> **Tested mainly with one software version: `HN+R_EU_AU_K0942_4`, in one Audi A8 D4.** A second A8 with `HN+R_EU_AU_K0900` (same menu software) runs the v0.3 Beta over USB: short test, parked.
> Other versions are not blocked, because we want to know whether it works there too, but it **might not work**. Install it only if you are **100 % sure that you can rescue your MMI yourself**, and make the rescue card first.

> **You need your own Android Auto head unit certificate** (`hu.crt` and `hu.key`). **None is included**, and we cannot give you one or help you find one.
> Without it Android Auto cannot connect, and the install card stops before it changes anything.

Android Auto on the Audi MMI 3G+ (HN+R), running on the MMI itself: no extra box. **Wireless** through the car's own Bluetooth and Wi-Fi (works, tested in 1 car), or with the phone on the AMI port.
Work in progress, tested mainly on **one** car: Audi A8 D4, software `HN+R_EU_AU_K0942_4`. Not affiliated with Audi or Google.

Phones it was tested with: a Xiaomi and a Poco.

Samsung: a Galaxy Z Flip6 worked. **A Galaxy S25 Ultra connected and Android Auto loaded, but the picture was glitchy** (v0.3). The reason is known and v0.4 should fix it, see "Good to know".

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
| Controls | the car's knob and the four buttons around it (back, up, home, down) |
| Audi's volume, climate and seat windows | appear over Android Auto. Short |
| Reversing camera | always goes first, Android Auto comes back by itself |
| "App connect" | in Audi's main menu and under Media > Source, with a Setup page |
| Music, calls, track info | stay on the MMI's own Bluetooth, as before |

## Tested cars
| Car | Software | Result |
|---|---|---|
| Audi A8 D4 (main test car) | `HN+R_EU_AU_K0942_4` | everything in the table above; wireless since v0.4. Google Earth switched off |
| Audi A8 D4 (second car) | `HN+R_EU_AU_K0900` (same menu software) | **works**: v0.3 Beta installed with the install card (started over SSH). App connect, picture, assistant, reversing camera and replugging the phone worked; noticeable lag spikes with Google Earth on. USB only, wireless not tried there |

## Good to know
- **Wireless is off until you switch it on:** App connect > Setup > "Wireless Android Auto", then restart the MMI. **Do not save the car's Wi-Fi on your phone**: if the phone already knows it, Android Auto does not start wirelessly. Forget it in the phone's Wi-Fi settings; the car hands it over by itself
- After a **cold start**, wireless Android Auto connects about **3 min 50 s** after power-on, once the MMI has finished its own busy start-up;
  after a wake from sleep within seconds. Why, and how to switch the waiting off: [docs/WIRELESS-START.md](docs/WIRELESS-START.md)
- **Google Earth:** the second car, with Google Earth on, had noticeable lag spikes; Google Earth used about a tenth of the processor there. The main test car has it switched off
- **Galaxy S25 Ultra:** its picture was glitchy with v0.3, because its full pictures (key frames) were too big. v0.4 makes room by itself when a picture does not fit; not yet tried with that phone. If your picture is glitchy, look for `is too big` in the log and please report your phone
- **Not proven yet:** staying installed over many nights parked (one night: fine), and long drives with the v0.4 programs (short drives: fine)

## What does not work yet
- **Android Auto always believes the car is parked**, also while driving
- **The steering wheel's voice button** still belongs to Audi: start the assistant with the microphone symbol or "Hey Google"
- No Android Auto system sounds
- **Dropouts over USB:** the connection sometimes breaks while driving. Sometimes Android Auto comes back by itself, sometimes the phone has to be plugged in again
- **Waze voice:** sometimes it sounds low quality or comes late. Not looked into yet
- **Apple CarPlay does not work yet.** It is planned for the future; no work on it has started
- **Not tried yet:** inserting the install card from the SD card in a car (on the second car the same card was started over SSH), other software versions, other models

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
