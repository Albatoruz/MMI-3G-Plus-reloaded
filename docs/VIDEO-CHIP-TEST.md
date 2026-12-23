# Parked test: Android Auto picture through the MMI's video chip (2026-12-23, built, NOT run on the MMI)

Why: our own decoder drops to 13-20 pictures/s when menus and apps open. The video chip should hold 30.
Recordings only; the phone is not connected to it yet. That comes only if this test wins.

Files: `car/vt.sh`, `car/vt-steps/`, `car/card-vchip/aa-vchip` (copied to the SD card); first version in `car/vchip-test/`. Code: `native/vchip.c`, `vchip_qnx.c`, `test/vchiptest.c`.
PC checks: plan tested against the real firmware file (19 places, identical after switching back, foreign values refused). The hardware part has only been compiled.

## Safety
* RAM only. A restart of the MMI always restores Audi's values. **Restart the MMI before driving after this test.**
* Do not use reverse while it plays: the capture is set for our picture. Afterwards check the camera, still parked.
* Another unit lost its camera once at the end of such a run (cause unknown), and one froze when RAM was read wrongly (we do not do that).
* Ask the car's owner before each run.

## Steps (updated and rehearsed on the PC 2026-12-23; parked, ignition on)
Before: SD card (has `aa-vchip`) in the LEFT slot 3 minutes after the MMI's start, "SSH is ready", laptop on the car's Wi-Fi, Bluetooth music on, phone NOT on AMI, App connect closed.
Everything goes through `bash car/vt.sh ...` (logs: `work/car-test7`). Ask the tester before the steps marked *.
1. `vt.sh check`: copies the program to RAM, only reads the video chip. Must end "RESULT: ready" (19 of 19). Otherwise stop, send nothing else.
2. * `vt.sh aaoff`: ends the installed Android Auto until the next MMI start (it holds layer 90, which our comparison player needs).
3. * `vt.sh chip chart 10`: thin lines sharp? frame on all four sides? music keeps playing? Then always `vt.sh log`: "everything is back", no "STANDS STILL".
4. * `vt.sh chip waze 25`, `vt.sh own waze 25`: same film, video chip against our decoder.
5. * `vt.sh chip menus 50`, `vt.sh own menus 50`: watch second 30 to 35, where menus open.
6. `vt.sh off`: everything back (also after a crash or a lost connection). Not "all back" = restart the MMI at once.
7. Restart the MMI, then check the reversing camera, still parked, before driving. Android Auto starts by itself again.

Found while preparing: the RAM disk has about 5 MB free (one film at a time, chart cut to 12 s); films are named .bin on the card so that Audi's player does not index or play them;
the first version would have failed at the comparison because of layer 90. Rehearsal: `car/vt-steps/rehearse.sh FOLDER` (20 checks, pretend MMI). The real video chip part is still untested.

Decide: menus clearly smoother AND sharp enough AND camera fine -> build it for the live phone (then measure the button delay, about 0.35 s in the other project).

Make your own recordings (`aa-hu --capture`); they show places and music, do not publish them.

