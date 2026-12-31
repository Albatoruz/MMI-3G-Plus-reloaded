#!/usr/bin/env python3
"""Makes the CarPlay diagnostic card. Build the SH4 stack first (src/build-qnx.sh), then:
   python make_carplay_card.py VERSION [--out FOLDER]
Result: FOLDER/carplay-test (card/ = what goes on the SD card, MAKE-CARPLAY-CARD.bat = puts it there with the tester's own Apple
files) and ../test-builds/carplay-test-VERSION.zip. Holds NO Audi file and NO Apple certificate."""
import os, re, sys, zipfile
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__)); CP = os.path.dirname(H)
sys.path.insert(0, CP)
from cardtools import aa, blank25

BLUE, GREEN, AMBER = (0, 180, 255), (90, 214, 140), (245, 165, 36)
PICTURES = {
    "start":   (BLUE,  "Starting CarPlay", "Plug the iPhone into the AMI cable\nand unlock it. Tap Trust if it asks.\nTo stop, unplug the iPhone."),
    "done":    (GREEN, "Finished", "Take the card out. Restart the MMI and\ncheck the reversing camera."),
    "trouble": (AMBER, "Finished, with trouble", "Take the card out. Restart the MMI and\ncheck the reversing camera."),
    "replug":  (BLUE,  "Trying again", "Unplug the iPhone, wait 5 seconds,\nplug it in again and unlock it."),
    "wait":    (BLUE,  "The MMI is still starting", "CarPlay starts by itself in a few minutes.\nPlease do not plug in the iPhone yet."),
    "keys":    (BLUE,  "Getting ready", "Only the first time, up to 5 minutes.\nPlease do not plug in the iPhone yet."),
    "nophone": (AMBER, "No iPhone seen", "Try another cable. The logs are\non the card all the same."),
}
README = """CarPlay test build %(v)s for the Audi MMI 3G+ (HN+R, software K0942_4), iPhone by cable
%(notice)s
TEST BUILD, NOT A RELEASE. IN DEVELOPMENT: the CarPlay picture of a real iPhone has been on the screen of a real car, with faults.

WHAT IT DOES
Insert the card and CarPlay starts by itself: the iPhone is switched to CarPlay, pairs with the car, and its live picture is shown
through our own decoder on the MMI's video chip. If something on the way fails, the log says where.
NOT there yet: CarPlay's own sound. The card tells the iPhone that this car has none, so music goes on over the car's Bluetooth:
connect the iPhone to the MMI by Bluetooth as well and choose it as the source. Calls, Siri and spoken directions are not tested.
The MMI's knob and buttons work only if App Connect (our Android Auto project) is installed; this is new and not tested in a car yet.
While CarPlay is in front, App Connect keeps the keys from Audi's menu; hold BACK for a second, or press MENU, and Audi's menu is back.
Android Auto itself does not run from then on until you restart the MMI. Nothing of it is changed.
Nothing is installed; only a small diary stays in the MMI (see below). It stops Audi's iPod driver and changes the video chip's memory; a restart of the MMI undoes both.
On other software versions than K0942_4 the connection is tested, but no picture is shown.

YOU NEED
- your own two Apple files, certificate.p7b and identity.pk8. None are included; we cannot give you any or help you find them.
  Never share them.
- an empty SD card, FAT32, not write-protected; an iPhone; a cable that carries data to the AMI port

MAKE THE CARD (Windows)
1. Unpack the whole zip. Put your two files into the folder "identity".
2. Double-click MAKE-CARPLAY-CARD.bat and type the letter of the SD card. Wait for the green "DONE", then eject the card.
Without Windows: copy everything in the folder "card" to the top of the SD card, and your two files into carplay/mfi on it.

IN THE CAR (parked, ignition on, better with a charger; never while driving)
1. No Android phone plugged in, its Bluetooth off: Android Auto uses the same video chip.
2. Switch the MMI on. The iPhone is not plugged in yet, also not left in from the run before.
3. Insert the card. The card waits until the MMI has been on for 4 minutes: leave it alone until then.
   The first time it then shows "Getting ready" for up to 5 minutes. When "Starting CarPlay" shows, unlock the iPhone and plug it into the AMI cable. You have 6 minutes for that.
   Tap Trust and allow CarPlay if it asks. Keep it unlocked.
   If the screen says "Trying again", unplug the iPhone, wait 5 seconds and plug it in again. Do not use reverse, the camera or App Connect.
4. CarPlay runs for up to 15 minutes. To stop earlier, unplug the iPhone. LEAVE THE CARD IN until "Finished" appears.
   Then take it out. If the MMI hangs or restarts: what happened until then is on the card, send it all the same.
5. RESTART THE MMI AND CHECK THE REVERSING CAMERA BEFORE YOU DRIVE.

SEND BACK
- the whole folder "logs", NOT the carplay folder with your files. In it, for each run:
    RESULT.txt    how far it got, iPhone model and iOS version       stack.txt   every step of CarPlay with its time, and why one failed
    log.txt       what the card did                                  1-, 2-, 3-  what the MMI itself said before, during and at the end
    mmi-*         the diary kept inside the MMI, before and after this run
    appconnect-*  Android Auto's own log, if it is installed
- which cable, what both screens showed; a short video of the picture if there is one

THE LOGS INSIDE THE MMI: /mnt/efs-persist/mmi3gplus-carplay, normally well under 1 MB. They survive a restart, a crash and a card taken out early.
    diary.log   the steps reached, one line each        last.log   the end of the last CarPlay log
    last-run, older-run   all log files of the last two runs
The iPhone's Trust is kept in a second folder, mmi3gplus-carplay-trust, so you tap Trust only once. It holds keys: do not send it to anyone.
The next card run copies diary.log and last.log to the card. To remove everything: put an empty file named no-diary beside run.sh on the
card and run the card once more.

STARTING IT OVER SSH, WITHOUT A CARD (only if you know SSH)
Copy everything in the folder "card", with your two files in carplay/mfi, to /fs/tmpfs/carplay-card, then:
    ksh /fs/tmpfs/carplay-card/run.sh /fs/tmpfs/carplay-card
Nothing is printed; it goes on if the connection drops. The logs folder there is wiped by a restart: after the restart fetch the folder
/mnt/efs-persist/mmi3gplus-carplay instead. The restart also wipes your two Apple files from the memory.
Do not use the original test4 or older over SSH: they empty /fs/tmpfs, and with it your SSH and the logs.

PRIVACY: addresses, serial numbers, e-mail and the iPhone's name are hidden before anything is written. Have a look before you send it.
No warranty. The licences are in the folder "licences".
"""

