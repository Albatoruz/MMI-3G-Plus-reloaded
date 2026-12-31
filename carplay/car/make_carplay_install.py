#!/usr/bin/env python3
"""Makes CarPlay's install card and rescue card. Build the programs first (src/build-qnx.sh and the decoder, docs/BUILDING.md), then:
   python make_carplay_install.py VERSION [--out FOLDER]
Result: FOLDER/carplay-install (install-card/, rescue-card/, identity/ and two .bat files that put them on SD cards) and
../test-builds/carplay-install-VERSION.zip. Holds NO Audi file and NO Apple certificate: everyone adds their own two files on their own PC."""
import os, re, sys, zipfile
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__)); CP = os.path.dirname(H)
sys.path.insert(0, CP)
from cardtools import aa, blank25

BLUE, GREEN, AMBER, RED = (0, 180, 255), (90, 214, 140), (245, 165, 36), (229, 32, 46)
# shown by CarPlay itself, and only after the user has opened it in App connect
RUN = {
    "start":   (BLUE,  "CarPlay", "Plug the iPhone into the AMI cable\nand unlock it. Tap Trust if it asks."),
    "connect": (BLUE,  "Connecting the iPhone", "Keep it unlocked.\nThis takes about half a minute."),
    "keys":    (BLUE,  "Getting ready", "Only the first time, up to 5 minutes.\nPlease do not plug in the iPhone yet."),
    "wait":    (BLUE,  "The MMI is still starting", "CarPlay starts in a few minutes.\nPlease do not plug in the iPhone yet."),
    "replug":  (BLUE,  "Trying again", "Unplug the iPhone, wait 5 seconds,\nplug it in again and unlock it."),
    "nophone": (AMBER, "No iPhone found", "Try another cable, then open CarPlay\nin App connect again."),
    "broken":  (AMBER, "The connection was lost", "Unplug the iPhone and open CarPlay\nin App connect again."),
    "failed":  (RED,   "CarPlay is not possible", "The reason is in the diary, see README.txt."),
    "trouble": (AMBER, "Please restart the MMI", "The video did not stop cleanly. Then check\nthe reversing camera before you drive."),
}
CARD = {
    "ok":       (GREEN, "CarPlay is installed", "Take the card out and restart the MMI.\nThen open CarPlay in App connect."),
    "needsapp": (AMBER, "CarPlay is installed", "App connect needs its update before\nCarPlay can be opened. Take the card out."),
    "already":  (BLUE,  "Already installed", "Nothing was changed. Take the card out."),
    "failed":   (RED,   "Not possible", "The reason is in log.txt on the card."),
    "undone":   (GREEN, "CarPlay is removed", "Take the card out and restart the MMI."),
    "restart":  (AMBER, "CarPlay is switched off", "Restart the MMI, then insert this card\nonce more to remove it."),
}
README = """CarPlay for the Audi MMI 3G+ (HN+R, software K0942_4), iPhone by cable: install card and rescue card, %(v)s
%(notice)s

READ THIS FIRST
- IN DEVELOPMENT. CarPlay's picture, the knob and music over Bluetooth have worked in ONE parked car. This install has been tested on a PC only,
  not in a car yet. A moving map is still slow while driving. The reversing camera has not been tested while CarPlay runs.
- You need App connect (our Android Auto project) in a version that has a CarPlay entry. With an older App connect the card installs CarPlay
  and says so, but you cannot open it yet.
- You need YOUR OWN two Apple files, certificate.p7b and identity.pk8. NONE ARE INCLUDED; we cannot give you any or help you find them.
- Install it only if you can recover your MMI yourself. Do not operate it while driving. No warranty.

WHAT IT CHANGES
Only its own folder on the MMI's hard disk (mmi3gplus/carplay) and two small folders in the MMI's storage. No file of Audi's, of Android Auto
or of App connect is changed, and nothing is added to the MMI's start: CarPlay shows nothing until you open it in App connect.
Your two Apple files are copied to the MMI's hard disk. The rescue card removes them again.
Without CarPlay's own sound for now: connect the iPhone to the MMI by Bluetooth too, music goes that way. Android Auto is off while CarPlay runs.

1. MAKE THE CARDS (Windows; two SD cards, FAT32, the install card empty)
   Unpack the whole zip. Put your two files into the folder "identity".
   Double-click MAKE-RESCUE-CARD.bat for the first card: label it and keep it in the car.
   Double-click MAKE-INSTALL-CARD.bat for the second card.
   Without Windows: copy what is IN rescue-card, and what is IN install-card, to the top of a card each; your files go into carplay/mfi on the install card.
2. INSTALL (parked, ignition on, MMI on for 4 minutes, no phone plugged in)
   Insert the install card and wait for the result picture, 3 minutes at most. Take the card out. log.txt on it must end with "RESULT: INSTALLED".
   Restart the MMI and check the reversing camera.
3. USE IT
   Open CarPlay in App connect, then plug in the iPhone and unlock it. The first time it shows "Getting ready" for up to 5 minutes: wait with the cable.
   Hold BACK for a second, or press MENU, for Audi's menu. To end CarPlay, unplug the iPhone.
   If it asks you to restart the MMI, do that and check the reversing camera before you drive.
4. REMOVE IT
   Insert the rescue card and wait 2 minutes. If it says "switched off", restart the MMI and insert it once more. log.txt must end with "UNDONE".
   It works without a picture too. It does not remove App connect or Android Auto: they have their own rescue card.

LOGS
Inside the MMI: /mnt/efs-persist/mmi3gplus-carplay. Inserting the install card again, or the rescue card, copies them to the folder "logs" on the card.
Addresses, serial numbers, e-mail and the iPhone's name are hidden. Send only log.txt and "logs", NEVER the folder carplay or identity.
The iPhone's Trust is kept in mmi3gplus-carplay-trust. It holds keys: do not send it to anyone.

The licences are in the folder "licences".
"""

