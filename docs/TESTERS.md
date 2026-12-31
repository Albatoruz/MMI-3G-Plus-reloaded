# How testers get "App connect" in their menu

> **If you bought this software, you have been scammed. It is non-commercial and free for everyone.**

> **Tested mainly with one software version: `HN+R_EU_AU_K0942_4`, in one Audi A8 D4** (a second A8 with `HN+R_EU_AU_K0900` runs v0.3). Other versions are not blocked,
> because we want to know whether it works there too, but it **might not work**. Install it only if you are **100 % sure that you can rescue your MMI yourself**, and make the rescue card first.

> **You need your own Android Auto head unit certificate** (`hu.crt` and `hu.key`). **None is included**, and we cannot give you one or help you find one.
> Without it Android Auto cannot connect, and the install card stops before it changes anything.

The menu entry is a small change to Audi's own menu software. That software belongs to Audi, so a finished, changed file is never shared.
There are two ways:

| | For whom | How |
|---|---|---|
| **A. Ready card** (`install-card` in the release) | your menu software is exactly that of `HN+R_EU_AU_K0942_4` | the card holds only the differences, the MMI puts the files together from its own software |
| **B. Card made on your PC** | every other version, untested | your PC makes the change from **your own MMI update files** |

Not sure? Try A: it compares the menu software before it changes anything, and says "NOTHING CHANGED" if it is another one.

## A. Ready card
1. Copy what is **in** the folder `install-card` to an empty FAT32 card.
2. Put your own certificate into its folder `certificate`: `hu.crt` and `hu.key`. None is included, and none may be shared or asked for here.
3. Make the rescue card from its folder `rescue-card` (double-click `MAKE-RESCUE-CARD.bat`) and keep it in the car.
4. Go on with "In the car" below.

Everything from here to "In the car" is for way B.

> **Status: the tool works on the PC and against a pretend MMI. The ready card ran once in a second car (started over SSH, not from the SD card).** The same changes to Audi's menu run
> in the main test car, installed in another way. Do not be the first with a card from your PC unless you can recover an MMI with a black screen.

## Will it work for me?
- MMI **3G+** (main unit 9411). Tested with software **HN+R_EU_AU_K0942_4**, and v0.3 on **HN+R_EU_AU_K0900** (same menu software). Others may work or not; the tool stops if the changes do not fit, but a fit on the PC is no proof for the car.
- The main menu layout of the A8 D4 has been tried in a car; other models with the same software have not.
- No other modification of the menu start file. If something else changed it, the card refuses.

