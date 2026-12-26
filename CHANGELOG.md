# Changes

Everything so far is **beta**.

"Car" = tried in one car (A8 D4, K0942). "PC" = tests on a PC only.

## 2026-12-26, v0.5.5 Beta: buttons and the touchpad
**New**
- Buttons as in the mmi3g-endgame project: BACK = back (held 1 s closes Android Auto), upper left = app menu, upper right = assistant,
  NAV / MEDIA / TEL short = the phone's navigation / media / phone app, held 0.8 s = Audi's; with Android Auto in the background they are Audi's (car, short)
- The steering wheel voice button held about a second starts Audi's own voice control; a short press stays the phone's assistant (car)
- The touchpad (A8): swipes are arrow steps (one for 3 clicks, paced), the lit arrows step and repeat while held, a double tap in the middle selects;
  App connect switches the pad out of its radio-preset mode while Android Auto is open and puts Audi's mode back after it (car)
- The knob's joystick (A4/A5/A6): arrows, repeating while held (PC; to try in such a car)
- Settings files: `aa-pad-mode`, `aa-swipe-clicks`, `aa-lead`, `aa-arrow-ud`, `aa-arrow-ms`, `aa-arrow-held` (see TESTERS.md) (car)
- Buttons feel quicker with a smaller picture lead: the file `aa-lead` (the main test car runs with 2) (car)
- The log: every key and why Android Auto closed; how long a button takes to show (car)

**Fixed**
- Touches no longer give a wrong "down" (the pad's release has no position) (car)
- A held lit arrow is no longer broken off by the finger's small moves on the pad (car)
- A held arrow lets go by itself after 30 s at the latest (was 8 s) (car)

**Known:** held up / down in Waze's free view moves the map only a little (left / right fine); a held touchpad arrow sometimes keeps going
after the finger is off, at most 30 s (cause found, fix in the next version). Media > Source still shows Audi's Jukebox icon (car)

## 2026-12-25, v0.5 Beta
**New**
- Media > Source: the row is called "Android Auto" (it showed "Jukebox"); its icon is still Audi's Jukebox one (car)
- The steering wheel's voice button starts the phone's assistant with a short press while a phone is connected (car)
- Android Auto knows when the car drives: above the speed where Audi locks its own video pictures it gets its driving restrictions (car, short drive)
- Turn arrow, street and distance from Android Auto in the instrument cluster, through Audi's own cluster code; Audi's own route guidance has priority (car, short drive; roundabouts not tried)

**Fixed**
- Buttons no longer wait for the answer to the one before (up to about 200 ms) (PC)
- A stop signal ends the program the normal way, so Audi's media program is never left waiting on it (PC)
- Black picture after the MMI woke up and the phone reconnected within a second: the phone's picture format went by while the last video player was still ending. The phone is now asked for it again, at most 3 times per connection; a normal connection never asks (car log, PC test)
- Driving status no longer switches on and off every second around the speed limit: "parked" after 3 s below it (car log)

**Known:** holding the steering wheel voice button does not start Audi's own voice control yet (car)

**Tester tool:** finds the update's MU folder by itself, also when its number is not 9411 (a tester's HN+_EU_AU3G_K0942_3)

## 2026-12-25, v0.4.1 Beta: a small wireless correction
Tested in one car unless marked. Reasons: [docs/WIRELESS-START.md](docs/WIRELESS-START.md).

**New**
- Wireless Android Auto is offered only once the MMI has finished its own start-up (about 3 min 50 s after a cold start): one connection
  instead of 1–2 drops and many music pauses. A file `aa-no-hold` switches the waiting off (car)
- A diary on the flash (`aa-diary.log`) that survives restarts, and the MMI's own log saved at each broken session (car)

**Fixed**
- After a drop the phone is answered again within a second: the program keeps listening instead of starting again (car)
- A session right after another one: the picture waits for the last video chip player, which hung before (car)
- The phone is told to connect only while the program listens, and gets a fresh start if its call does not come (car)
- 10 s instead of 6 s without an answer before a session ends (car)
- After a drop, a failed Bluetooth "accept" is tried once more by the car itself after 2 s, instead of waiting for the phone (PC tests; installed in the car, a clean start seen, the second try itself not yet needed)
- The Bluetooth link is opened as soon as Android Auto is offered, so the first accept works (car)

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
