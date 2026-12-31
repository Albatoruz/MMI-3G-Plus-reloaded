# CarPlay over the cable on the MMI 3G+: how it works

State 2026-12-31: in development; it has run with real iPhones in one parked car, and on one short drive. "Car" = seen in one car (A8 D4, K0942_4), "PC" = tests on a PC only.

## The way to a picture
1. **Role switch:** a vendor request on USB asks the iPhone for its CarPlay configuration; it comes back with usbmux and a network interface. (Car)
2. **usbmux and lockdown:** TCP over USB, "Trust this computer", an encrypted session, then the CarKit service with its own encryption. The trust is kept, so Trust is tapped once. (Car)
3. **iAP2** inside that service: the car introduces itself and signs Apple's question with **your** identity. The MMI we looked at showed no
   Apple chip, so the identity comes from files. (Car: the iPhone accepted it)
4. **Network:** Ethernet frames over the same cable (NCM), IPv6 with lwIP. IPv6 does not mean wireless here.
5. **Start message:** the car tells the iPhone its address, port and public key; the iPhone connects to our AirPlay server. (Car)
6. **AirPlay:** pairing (SRP with a fixed code, then Curve25519 and Ed25519), an encrypted control channel, a second signature with the identity,
   then the streams. FairPlay is not used for CarPlay over the cable. (Car)
7. **Picture:** H.264 High, 800x480, 20 pictures a second asked for, encrypted per picture. When nothing moves the iPhone sends none. The film for
   Audi's player always runs at 30 a second, with repeats in between; at 25 the picture broke into strips. (Car)
8. **Knob and buttons:** App connect, our part inside Audi's menu, sends them to whoever answers on its local port. While CarPlay runs, that is CarPlay. (Car)

## The decoder
Audi's own decoder on the DM642 video chip reads only the simple H.264 profile that Android Auto sends. iPhones send High profile. So we load our own
decoder (libavc with the slow parts rewritten for this chip) into free chip memory and point four words of Audi's program at it. Audi's
other video formats go on to Audi's code. Only memory is changed; a restart undoes it, and the card puts it back at the end.
Audi's player refuses High profile by the stream's header, so it gets a stand-in header and our decoder swaps the real one back.

| Test film, 800x480 | Clocks a picture | Pictures a second |
|---|---|---|
| first version, measured in the car | about 26 million | 22 to 23 |
| now, live from an iPhone, parked | 19 to 25 million | mostly 17 to 20 |
| now, live, moving map on a drive | 37 to 41 million | 11 to 13 |

In the car our decoder needs 1.35 to 1.5 times the time it needs alone, because other programs run on the same chip. The chip also has a watchdog:
each of its programs must report regularly, or Audi's player restarts the chip. That stopped the player once; our decoder now reports for all of them.

## Measuring
Do not judge the buttons while reading logs over SSH: every new connection loads the MMI. In one test about 1 click in 4 got lost while logs were
read, and 3 of 141 in three quiet minutes.

## Started only by you
An installed CarPlay adds nothing to the MMI's start. App connect ends Android Auto and runs `cp-start.sh`; that keeps Audi's iPod program away from
the iPhone, runs CarPlay, puts Audi's decoder back and starts the iPod program again. (PC; App connect cannot open it yet)

## Not there yet
CarPlay's own sound, microphone, Siri and calls; a smooth moving map; the entry in App connect; other software versions than K0942_4. The reversing camera
has not been tested while CarPlay runs.

## Where the knowledge comes from
Our code is our own. Protocol facts (message numbers, field names, layouts) come from public standards and from reading open projects, above all
[bmw-cic-mmi](https://github.com/wdijahah/bmw-cic-mmi) (GPL-3.0): facts only, no code was copied. The decoder was written without opening theirs.
Please keep it that way in contributions: no GPL code here, it does not fit this repository's licence.