def text(name, put):
    b = aa.rd(os.path.join(H, "mmi", name)).replace(b"\r\n", b"\n")
    for k, v in put.items():
        b = b.replace(b"@%s@" % k.encode(), v.encode())
    if re.search(rb"@[A-Z]+@", b):
        aa.stop("placeholder left in " + name)
    return b

def main():
    v = sys.argv[1] if len(sys.argv) > 1 else aa.stop("which version?")
    if not re.fullmatch(r"[a-z0-9.]+", v):
        aa.stop("odd version")
    out = sys.argv[sys.argv.index("--out") + 1] if "--out" in sys.argv else os.path.join(H, "out", "card-" + v)
    zp = os.path.join(CP, "test-builds", "carplay-test-%s.zip" % v)
    if os.path.exists(out):
        aa.stop("%s exists already: remove it yourself or choose another version" % out)
    pack = os.path.join(out, "carplay-test"); card = os.path.join(pack, "card")
    w = lambda n, b: aa.wr(os.path.join(card, *n.split("/")), b)

    w("copie_scr.sh", aa.autorun(text("launcher.sh", {})))
    w("run.sh", text("run.sh", {"VERSION": v}))
    w("common.sh", text("common.sh", {}))
    q = os.path.join(CP, "src", "out", "qnx")
    for n, p in (("cp-stack", q + "/cp-stack"), ("cp-chip", q + "/cp-chip"), ("cp-dsp", q + "/cp-dsp"), ("cp-show", os.path.join(CP, "iphone-card", "out", "mmi", "iphone-show")), ("cp-usb", os.path.join(CP, "iphone-card", "out", "mmi", "iphone-usb"))):
        b = aa.rd(p)
        if b[:4] != b"\x7fELF" or b[18:20] != b"\x2a\x00":
            aa.stop(n + " is not a program for the MMI (run src/build-qnx.sh first)")
        w("bin/" + n, b)
    w("bin/cpdsp.bin", aa.rd(os.path.join(CP, "src", "out", "dsp", "cpdsp.bin")))
    w("bin/blank25.mp4", blank25())
    os.makedirs(os.path.join(card, "lib"))
    for n, p in PICTURES.items():
        t = os.path.join(out, n + ".png"); aa.picture(t, *p); w("lib/%s.aapic" % n, aa.aapic(t))
    # a placeholder so the owner sees where their identity goes; NO certificate is ever bundled.
    w("carplay/mfi/PUT-YOUR-IDENTITY-HERE.txt",
      b"Copy your own certificate.p7b and identity.pk8 into this folder before running.\r\n"
      b"They stay on this card only. Never upload them or this card.\r\n")
    readme = (README % {"v": v, "notice": aa.NOTICE}).replace("\n", "\r\n").encode(); w("README.txt", readme)
    k = lambda n, b: aa.wr(os.path.join(pack, *n.split("/")), b); k("README.txt", readme)
    for n in ("MAKE-CARPLAY-CARD.bat", "make-carplay-card.ps1"):
        k(n, aa.rd(os.path.join(H, "pc", n)).replace(b"\r\n", b"\n").replace(b"\n", b"\r\n"))
    k("identity/PUT-certificate.p7b-AND-identity.pk8-HERE.txt", b"Your own two files go here. They stay on your PC and your SD card. Never share them.\r\n")
    top = next(d for d in (os.path.join(CP, "work", "branch"), os.path.dirname(CP)) if os.path.isfile(os.path.join(d, "NOTICE.md")))
    for n, p in [(n, os.path.join(top, n)) for n in ("LICENSE.md", "NOTICE.md", "THIRD-PARTY.md")] + [(n + ".txt", os.path.join(CP, "third_party", *p)) for n, p in
            {"libavc": ("libavc", "LICENSE"), "libavc-NOTICE": ("libavc", "NOTICE"), "mbedtls": ("mbedtls-3.6.7", "LICENSE"), "lwip": ("lwip", "COPYING"), "jitterentropy": ("jitterentropy", "LICENSE.bsd")}.items()]:
        k("licences/" + n, aa.rd(p))

    if "--out" not in sys.argv:
        if os.path.exists(zp):
            aa.stop("%s exists already" % zp)
        os.makedirs(os.path.dirname(zp), exist_ok=True)
        with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
            for f in aa.files(pack, ""):
                if os.path.isfile(f):
                    z.write(f, os.path.relpath(f, out).replace(os.sep, "/"))
        print("zip:", zp)
    print("card:", card)

if __name__ == "__main__":
    main()
