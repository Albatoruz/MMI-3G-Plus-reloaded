# rivit98/audi-MMI-tools: what it means for us (read 2026-12-23, nothing tried)

https://github.com/rivit98/audi-MMI-tools : wired Android Auto on an A6 C7, MMI 3G+ 9411, firmware P1001, run from the SD card.
**No licence file: use the facts, write our own code, do not copy theirs.**

## Same programs as ours
Size and MD5 (first 12 digits, as they publish) of our K0942_4 **rev 41** files equal their P1001 rev 51 files for all eight:
io-media-nvidia, NvDspCodecs.elf, NvElfLoader, devg-NVTS, devg-NVMiniRM, devg-nv.so, layermanagerV2, dev-videoctrl. Word at 0x918ea in io-media = d0 02 as they expect.
So their addresses fit our firmware files. Still open: that the test unit really runs rev 41 files (compare cksum in the car first). MMI3GApplication/Navigation were not compared.

## 1. Video through the video chip (DM642) at 800x480 (docs/hw-vid-research.md, src/android_auto)
RAM-only changes, put back at the end: io-media width check, 4 decoder words + frame pool pitch + NTSC table in the DSP (over PCI), capture width SIZE_IN 800
in devg-NVMiniRM (rewritten every second), picture rectangle 12,0-889,480.
| | theirs (video chip) | ours (own decoder) |
|---|---|---|
| speed | ~30/s, menus included (their claim) | 30 calm, 13 to 20 in menus/apps |
| delay on the MMI | **~345 ms** median | not measured; much shorter expected |
| load | program 30-40 %, unit ~80 % | about 25-30 % parked, unit up to 100 % |
| sharpness | 800 columns squeezed into 720 | 1:1 |
| other | black blink about every 30 s to min, planned restart every ~7 min, first 20 s slow | - |
| camera | shares the capture; must go back to 720; **once the camera stopped working at the end of a run, cause open** | separate layer, camera tested ok |
Verdict: worth a parked side-by-side test, not a sure win: menus would be smooth, but every button press shows ~0.35 s later, and the picture is softer.
Risk: writes into the memory of running drivers and the DSP; reading RAM the wrong way froze their unit (reboot). Gone after a restart.

## 2. Sound
* `mixer:DSPOUT_TDM1_20_SAD` is audible and follows the volume knob, but silences radio/Bluetooth meanwhile. Prompts over music: not solved by them either.
* Live SBC through io-media (`sbc:<path>` served by an own resource manager) works, 512-byte reads.
* **Stand-in for /dev/wms/player1** works: the MMI's Bluetooth player reads the app's stream. My idea, untested: sit between the Bluetooth stack
  and the player, pass the music through and mix the Waze prompt in. Then volume, source and MMI display stay Audi's. Only while Bluetooth is the source. Cost of SBC decode + encode not measured.
* Do not use their HBDSI step d: it breaks MMI3GApplication.

## 3. Car data
* GPS: `/dev/ndr/name/sensor/GPS/AllGps` (56 bytes) -> AA location sensor, once a second. Works for them. The phone's own location must stay on.
* Night mode: AA turns dark when told; they use sunset. Audi's map follows one light bit (docs/vehicle-data.md 5.2): we can take it from Audi's Java.
* Speed: ch4 `DA01.0C10` only at thresholds; useful for "driving" state.

## 4. Cluster (docs/map-and-cluster.md)
Independent confirmation of our CLUSTER.md: layer 33, compressor in MMI3GNavigation, ABGR, RLE/ZLIB, "MOSTKombiCoded". New: goes out as MOST FBlock 0xD7, FID 0x300/0x301.
They have not shown anything on the cluster. Their warning: drawing into the Kombi surface races MMI3GNavigation.

## 5. Buttons
`/dev/ipc/ch8` byte table (their src/common/buttons). They only listen, Audi's menu still reacts; our Java hook already avoids that. Useful for measuring the button delay.