## What you need
| | |
|---|---|
| Your MMI update | the unpacked folder with `metainfo2.txt` and `MU9411` |
| The Android Auto program | `aa-hu`, `aa-chip`, `aa-sound`, `aa-mic`, `aa-bt`, `lmshow`, `aakeys`, `blank25.mp4`, `pages.bin`: `aa-program` in the release, or build it yourself, see [BUILDING.md](BUILDING.md) |
| Your own head unit certificate | `hu.crt` and `hu.key`. None is included, and none may be shared or asked for here |
| Python 3 with Pillow, JDK **8** | on the PC |
| [ASM 9](https://asm.ow2.io) | `asm`, `asm-tree`, `asm-analysis`, `asm-util` in `android-auto/tester/downloads/asm` |
| Two SD cards, FAT32 | one to install, one to undo |
| Rescue card | in the release, from `make_card.py --rescue`, and as folder `rescue-card` on your install card, where the install adds a copy of **your** MMI's start file. On a PC, double-click `MAKE-RESCUE-CARD.bat` in that folder and choose the SD card. No result picture; the result is in `log.txt` |

## Make the cards
```
python android-auto/tester/make_card.py --firmware "D:\MyUpdate" --program "D:\aa-program" --cert "D:\my-cert"
```
It takes about a minute, checks every changed class and stops if anything is different from what it expects. Copy what is **in** `cards/install-card`
to one empty card and what is in `cards/undo-card` to the other. **Do not share these cards:** they hold Audi's software and your certificate.

Try them on your PC first: `JXE=/path/to/your/lsd.jxe bash android-auto/tester/test/sim_test.sh android-auto/tester/cards`

Only want to know whether the changes would fit? Use `--check` instead of `--program` and `--cert`. Tell us your version and what it prints, never send the files.

## In the car
1. Park, ignition on. Wait 3 minutes after the MMI has started.
2. Insert the install card and wait for the result picture (may take a few minutes). No picture? Look at `log.txt` on the card.
3. Take the card out and restart the MMI.
4. Leave the MMI on for at least a minute after each start.
5. While parked, check the **reversing camera** before you drive.

| What happens | What to do |
|---|---|
| Menu stays black | leave it for two minutes, then restart the MMI; the 4th start is Audi's own again, by itself. Or use the rescue card: it works with a black screen |
| You want it gone | insert the undo card, restart the MMI. It removes only our files |
| It switched itself off | insert the install card twice without restarting in between |
| "other menu software" | the ready card does not fit your version: use way B |
| "NOTHING CHANGED" | the reason is in `log.txt`; your MMI is as before |

For help, describe the car, the software version and the last `RESULT:` line of `log.txt`. Read `report.txt` and `aa-log.txt` yourself before you
share them: they can name your phone.

## App connect and Apple CarPlay (v0.5.8, works in one car, some bugs left)
With Apple CarPlay installed, App connect opens on two tiles: **Android Auto** (blue) and **Apple CarPlay** (green). The Android Auto
tile opens its page and Setup (new first row: Android Auto On/Off). The CarPlay tile starts CarPlay; hold BACK for a second to end it.
CarPlay is optional: put your own two Apple identity files (`certificate.p7b`, `identity.pk8`) into `carplay-card/carplay/mfi` on
the install card, otherwise only Android Auto and App connect are installed. The undo card does not remove CarPlay: CarPlay has its own
rescue card (`carplay-rescue-card` in the release).

## Wireless Android Auto
New in v0.4, **off** until you switch it on. The MMI offers Android Auto over its own Bluetooth and hands the phone its Wi-Fi.
1. App connect > Setup > "Wireless Android Auto": **On**. It takes effect at the **next MMI start**.
2. **Forget the car's Wi-Fi on your phone** (`Audi…`), if it is saved. If the phone already knows it, Android Auto never starts wirelessly.
3. Pair the phone with the MMI as usual (Bluetooth for music and calls). Android Auto on the phone must allow wireless.
4. Restart the MMI and wait: Android Auto comes about 80 seconds after switching on, later starts take a few seconds.

**If wireless does not connect:** check **TEL > Settings > WLAN**: it must be switched on and **visible**. No WLAN entry there: check whether the MMI has the WLAN hardware (green menu: "wlan running" stays off). Without it, wireless Android Auto is not possible natively; USB works. No WLAN entry although the hardware is there: a tester (A6 C7, K0942_4) got it with **"NAD activation"** and **"NAD operation mode"** on in the green menu, **Settings > TEL_Settings** (not tried in our test car; without a data module the MMI may show messages about it).

**Cars without Audi's Bluetooth handset** (most A4 and A6): their Bluetooth has the service that Android Auto needs switched off. Since v0.5.7 our part switches it on by itself, in the MMI's memory, about 1.5 minutes after every start (nothing is written; a restart undoes it). The **first start after the update may not connect** (our part cleans up an old Bluetooth entry then): restart the MMI once more. If wireless still **never** connects: delete the pairing **once** on both sides (in the MMI's telephone menu and in the phone's Bluetooth settings), pair again and restart the MMI. Do it only once; afterwards it connects at every start. Wait about 10 minutes after the MMI starts before you take logs.

**Cars with two Audi handsets:** both places for this service are in use there, so wireless may not start. USB works.

Switching it Off works the same way. USB works either way; while a wireless session runs, a phone on USB waits.

Please report which phone you used and how it went.

## Known problems
See "What does not work yet" in the [README](../README.md). Android Auto gets its driving restrictions while the car moves, but do not operate it while driving.

## No voice from Waze or Maps?
Prompts use the path and the volume of Audi's own navigation voice. In the MMI's sound settings, set **Voice guidance** to "complete", check
**Volume of spoken cues** and how far the music is turned down. The volume knob changes the voice while it is speaking. Then test Audi's own navigation:
if its voice is silent too, it is a setting of the car. During a phone call prompts stay silent.
Day and night need the phone's Android Auto on "automatic".

## Settings without a new install
Files in `/mnt/efs-persist/mmi3gplus` on the MMI: `aa-own-decoder` (any content) = do not use the video chip; `aa-sound` with the word `off` = no prompts,
or `44100 150` = 50 % louder; `aa-no-mic` = the assistant does not get the
car's microphone; `aa-film20` = the older picture film, which starts again every 12 minutes; `aa-disabled` = Android Auto off; `aa-frame-kb` with a number
(80 to 160) = room per picture in KB, set by hand. `aa.conf` holds the Setup page's choices (`autostart=`, `wireless=`) and the room for pictures that the program chose by itself (`frame_kb=`).
`aa-no-hold` = wireless Android Auto is offered at once after a cold start instead of after the MMI's start-up ([why](WIRELESS-START.md)).
`aa-pad-mode` with a number = the touchpad's mode while Android Auto is open (default 16: swipes and lit arrows; 6 = map panning, 9 = radio presets).
`aa-swipe-clicks` with a number (1 to 20, default 3) = the pad's swipe clicks for one step: higher = less sensitive.
`aa-lead` with a number (1 to 12) = pictures the video chip keeps in hand (the start script gives 4): fewer = quicker buttons, but it may stutter.
`aa-arrow-ud` with `taps` (default, as left and right), `downs` or `held` = how a held up / down arrow is sent (a test for Waze's free view).
`aa-arrow-ms` with a number (30 to 500, default 80) = milliseconds between the steps of a held arrow.
`aa-proto-1.1` = ask the phone for Android Auto 1.1 instead of 1.6 (no current street in the cluster; only if a phone has problems with 1.6).
`aa-arrow-held` = a held arrow is held down on the phone instead of repeated (a test: Waze's free view did not move with it).
`aa-diary.log` there is the diary: one line per important event, kept over restarts.
`aa-last.log` there holds the end of the last broken session.

## The detailed button log
Since v0.5.6 the normal log (`aa-log.txt` in the report) times every button on its way. Nothing to switch on. Send us a log after a few
minutes of normal use if the buttons feel slow. The lines:
- `path <key>: Audi .. ms, App connect .. ms, its queue .. ms, to us .. ms, ours .. ms, phone .. ms`: the time in Audi's menu software
  before App connect saw the key, in App connect, on the way to our program, in our program, and until the phone's new picture
  arrived (`?` = not measurable on this MMI)
- `path <key>: into our film after .. ms, read by Audi's player after .. ms`: the new picture on its way to the video chip
- `path summary`: the middle value of each step over the last keys, once a minute
- `load: the MMI's processor busy ..%, aa-hu ..%`: every 30 s
