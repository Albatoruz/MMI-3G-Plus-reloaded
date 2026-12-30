# CarPlay for the MMI 3G+ (in development)

> **If you bought this software, you have been scammed. It is non-commercial and free for everyone.**

> **In development. It has never run with a real iPhone.** The whole chain passes on a PC against a stand-in iPhone we wrote ourselves.
> The video decoder has played test films in one car (Audi A8 D4, `HN+R_EU_AU_K0942_4`). There is no release.

> **You need your own Apple accessory identity** (`certificate.p7b` and `identity.pk8`). None is included, we cannot give you one or help you find one.

Apple CarPlay over the **cable**, running on the MMI itself. No box, no wireless. Not affiliated with Audi or Apple.

## Where it stands
| Part | State |
|---|---|
| Decoder for the iPhone's video format (H.264 High) on the MMI's own video chip | **car:** a test film ran at 22 to 23 pictures a second without errors. A faster version since then: **PC only** |
| Live picture through Audi's player to that decoder | PC only |
| USB: switch to CarPlay, "Trust this computer", encrypted service channel | PC only |
| Apple's check of the car (iAP2) with your own identity | PC only |
| Network over the cable, AirPlay pairing, encrypted picture stream | PC only |
| Sound, microphone, knob and buttons | **not built yet** |
| Install card and rescue card | **not built yet.** The test card changes only memory; a restart of the MMI undoes it |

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
| `car` | the CarPlay test card and the Windows tool that makes it from your own files |
| `decoder-card` | test card for the decoder alone: three films, no phone needed |
| `iphone-card` | read-only card that logs what the MMI sees when an iPhone is plugged in |
| `third_party` | libavc (changed) and Jitterentropy; what else to fetch: [third_party/README.md](third_party/README.md) |

## Build (Windows with Git Bash)
1. Tools: see [docs/BUILDING.md](../docs/BUILDING.md) (MinGW-w64, QNX 6.3.2 for SH4, `blank25.mp4`), and TI's C6000 compiler **7.4.24** for the
   video chip (newer major versions cannot build for it). Set `TI_CGT` to its folder. Python 3 with Pillow for the cards.
2. Fetch mbed TLS and lwIP into `third_party`.
3. `sh src/dsp/link-hook.sh` (decoder), `sh src/build-qnx.sh` (MMI programs), `sh iphone-card/build.sh` (picture program).
4. `python car/make_carplay_card.py test1` makes `test-builds/carplay-test-test1.zip`.

PC tests: `sh src/build-pc.sh`, then `sh src/test-pc.sh`. Some need your own identity in a folder `Certs` (never commit it) or H.264 films you make
yourself; the tests against Audi's chip program need your own firmware. None of these files are here.

## The CarPlay test card
`car/make_carplay_card.py` makes a folder with `card/`, `identity/` and `MAKE-CARPLAY-CARD.bat`. The tester puts their own two files into `identity`,
double-clicks the `.bat`, and gets a finished SD card. In the car, inserting the card starts CarPlay straight away. It checks the software version and the
video chip first, stops Audi's iPod driver for that session, and puts Audi's decoder back at the end. The log is saved while it runs. It hides addresses, serial
numbers, e-mail and the phone's name. **Parked only; restart the MMI and check the reversing camera before you drive.**

## Licence
Same as the rest of the repository: [PolyForm Noncommercial 1.0.0](../LICENSE.md), notices in [NOTICE.md](../NOTICE.md). libavc and Jitterentropy keep
their own licences, see [THIRD-PARTY.md](../THIRD-PARTY.md). **Never add certificates, keys, Audi, TI or QNX files, logs or personal data.**
