#!/usr/bin/env python3
"""Makes the decoder test card (own car, no phone). Run src/build-qnx.sh, src/dsp/link-hook.sh, iphone-card/build.sh first.
python make_decoder_card.py VERSION [--out FOLDER]     Holds no Audi file and no Apple file."""
import os, re, sys, zipfile
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__)); CP = os.path.dirname(H); sys.path.insert(0, CP)
from cardtools import aa, blank25
BLUE, GREEN, AMBER = (0, 180, 255), (90, 214, 140), (245, 165, 36)
PICTURES = {"start": (BLUE, "Decoder test starts", "Three films, about 3 minutes.\nStay parked. No reverse, no camera,\nno App connect."),
            "done": (GREEN, "Finished", "Take the card out. Restart the MMI and\ncheck the reversing camera."),
            "trouble": (AMBER, "Finished, with trouble", "Take the card out. Restart the MMI and\ncheck the reversing camera."),
            "stopped": (AMBER, "Test not started", "Nothing was changed.\nThe reason is in the folder \"logs\".")}
README = """Decoder test card %s for the Audi MMI 3G+, software K0942_4. For your own car. No phone needed.
%s
It plays three films through our own decoder on the MMI's video chip: an ordinary one, a busy one, and one sent picture by
picture as a phone would. Nothing is installed; only memory is changed, and a restart of the MMI clears it.
BEFORE
- Park, ignition on, better with a charger. Phone's Bluetooth off, no phone plugged in: Android Auto uses the same video chip.
STEPS
1. Copy everything in this folder to the top level of an empty SD card (FAT32, not write-protected).
2. Switch the MMI on, wait 3 minutes, insert the card.
3. A picture says "Decoder test starts". Then three films with a black pause before each. Watch: smooth? colours right? blocks?
   Do not use reverse, the camera or App connect until "Finished" appears (about 3 minutes, at most 6).
4. Take the card out. RESTART THE MMI AND CHECK THE REVERSING CAMERA BEFORE YOU DRIVE.
RESULT
logs/run-N/RESULT.txt has the speed of each film, and how long the maths for pairing with an iPhone takes. On 2026-12-30 it was 22 to 23 pictures a second (26 M clocks a picture).
Tested on a PC with a pretend MMI. This version has not run in a car yet.
"""
def main():
    v = sys.argv[1] if len(sys.argv) > 1 else aa.stop("which version?")
    if not re.fullmatch(r"[a-z0-9.]+", v): aa.stop("odd version")
    out = sys.argv[sys.argv.index("--out") + 1] if "--out" in sys.argv else os.path.join(H, "out", "card-" + v)
    zp = os.path.join(CP, "test-builds", "carplay-decoder-test-%s.zip" % v)
    if os.path.exists(out): aa.stop(out + " exists already")
    card = os.path.join(out, "decoder-test"); w = lambda n, b: aa.wr(os.path.join(card, *n.split("/")), b)
    rd = lambda *p: aa.rd(os.path.join(CP, *p)); lf = lambda b: b.replace(b"\r\n", b"\n")
    w("copie_scr.sh", aa.autorun(lf(rd("decoder-card", "mmi", "launcher.sh")))); w("common.sh", lf(rd("iphone-card", "mmi", "common.sh")))
    w("run.sh", lf(rd("decoder-card", "mmi", "run.sh")).replace(b"@VERSION@", v.encode()))
    for n, p in (("cp-show", ("iphone-card", "out", "mmi", "iphone-show")), *((x, ("src", "out", "qnx", x)) for x in ("cp-chip", "cp-dsp", "cp-video-replay", "cp-crypto-test"))):
        b = rd(*p)
        if b[:4] != b"\x7fELF" or b[18:20] != b"\x2a\x00": aa.stop(n + " is not a program for the MMI")
        w("bin/" + n, b)
    w("bin/cpdsp.bin", rd("src", "out", "dsp", "cpdsp.bin")); w("bin/film.ksh", lf(rd("src", "car", "film.ksh")))
    w("bin/blank25.mp4", blank25())
    for n, f in (("car.mp4", "car.mp4"), ("busy.mp4", "busy.mp4"), ("live.h264", "car.h264")): w("films/" + n, rd("src", "out", "pc", "avcfilms", f))
    os.makedirs(os.path.join(card, "lib"))
    for n, p in PICTURES.items():
        t = os.path.join(out, n + ".png"); aa.picture(t, *p); w("lib/%s.aapic" % n, aa.aapic(t))
    w("README.txt", (README % (v, aa.NOTICE)).replace("\n", "\r\n").encode())
    if "--out" not in sys.argv:
        if os.path.exists(zp): aa.stop(zp + " exists already")
        with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
            for f in aa.files(card, ""):
                if os.path.isfile(f): z.write(f, os.path.relpath(f, out).replace(os.sep, "/"))
        print("zip:", zp)
    print("card:", card)
if __name__ == "__main__": main()
