#!/usr/bin/env python3
"""Makes the read-only iPhone log card. Run build.sh first.   python make_iphone_card.py VERSION [--out FOLDER]
Result: FOLDER/iphone-log-card and ../test-builds/carplay-iphone-log-card-VERSION.zip. Holds no Audi file."""
import os, re, sys, zipfile
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__)); CP = os.path.dirname(H)
sys.path.insert(0, CP)
from cardtools import aa
BLUE, GREEN, AMBER = (0, 180, 255), (90, 214, 140), (245, 165, 36)
PICTURES = {"start": (BLUE, "Plug in the iPhone now", "Unlock it. Tap Trust if it asks.\nLeave it plugged in for 5 minutes,\neven if the iPhone shows an alert."),
            "again": (AMBER, "Unplugged too early", "Plug the iPhone in again and leave it\nin for 5 minutes, even with an alert."),
            "done": (GREEN, "Finished", "Take the card out.\nThe logs are in the folder \"logs\"."),
            "nophone": (AMBER, "No iPhone seen on USB", "The logs are on the card all the same.\nTry another cable and insert the card again.")}
README = """iPhone log card %(v)s for the Audi MMI 3G+ (first step towards CarPlay)
%(notice)s

WHAT IT DOES
It only LOOKS: what the MMI sees when an iPhone is plugged in. There is NO CarPlay on this card yet.
It installs nothing, changes nothing on the MMI and does not restart it. It writes only to this SD card
(plus a few small files in the MMI's memory, deleted at the end and gone at power off in any case).
The first version (test1) has run in one car, an Audi A8 of 2011, without trouble. This one has the same reading steps, spread
over 5 minutes; it has been tested on a PC with a pretend MMI and a pretend iPhone, not in a car yet.

WHAT YOU NEED
- An MMI 3G+ (the one with an SD card slot and Google maps) and an iPhone with a few songs on it.
- The cable from the AMI socket (glovebox or armrest) to the iPhone. Audi sold two kinds:
  the USB cable for the AMI socket (then your normal iPhone cable goes in there), and the old iPod/iPhone cable.
  Have both? Do steps 3 to 6 once with each: the old Audi iPod/iPhone cable is the one we know least about.
  The card makes a new folder every time.

STEPS (parked, ignition on, never while driving)
1. Copy everything in this folder to the top level of an empty SD card (FAT32, up to 32 GB, not write-protected).
2. Switch the MMI on and wait 3 minutes. The iPhone is NOT plugged in yet.
3. Insert the SD card. After about half a minute a picture says "Plug in the iPhone now". It goes away by itself.
   No picture after a minute? Carry on anyway.
4. Unlock the iPhone and plug it into the AMI cable. If it asks "Trust this computer?", tap Trust.
5. On the MMI choose MEDIA, then the iPhone / iPod / AMI as the source, and play a song. If that does not work, that is
   useful too: note what the MMI's screen and the iPhone's screen say, or take photos.
6. LEAVE THE IPHONE PLUGGED IN and unlocked until the picture "Finished" comes, a little over 5 minutes after plugging in, even if it
   says "accessory not supported". Unplugged too early? Plug it in again within 2 minutes: the 5 minutes start again.
   No picture? Wait 10 minutes after plugging in. Then take the card out.

SEND BACK
- The whole folder "logs" as a zip.
- iPhone model and iOS version.
- Which cable, and what you plugged into what.
- Did music play? What did the two screens say?
- Did an iPhone or iPod ever play music through the AMI socket in this car? Which one, with which cable?
- Car, year, and the MMI software version (if you know it).

PRIVACY
Hidden before anything is written: Bluetooth and Wi-Fi addresses, serial numbers, long numbers, e-mail addresses and the
iPhone's name if the MMI's iPod software reports it. The iPhone's USB serial number is never read. Song titles can appear, and if
Android Auto (App connect) is installed its logs can name your phone. They are plain text files: have a look before you send them.

Something odd? Take the card out. Nothing stays behind.
"""
def text(name, put):
    b = aa.rd(os.path.join(H, "mmi", name)).replace(b"\r\n", b"\n")
    for k, v in put.items(): b = b.replace(b"@%s@" % k.encode(), v.encode())
    if re.search(rb"@[A-Z]+@", b): aa.stop("placeholder left in " + name)
    return b
def main():
    v = sys.argv[1] if len(sys.argv) > 1 else aa.stop("which version?")
    if not re.fullmatch(r"[a-z0-9.]+", v): aa.stop("odd version")
    out = sys.argv[sys.argv.index("--out") + 1] if "--out" in sys.argv else os.path.join(H, "out", "card-" + v)
    zp = os.path.join(CP, "test-builds", "carplay-iphone-log-card-%s.zip" % v)
    if os.path.exists(out): aa.stop("%s exists already: remove it yourself or choose another version" % out)
    card = os.path.join(out, "iphone-log-card"); w = lambda n, b: aa.wr(os.path.join(card, *n.split("/")), b)
    w("copie_scr.sh", aa.autorun(text("launcher.sh", {}))); w("run.sh", text("run.sh", {"VERSION": v})); w("common.sh", text("common.sh", {}))
    for n in ("iphone-usb", "iphone-show"):
        b = aa.rd(os.path.join(H, "out", "mmi", n))
        if b[:4] != b"\x7fELF" or b[18:20] != b"\x2a\x00": aa.stop(n + " is not a program for the MMI")
        w("bin/" + n, b)
    os.makedirs(os.path.join(card, "lib"))
    for n, p in PICTURES.items():
        t = os.path.join(out, n + ".png"); aa.picture(t, *p); w("lib/%s.aapic" % n, aa.aapic(t))
    w("README.txt", (README % {"v": v, "notice": aa.NOTICE}).replace("\n", "\r\n").encode())
    if "--out" not in sys.argv:
        if os.path.exists(zp): aa.stop("%s exists already" % zp)
        os.makedirs(os.path.dirname(zp), exist_ok=True)
        with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
            for f in aa.files(card, ""):
                if os.path.isfile(f): z.write(f, os.path.relpath(f, out).replace(os.sep, "/"))
        print("zip:", zp)
    print("card:", card)
if __name__ == "__main__": main()
