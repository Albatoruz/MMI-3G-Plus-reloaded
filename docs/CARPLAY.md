# CarPlay over the cable on the MMI 3G+: how it works

State 2026-12-30: in development, never run with a real iPhone. "Car" = seen in one car (A8 D4, K0942_4), "PC" = tests on a PC only.

## The way to a picture
1. **Role switch:** a vendor request on USB asks the iPhone for its CarPlay configuration; it comes back with usbmux and a network interface. (PC)
2. **usbmux and lockdown:** TCP over USB, "Trust this computer", an encrypted session, then the CarKit service with its own encryption. (PC)
3. **iAP2** inside that service: the car introduces itself and signs Apple's question with **your** identity. The MMI we looked at showed no
   Apple chip, so the identity comes from files. (PC; whether an iPhone accepts it here is the big open question)
4. **Network:** Ethernet frames over the same cable (NCM), IPv6 with lwIP. IPv6 does not mean wireless here.
5. **Start message:** the car tells the iPhone its address, port and public key; the iPhone connects to our AirPlay server. (PC)
6. **AirPlay:** pairing (SRP with a fixed code, then Curve25519 and Ed25519), an encrypted control channel, a second signature with the identity,
   then the streams. FairPlay is not used for CarPlay over the cable. (PC)
7. **Picture:** H.264 High, 800x480, at most 25 pictures a second asked for, encrypted per picture. (PC)

## The decoder
Audi's own decoder on the DM642 video chip reads only the simple H.264 profile that Android Auto sends. iPhones send High profile. So we load our own
decoder (libavc with the slow parts rewritten for this chip) into free chip memory and point four words of Audi's program at it. Audi's
other video formats go on to Audi's code. Only memory is changed; a restart undoes it, and the card puts it back at the end.
Audi's player refuses High profile by the stream's header, so it gets a stand-in header and our decoder swaps the real one back.

| Test film, 800x480 | Clocks a picture | Pictures a second |
|---|---|---|
| first version, measured in the car | about 26 million | 22 to 23 |
| now, simulator, ordinary film | 21.4 million | about 28 (estimate at 600 MHz) |
| now, simulator, very busy film | 36.6 million | about 16 (estimate) |

## Not there yet
Sound (the phone's sound packets are received and dropped), microphone, knob and buttons, remembering a paired phone after a restart, an install card with
a rescue card, other software versions than K0942 for the picture.

## Where the knowledge comes from
Our code is our own. Protocol facts (message numbers, field names, layouts) come from public standards and from reading open projects, above all
[bmw-cic-mmi](https://github.com/wdijahah/bmw-cic-mmi) (GPL-3.0): facts only, no code was copied. The decoder was written without opening theirs.
Please keep it that way in contributions: no GPL code here, it does not fit this repository's licence.
