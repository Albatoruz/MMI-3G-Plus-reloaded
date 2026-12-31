# CarPlay for the MMI 3G+ (in development)

> **If you bought this software, you have been scammed. It is non-commercial and free for everyone.**

> **In development, no release.** A real iPhone's CarPlay picture, the MMI's knob and music over Bluetooth have worked in one parked car
> (Audi A8 D4, `HN+R_EU_AU_K0942_4`). While driving, a moving map is still too slow. **The install card has only been tested on a PC.**

> **You need your own Apple accessory identity** (`certificate.p7b` and `identity.pk8`). None is included, we cannot give you one or help you find one.

Apple CarPlay over the **cable**, running on the MMI itself. No box, no wireless. Not affiliated with Audi or Apple.

## Where it stands
| Part | State |
|---|---|
| Decoder for the iPhone's video format (H.264 High) on the MMI's own video chip | **car:** mostly 17 to 20 pictures a second while parked. On a drive with a moving map only 11 to 13, with jumps |
| Live picture from the iPhone, through Audi's player to that decoder | **car** |
| USB, "Trust this computer", Apple's check with your own identity, network, AirPlay | **car** |
| The MMI's knob and buttons, through App connect | **car**, sometimes late; CarPlay sometimes goes behind Audi's menu by itself |
| Music | **car:** over the car's Bluetooth. CarPlay's own sound, Siri, calls and the microphone are not built |
| Audi's media player stopped once during a drive-like test | a guard is in; no stop in two runs of over 10 minutes since (**car**, parked) |
| Reversing camera while CarPlay runs | **never tested** |
| Install card and rescue card | **PC only**, never in a car |
| Opening CarPlay from App connect | **not there yet:** App connect needs an update for it. Until then an installed CarPlay cannot be opened |

How it works and what we learned: [docs/CARPLAY.md](../docs/CARPLAY.md).

## Folders
| Folder | What |
|---|---|
| `src/usb` | role switch, usbmux, lockdown pairing, TLS, CarKit, iAP2, network over USB; `test/test_stack.c` is the program `cp-stack` that runs everything |
| `src/mfi` | signs Apple's question with your identity (read from files, never built in) |
| `src/airplay` | AirPlay pairing, control server, picture stream |
| `src/net` | lwIP settings and driver, random numbers |
| `src/video` | live film for Audi's player, set-up of the video chip, loader for our decoder |
| `src/dsp` | the decoder for the video chip (libavc with our C64x parts), its link to Audi's program, a chip simulator for the PC |
| `src/keys` | the MMI's knob and buttons, through App connect |
| `car` | the makers of the install, rescue and test cards, their scripts and the Windows tools that put them on SD cards |
| `decoder-card` | test card for the decoder alone: three films, no phone needed |
| `iphone-card` | read-only card that logs what the MMI sees when an iPhone is plugged in |
| `third_party` | libavc (changed) and Jitterentropy; what else to fetch: [third_party/README.md](third_party/README.md) |

## Build (Windows with Git Bash)
1. Tools: see [docs/BUILDING.md](../docs/BUILDING.md) (MinGW-w64, QNX 6.3.2 for SH4, `blank25.mp4`), and TI's C6000 compiler **7.4.24** for the
   video chip (newer major versions cannot build for it). Set `TI_CGT` to its folder. Python 3 with Pillow for the cards.
2. Fetch mbed TLS and lwIP into `third_party`.
3. `sh src/dsp/link-hook.sh` (decoder), `sh src/build-qnx.sh` (MMI programs), `sh iphone-card/build.sh` (picture program).
4. `python car/make_carplay_install.py install1` makes the install and rescue cards: `test-builds/carplay-install-install1.zip`.
5. `python car/make_carplay_card.py test1` makes the test card: `test-builds/carplay-test-test1.zip`.

PC tests: `sh src/build-pc.sh`, then `sh src/test-pc.sh`. Some need your own identity in a folder `Certs` (never commit it) or H.264 films you make
yourself; the tests against Audi's chip program need your own firmware. None of these files are here.

Card tests: `bash car/test/install_test.sh FOLDER/carplay-install`, `bash car/test/sim_test.sh FOLDER/carplay-test/card`.

## The install card and the rescue card
`car/make_carplay_install.py` makes a folder with `install-card/`, `rescue-card/`, `identity/` and two `.bat` files. You put your own two files into
`identity`; `MAKE-RESCUE-CARD.bat` and `MAKE-INSTALL-CARD.bat` each make a finished SD card.
- **CarPlay never starts by itself.** Nothing is added to the MMI's start and nothing is shown until you open it in App connect. Android Auto
  ends then, and comes back when CarPlay is over. While CarPlay waits for the iPhone, BACK or a menu key ends it.
- It writes only its own folder on the hard disk and two small folders in the MMI's storage. No file of Audi's, of Android Auto or of App connect is changed.
- Every file is compared after copying. If something goes wrong, CarPlay stays switched off.
- The rescue card removes CarPlay, your two Apple files and the iPhone's trust. It works without a picture. App connect has its own rescue card.
- For software `K0942_4` only; on any other the card changes nothing.

`car/install/cp-start.sh` is what App connect runs. Its codes: 0 = over, 3 = not possible, 4 = restart the MMI first.

## The CarPlay test card
`car/make_carplay_card.py` makes a folder with `card/`, `identity/` and `MAKE-CARPLAY-CARD.bat`. The tester puts their own two files into `identity`,
double-clicks the `.bat`, and gets a finished SD card. In the car, inserting the card starts CarPlay straight away. It checks the software version and the
video chip first, stops Audi's iPod driver for that session, and puts Audi's decoder back at the end. The log is saved while it runs. It hides addresses, serial
numbers, e-mail and the phone's name. **Parked only; restart the MMI and check the reversing camera before you drive.**

## Licence
Same as the rest of the repository: [PolyForm Noncommercial 1.0.0](../LICENSE.md), notices in [NOTICE.md](../NOTICE.md). libavc and Jitterentropy keep
their own licences, see [THIRD-PARTY.md](../THIRD-PARTY.md). **Never add certificates, keys, Audi, TI or QNX files, logs or personal data.**
