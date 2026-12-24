# Changes

Everything so far is **beta**.

"Car" = tried in one car (A8 D4, K0942). "PC" = tests on a PC only.

## 2026-12-24, v0.4 Beta
**New**
- **Wireless Android Auto** (works, tested in 1 car) through the car's own Bluetooth and Wi-Fi, no extra box: the MMI offers Android Auto over Bluetooth and hands the phone its Wi-Fi.
  Starts by itself after the MMI starts (car: about 80 seconds after switching on). Music, Waze voice, assistant and reversing camera worked wirelessly (car, two phones).
  The car's Wi-Fi must not be saved on the phone. Off until switched on on the Setup page ("Wireless Android Auto"), then the next MMI start uses it
- While a wireless session runs, a phone on USB waits (car)
- Room for bigger pictures by itself: a picture that does not fit raises the limit (up to 160 KB) and the setting is kept (PC; meant for the Galaxy S25 Ultra, not tried with it)

**Fixed**
- The phone paused its music every few seconds while wireless Android Auto ran: it kept knocking on Bluetooth. It now gets the full start again and stays quiet (car)
- The video chip gets more time when the MMI is busy, and Android Auto goes back to the chip in the same session (PC; car: short drives)
- Encryption is prepared when the program starts, so the first connection after switching on is not too slow for the phone (car)
- A slow connection setup no longer counts as "stuck" (PC)

**Tester tool:** knows the Bluetooth program `aa-bt`; the undo card removes it and the picture-size setting too.

## 2026-12-23, third version
**New**
- The assistant hears you through the car's own microphone (car, parked, one phone)
- Audi's volume, climate and seat windows appear over Android Auto (car)
- The picture film has no end any more, so it no longer has to start again every 18 minutes (car: 21 minutes without a restart)
- Notice against resale on the App connect pages, the card pictures and in the log (PC)

**Fixed**
- The picture turned grey for about a second: one very big picture did not fit and was lost. There is room for much bigger ones now (PC)
- Gaps in the Waze voice: the phone may send sound ahead, and the player keeps a third of a second in reserve (PC)
- A phone that is still plugged in after a dropout gets a USB reset, so that Android Auto can start again (car: back after about 12 seconds)

**Tester tool:** knows the microphone program and the change for Audi's windows; refuses programs without the notice. New rescue card without Audi files (PC).

**Ready install card** without Audi files and without a certificate: the MMI puts the changed menu files together from its own software (PC).
The version name blocks nothing any more; the card compares the menu software itself. For other versions the PC tool makes a card from your own update files, untested.

## 2026-12-23, second version
**New**
- Picture by the MMI's video chip: sharp and smooth, own decoder as fallback (car)
- Waze and Maps prompts through the car's speakers (car, parked)
- Automatic day and night from the car's light signal (car)
- Buttons around the knob: back, up, home, down; Audi's menu gets no knob or button in the background while Android Auto is open (car)
- The tile is called "App connect" and has more room (car)

**Fixed**
- Reversing camera: the shared video input goes back to the camera at once, also if the program ends while the camera is on (car, parked)
- Prompts were silent because our player came second to the sound output (car)
- If the output is taken, the music is no longer turned down for nothing (PC)
- Android Auto starts again after a crash; before, its screen layer stayed taken until the MMI restarted (PC)
- Switching the MMI on and off for a short time no longer counts as a failed start (car; for the tester card only on the PC)
- A phone that is still in Android Auto mode is found again (car)

**Tester tool:** knows the new programs and the two additional changes to Audi's menu; new test for short starts. The cards themselves have still not been in a car.

**Known:** the video restarts about every 18 minutes and the phone may drop out then.

## 2026-12-23, first version
Android Auto with our own decoder, App connect in the menu, tester tool.