def lf(p): return aa.rd(p).replace(b"\r\n", b"\n")
def crlf(b): return b.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
def script(name, put):
    b = lf(os.path.join(H, "install", name))
    for k, v in put.items(): b = b.replace(b"@%s@" % k.encode(), v.encode())
    if re.search(rb"@[A-Z]+@", b): aa.stop("placeholder left in " + name)
    return b

def main():
    v = sys.argv[1] if len(sys.argv) > 1 else aa.stop("which version?")
    if not re.fullmatch(r"[a-z0-9.]+", v): aa.stop("odd version")
    own = "--out" in sys.argv; out = sys.argv[sys.argv.index("--out") + 1] if own else os.path.join(H, "out", "install-" + v)
    zp = os.path.join(CP, "test-builds", "carplay-install-%s.zip" % v)
    for x in [out] + ([] if own else [zp]):
        if os.path.exists(x): aa.stop("%s exists already: remove it yourself or choose another version" % x)
    pack = os.path.join(out, "carplay-install"); q = os.path.join(CP, "src", "out", "qnx")
    k = lambda n, b: aa.wr(os.path.join(pack, *n.split("/")), b)
    show_ = os.path.join(q, "cp-show"); show_ = show_ if os.path.isfile(show_) else os.path.join(CP, "iphone-card", "out", "mmi", "iphone-show")

    pay = {}
    for n, p in (("cp-stack", q + "/cp-stack"), ("cp-chip", q + "/cp-chip"), ("cp-dsp", q + "/cp-dsp"), ("cp-show", show_)):
        pay[n] = aa.rd(p)
        if pay[n][:4] != b"\x7fELF" or pay[n][18:20] != b"\x2a\x00": aa.stop(n + " is not a program for the MMI (run src/build-qnx.sh first)")
    if aa.NOTICE.encode() not in pay["cp-stack"]: aa.stop("cp-stack does not carry the notice against resale")
    pay["cpdsp.bin"] = aa.rd(os.path.join(CP, "src", "out", "dsp", "cpdsp.bin")); pay["blank25.mp4"] = blank25()
    common = lf(os.path.join(H, "mmi", "common.sh")); pay["common.sh"] = common
    pay["cp-start.sh"] = script("cp-start.sh", {"VERSION": v}); pay["VERSION"] = (v + "\n").encode()
    pics = {}
    os.makedirs(out)
    for n, p in list(RUN.items()) + [("card-" + n, p) for n, p in CARD.items()]:
        t = os.path.join(out, "picture.png"); aa.picture(t, *p); pics[n] = aa.aapic(t); os.remove(t)
    for n in RUN: pay["lib/%s.aapic" % n] = pics[n]

    put = {"VERSION": v, "COUNT": str(len(pay)), "FILES": " ".join(sorted(pay))}
    readme = (README % {"v": v, "notice": aa.NOTICE}).replace("\n", "\r\n").encode()
    for card, run, used in (("install-card", "install.sh", ("ok", "needsapp", "already", "failed")), ("rescue-card", "undo.sh", ("undone", "restart", "failed"))):
        w = lambda n, b: k(card + "/" + n, b)
        w("copie_scr.sh", aa.autorun(lf(os.path.join(H, "mmi", "launcher.sh")))); w("run.sh", script(run, put)); w("disk.sh", script("disk.sh", {})); w("common.sh", common); w("README.txt", readme)
        w("bin/cp-show", pay["cp-show"])
        for n in used: w("lib/%s.aapic" % n, pics["card-" + n])
    for n, b in pay.items(): k("install-card/files/" + n, b)
    k("install-card/files/manifest.txt", "".join("%s %s\n" % (aa.cksum(b), n) for n, b in sorted(pay.items())).encode())
    k("install-card/carplay/mfi/PUT-YOUR-IDENTITY-HERE.txt", b"Copy your own certificate.p7b and identity.pk8 into this folder.\r\nNever upload them or this card.\r\n")

    k("README.txt", readme); k("identity/PUT-certificate.p7b-AND-identity.pk8-HERE.txt", b"Your own two files go here. They stay on your PC, your SD card and your MMI. Never share them.\r\n")
    ps = lf(os.path.join(H, "pc", "make-carplay-card.ps1")).decode("utf8"); bat = lf(os.path.join(H, "pc", "MAKE-CARPLAY-CARD.bat")).decode("ascii")
    need = '"bin\\cp-stack", "bin\\cpdsp.bin"'
    for kind, files_ in (("install", '"files\\manifest.txt", "files\\cp-stack"'), ("rescue", '"disk.sh"')):
        s = ps
        for a, b in (('$PSScriptRoot "card"', '$PSScriptRoot "%s-card"' % kind), (need, files_), ('"card\\$n is missing', '"%s-card\\$n is missing' % kind), ("a CarPlay test card now", "a CarPlay %s card now" % kind), ("a ready CarPlay test card", "a ready CarPlay %s card" % kind), ('the folder "card"', 'the folder "%s-card"' % kind)):
            if s.count(a) != 1: aa.stop("make-carplay-card.ps1 has changed: %r" % a)
            s = s.replace(a, b)
        if kind == "rescue": s = s.replace("[switch]$NoIdentity)", "[switch]$NoIdentity = $true)")
        k("make-%s-card.ps1" % kind, crlf(s.encode("utf8")))
        if "make-carplay-card.ps1" not in bat: aa.stop("MAKE-CARPLAY-CARD.bat has changed")
        k("MAKE-%s-CARD.bat" % kind.upper(), crlf(bat.replace("make-carplay-card.ps1", "make-%s-card.ps1" % kind).encode("ascii")))
    top = next(d for d in (os.path.join(CP, "work", "branch"), os.path.dirname(CP)) if os.path.isfile(os.path.join(d, "NOTICE.md")))
    for n, p in [(n, os.path.join(top, n)) for n in ("LICENSE.md", "NOTICE.md", "THIRD-PARTY.md")] + [(n + ".txt", os.path.join(CP, "third_party", *p)) for n, p in
            {"libavc": ("libavc", "LICENSE"), "libavc-NOTICE": ("libavc", "NOTICE"), "mbedtls": ("mbedtls-3.6.7", "LICENSE"), "lwip": ("lwip", "COPYING"), "jitterentropy": ("jitterentropy", "LICENSE.bsd")}.items()]:
        k("licences/" + n, aa.rd(p))

    # nothing private or foreign may be in the package
    for f in aa.files(pack, ""):
        if os.path.isfile(f):
            b = aa.rd(f); n = os.path.relpath(f, pack)
            if n.lower().endswith((".p7b", ".pk8", ".key", ".crt", ".jar", ".jxe")) or re.search(rb"-----BEGIN [A-Z ]*(KEY|CERTIFICATE)-----[\r\n]+[A-Za-z0-9+/]{20}|Users[\\/]Admin", b): aa.stop("not allowed in the package: " + n)
    if not own:
        os.makedirs(os.path.dirname(zp), exist_ok=True)
        with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
            for f in aa.files(pack, ""):
                if os.path.isfile(f): z.writestr(zipfile.ZipInfo(os.path.relpath(f, out).replace(os.sep, "/"), (2026, 1, 1, 0, 0, 0)), aa.rd(f), zipfile.ZIP_DEFLATED)
        print("zip:", zp)
    print("cards:", pack)

if __name__ == "__main__": main()