## RESULT in the car (2026-12-23, parked, `work/car-test7`): works, live from the phone too
* Check: 19 of 19. Chart, Waze recording: full speed, 63 to 77 % of the processor free. Our decoder, same Waze film: about 77 % busy, late on 550 of 748 pictures. Menu film skipped (tester wanted the live test).
* **Live Android Auto (`vt.sh live`, LEAD=4): tester "smooth and without lag at this time".** 12623 phone pictures in about 7.5 minutes, 66 dropped at the start, 0 errors, processor mostly 46 to 56 % free. Button delay not measured.
* New for it: full-size shortcut in `narrow.c` (only the picture number is changed; every compared picture identical on the PC), queue limit in `livefile_qnx.c`, `--lead`, `vchiptest live`.
* **Open: picture too big, bottom row missing** with place 12,0-889,480 (the other project's value). User can get everything on the screen with `car/sizer.py` (keys move the edges, tool `vrect`), final values NOT found:
  the tester's Android box, between MMI and screen, distorts the picture until it is warm. Repeat with a clean picture, best with the chart; compare with our own layer 90, which fills the screen correctly.
* Mistakes: Audi's player needs full paths; aa-hu ends after 60 s without a phone; pausing devg-NVTS (also in the "read-only" check) makes srv-starter log it as ended (IGNORE_ALL, no effect, gone after a restart).
* Afterwards everything was back. Reversing camera after the restart: still to be confirmed by the tester.
* To build next: camera takes over (capture 720 and auto place while it is on, then ours again), App connect's show/hide, automatic start, no `stat` every second (opens the file each time), new file after 20 minutes, sound of prompts.

### Picture size found (tester, 2026-12-23, live Android Auto): 14 6 881 480 (left top right bottom), "good for now"
* **The place must be sent again after the phone's picture has started**: sent only at the start it was accepted but had no effect with Android Auto (picture too big), sent again while playing it worked at once. Likely because the phone starts its picture several times in the first seconds.
  `vchiptest live` now repeats it (every second for 20 s, then every 5 s); not yet run in the car.
* The size chart (`vt.sh size`, `work/size/size.mp4`, 10 minutes) showed all four edges already with 12,0-889,480.
* Without an MMI restart the reversing camera worked many times in a row after the tests (tester).
* Still open: round icons, two widgets side by side (scale 160 now, normal 140), button delay in numbers.
* **User's verdict on live Android Auto with the right size: "the sharpness is really good", feels smooth, no lag spikes noticed (parked).** Decision: the video chip replaces our own decoder as the normal way.

### Reversing camera while Android Auto runs (tester, 2026-12-23): two faults, both ours
Photo `work/car-test7/camera-strip.jpg`. The tester can switch the camera on with a button, no reverse gear needed: use that for tests.
1. **Strip of Android Auto at the right of the camera picture**: `vc_capture(1)` holds the shared video input at 800, the camera sends 720.
2. **Camera went BLACK when the test was stopped while the camera was on**: the teardown shows Audi's menu and switches the shared input (VP1) off; log 01:10:33.702 `VP1: vcap disabled`, with no camera stop from Audi. **Every way of ending must leave VP1 and the layers alone while the camera is on.**
3. Android Auto did not come back after the camera.
Camera on = `VP0: source changed to` in the system log (only Audi writes VP0), off = `VP1: vcap disabled` after that. To build: follow /dev/slog; on: width 720, touch nothing; off + 1 s: take the picture back; same check before start, retake and end.
* **Camera fix built and working in the car (`camwatch*.c`)**: camera wins every time, also with quick switching (tester). First version came back after about 1 s ("delay"); now 0.3 s, shown again after 0.7 and 2 s: still to be judged. Still untested: stopping while the camera is on.
* Android Auto went away 19 s after the last switch: reading from USB failed, cause unknown (phone swapped or unplugged? not confirmed). Error code is logged now, `vt.sh live` waits for the phone again up to 5 times.
* Did not start with a phone left in Android Auto mode: we reset it and then never asked it again (`usb_qnx.c`, `switched`). Fixed on the PC, not in the car yet. Unplug and plug in again helps.
* Second run with the camera (`run2-end.txt`): about 2.3 minutes of Android Auto, at least 8 camera switches, 0 errors, 0 dropped pictures, picture never stood still; the "camera came during our retake" step ran several times without an error.
* **Stopped with the camera on: log says the camera's input stayed on (last line `VP1: vcap enabled`), everything else back.** User still has to confirm the picture.
* Next to run in the car: aa-hu with the phone detection fix (built 2026-12-23, not copied). Then build it all into App connect.
* **User confirmed: camera picture stays and works after stopping the test with the camera on.** All three camera faults are solved with the camera button, parked. Not yet tried: real reverse gear, a longer run, driving.
