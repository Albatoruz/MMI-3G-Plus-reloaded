#!/usr/bin/env python3
"""App connect for Audi's own menu, made on your PC from YOUR OWN MMI update files. Never share the result: it holds Audi's software.

  python make_card.py --firmware FOLDER --program FOLDER --cert FOLDER [--out FOLDER]

--firmware  your unpacked MMI update (the folder with metainfo2.txt and MU9411, or its MU folder of another number)
--program   the built Android Auto program: aa-hu, aa-chip, aa-sound, aa-mic, lmshow, aakeys, aa-bt, blank25.mp4, pages.bin
--cert      your own head unit certificate: hu.crt and hu.key
--rescue    only the rescue card: needs nothing else, holds no Audi files
--check     only look whether this software version would work; makes no card
Needs Python 3 with Pillow, JDK 8 and ASM 9 (asm, asm-tree, asm-analysis, asm-util): see docs/TESTERS.md.
"""
import argparse, glob, hashlib, io, os, re, shutil, struct, subprocess, sys, tempfile, zipfile
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__)); TOP = os.path.dirname(H); JAVA_DIR = os.path.join(TOP, "java")
OURS = "org/mmi3gplus/"; BUNDLE = 90
# Software we have really looked at. key = SHA-256 of lsd.jxe, start = cksum of lsd.sh, menu = cksum of lsd.jxe
KNOWN = {"b53b562f17a783b3065c71119e81e25cce1a8e0b47b67e8395e972ff59beefe5": dict(name="HN+R K0942", start="3702683410 3682", menu="518341705 28149423", classes=15)}

def stop(msg): print("\nSTOPPED:", msg); sys.exit(1)
def step(msg): print("\n==", msg, flush=True)
def rd(p):
    with open(p, "rb") as f: return f.read()
def wr(p, b):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as f: f.write(b)
def files(d, end): return sorted(glob.glob(os.path.join(glob.escape(d), "**", "*" + end), recursive=True))
def run(cmd, what, **kw):
    if subprocess.call(cmd, **kw) != 0: stop(what)

def _table():
    t = []
    for i in range(256):
        c = i << 24
        for _ in range(8): c = (c << 1 ^ 0x04C11DB7 if c & 0x80000000 else c << 1) & 0xFFFFFFFF
        t.append(c)
    return t
TABLE = _table()
def cksum(b):
    """The MMI's "cksum": "number size"."""
    c = 0; n = len(b)
    for x in b: c = (c << 8 & 0xFFFFFFFF) ^ TABLE[c >> 24 ^ x]
    k = n
    while k: c = (c << 8 & 0xFFFFFFFF) ^ TABLE[c >> 24 ^ k & 0xFF]; k >>= 8
    return "%d %d" % (~c & 0xFFFFFFFF, n)

def autorun(data):
    """The MMI only runs a card script whose bytes are mixed with this number row (its own rule, the same both ways)."""
    def nxt(x):
        r = (x >> 1 | (x & 1) << 31) & 0xFFFFFFFF; r3 = (r + (r >> 16 & 0xFF)) & 0xFFFFFFFF
        return (r3 - ((r3 >> 8 & 0xFF) << 16)) & 0xFFFFFFFF
    s = nxt(0x1BE3AC); out = bytearray()
    for b in data: out.append(b ^ s & 0xFF); s = nxt(s)
    return bytes(out)

# ---- the tester's own files

def from_firmware(folder, tmp):
    """lsd.jxe (menu software), lsd.sh (its start file) and showScreen out of the update."""
    sys.path.insert(0, os.path.join(H, "convert"))
    from pcmexplorer.efs import EfsImage
    from pcmexplorer.firmware import FirmwareImage
    # MU9411 here; other updates number it differently (a tester's HN+_EU_AU3G_K0942_3): the one MU folder with the menu software's parts
    mus = [d for d in sorted(glob.glob(os.path.join(glob.escape(folder), "MU*"))) if os.path.isdir(os.path.join(d, "ifs-root")) and os.path.isdir(os.path.join(d, "efs-system"))]
    mu = os.path.join(folder, "MU9411") if os.path.isdir(os.path.join(folder, "MU9411")) else mus[0] if len(mus) == 1 else None
    if not mu: stop(("no MU folder with ifs-root and efs-system in %s: choose the folder that holds metainfo2.txt" % folder) if not mus else
                    "more than one MU folder in %s (%s): tell us which one your MMI uses" % (folder, ", ".join(os.path.basename(d) for d in mus)))
    if os.path.basename(mu) != "MU9411": print("  using %s (not MU9411)" % os.path.basename(mu))
    want = {"lsd.jxe": ("ifs-root", FirmwareImage), "lsd.sh": ("efs-system", EfsImage)}; got = {}
    for name, (part, kind) in want.items():
        for img in sorted(glob.glob(os.path.join(glob.escape(mu), part, "*", "default", part + ".?fs"))):
            fw = kind(img)
            hit = [e for p, e in fw.entries() if p.endswith("/lsd/" + name)]
            if hit:
                got[name] = os.path.join(tmp, name); wr(got[name], fw.read_file(hit[0])); print("  %s: %d bytes from %s" % (name, os.path.getsize(got[name]), os.path.relpath(img, folder))); break
        else: stop("no %s in the update's %s" % (name, part))
    s = os.path.join(mu, "tools", "showScreen")
    return got["lsd.jxe"], got["lsd.sh"], s if os.path.isfile(s) else None

# ---- checks against the MMI's own class list

def classes_on_mmi(jxe):
    rom = zipfile.ZipFile(jxe).read("rom.classes")
    rel = lambda p: p + struct.unpack_from("<i", rom, p)[0]
    n = struct.unpack_from("<I", rom, 12)[0]; toc = rel(20); out = set()
    for i in range(n):
        p = rel(toc + i * 8); k = struct.unpack_from("<H", rom, p)[0]; out.add(rom[p + 2:p + 2 + k].decode("utf8", "replace"))
    return out

def used_classes(data):
    pos, i, n, t, c = 10, 1, struct.unpack_from(">H", data, 8)[0], {}, []
    while i < n:
        k = data[pos]
        if k == 1: l = struct.unpack_from(">H", data, pos + 1)[0]; t[i] = data[pos + 3:pos + 3 + l].decode("utf8", "replace"); pos += 3 + l
        elif k in (7, 8):
            if k == 7: c.append(struct.unpack_from(">H", data, pos + 1)[0])
            pos += 3
        elif k in (5, 6): pos += 9; i += 1
        else: pos += 5
        i += 1
    out = set()
    for x in c:
        s = t[x].lstrip("[")
        if t[x].startswith("["): s = s[1:-1] if s.startswith("L") else ""
        if s: out.add(s)
    return out

def bundles(jxe, info):
    text = zipfile.ZipFile(jxe).read("resources/bundles.properties").decode("latin-1").replace("\r\n", "\n")
    old = re.findall(r"^Bundle\.Startup\.Autostart=[0-9,]+\n", text, re.M); old = old[0] if len(old) == 1 else ""
    if not old or "Bundle.Name.%d=" % BUNDLE in text: stop("Audi's list of menu parts is different")
    text = text.replace(old, old[:-1] + ",%d\n" % BUNDLE).rstrip("\n")
    return (text + "\n# App connect\nBundle.Name.%d=AppConnect\nBundle.Activator.%d=org.mmi3gplus.appconnect.Start\n" % (BUNDLE, BUNDLE)).encode("latin-1")

def build_jar(a, jxe, info, tmp):
    javac, java = (os.path.join(a.jdk, "bin", x + (".exe" if os.name == "nt" else "")) for x in ("javac", "java")); rt = os.path.join(a.jdk, "jre", "lib", "rt.jar")
    if not (os.path.isfile(javac) and os.path.isfile(rt)): stop("JDK 8 not found in '%s' (--jdk; newer Java versions cannot do this)" % a.jdk)
    asm = [next(iter(sorted(glob.glob(os.path.join(glob.escape(a.asm), n + "-9*.jar")))), None) for n in ("asm", "asm-tree", "asm-analysis", "asm-util")]
    if None in asm: stop("the four ASM 9 files are not in %s (--asm)" % a.asm)
    j = os.pathsep.join; d = {n: os.path.join(tmp, n) for n in ("tools", "stubs", "classes", "patched")}
    for x in d.values(): os.makedirs(x)
    raw, lsd = os.path.join(tmp, "lsd-raw.jar"), os.path.join(tmp, "lsd.jar")
    step("Converting Audi's menu software for the PC (about a minute)")
    run([sys.executable, os.path.join(H, "convert", "jxe2jar", "JXE2JAR.py"), jxe, raw], "the menu software could not be converted")
    run([javac, "-nowarn", "-encoding", "UTF-8", "-cp", j(asm), "-d", d["tools"]] + files(os.path.join(H, "convert", "org"), ".java") + files(os.path.join(JAVA_DIR, "patcher"), ".java"), "our tools did not compile")
    tools = j(asm + [d["tools"]])
    run([java, "-cp", tools, "org.mmi3gplus.patcher.FixFloatConstants", raw, lsd], "the converted software could not be repaired")
    run([java, "-cp", tools, "org.mmi3gplus.patcher.VerifyJar", lsd], "the converted software is damaged")
    step("Adding App connect")
    run([javac, "-nowarn", "-source", "8", "-target", "8", "-Xlint:-options", "-d", d["stubs"]] + files(os.path.join(H, "java", "stubs"), ".java"), "stand-ins did not compile")
    run([javac, "-nowarn", "-source", "1.4", "-target", "1.4", "-Xlint:-options", "-encoding", "UTF-8", "-bootclasspath", j([lsd, rt]), "-cp", d["stubs"], "-d", d["classes"]]
        + files(os.path.join(JAVA_DIR, "src"), ".java") + files(os.path.join(H, "java", "start"), ".java"), "App connect does not fit this software")
    run([java, "-cp", tools, "AppConnectPatcher", lsd, d["patched"]], "Audi's menu is built differently in this software")
    there = classes_on_mmi(jxe); ours = {}
    for base in (d["classes"], d["patched"]):
        for f in files(base, ".class"):
            n = os.path.relpath(f, base).replace(os.sep, "/"); data = rd(f); ours[n] = data
            if struct.unpack_from(">H", data, 6)[0] != 48: stop(n + " is not Java 1.4")
            miss = sorted(c for c in used_classes(data) if c not in there and not c.startswith(OURS))
            if miss: stop("%s needs classes the MMI does not have: %s" % (n, ", ".join(miss)))
    patched = [n for n in ours if not n.startswith(OURS)]
    if len(patched) != info["classes"]: stop("%d of Audi's classes were changed, expected %d" % (len(patched), info["classes"]))
    jar = os.path.join(tmp, "mmi3gplus.jar")
    with zipfile.ZipFile(jar, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr(zipfile.ZipInfo("META-INF/MANIFEST.MF", (2026, 1, 1, 0, 0, 0)), "Manifest-Version: 1.0\r\n\r\n")
        for n in sorted(ours): z.writestr(zipfile.ZipInfo(n, (2026, 1, 1, 0, 0, 0)), ours[n], zipfile.ZIP_DEFLATED)
    step("Loading every changed class in a strict Java machine")
    run([java, "-Xverify:all", "-Dstubs=" + d["stubs"], "-cp", tools, "org.mmi3gplus.patcher.StrictLoad", jar, lsd, os.path.join(tmp, "strict-load.txt"), "--init"]
        + [n[:-6].replace("/", ".") for n in sorted(ours) if "$" not in n], "a changed class is not valid: this would be a black screen in the car")
    return jar

# ---- the cards

# Against resale. Users asked for this protection: do not remove, hide or weaken it, see NOTICE.md and AGENTS.md. test/notice_test.py checks it.
NOTICE = "If you bought this software, you have been scammed. It is non-commercial and free for everyone."
PICTURES = {"ok": ((90, 214, 140), "App connect installed", "Take the card out and restart the MMI."), "already": ((0, 180, 255), "Already installed", "Nothing was changed. Take the card out."),
    "off": ((245, 165, 36), "App connect is switched off", "To switch it on, take the card out\nand insert it once more."), "failed": ((229, 32, 46), "Not possible", "The reason is in log.txt on the card."),
    "stopped": ((229, 32, 46), "Install stopped", "Audi's own menu stays in charge.\nThe reason is in log.txt on the card."), "undone": ((90, 214, 140), "Audi's own menu start is back", "Take the card out and restart the MMI.")}
def picture(path, colour, title, text):
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new("RGBA", (800, 480), (10, 13, 17, 255)); d = ImageDraw.Draw(im); d.rectangle((0, 0, 800, 8), fill=colour)
    d.text((80, 150), title, font=ImageFont.load_default(44), fill=colour); d.multiline_text((80, 230), text, font=ImageFont.load_default(28), fill=(230, 234, 238), spacing=12)
    d.text((400, 440), NOTICE, font=ImageFont.load_default(17), fill=(201, 182, 255), anchor="mm"); im.save(path)

def script(name, put):
    b = rd(os.path.join(H, "mmi", name)).replace(b"\r\n", b"\n")
    for k, v in put.items(): b = b.replace(b"@%s@" % k.encode(), v.encode())
    if re.search(rb"@[A-Z]+@", b): stop("placeholder left in " + name)
    return b

def aapic(png):
    """the picture for our own aa-show: "AAP2", 256 colours, then count + colour"""
    from PIL import Image
    im = Image.open(png).convert("RGB").quantize(256); pal = (im.getpalette() + [0] * 768)[:768]; px = im.tobytes(); o = bytearray(b"AAP2"); p = 0
    for i in range(256): o += struct.pack("<I", 0xff000000 | pal[3 * i] << 16 | pal[3 * i + 1] << 8 | pal[3 * i + 2])
    while p < len(px):
        n = 1
        while n < 255 and p + n < len(px) and px[p + n] == px[p]: n += 1
        o += bytes((n, px[p])); p += n
    return bytes(o)

MADE = ("flash/mmi3gplus.jar", "flash/bundles.properties")     # on a public card: not there, the MMI puts them together itself
def card(folder, run_sh, put, payload, show, pics, own_show=None):
    for n, b in payload.items():
        if not (own_show and n in MADE): wr(os.path.join(folder, "files", n), b)
    if payload: wr(os.path.join(folder, "files", "manifest.txt"), "".join("%s %s\n" % (cksum(b), n) for n, b in sorted(payload.items())).encode())
    wr(os.path.join(folder, "copie_scr.sh"), autorun(script("launcher.sh", {}))); wr(os.path.join(folder, "run.sh"), script(run_sh, put)); wr(os.path.join(folder, "common.sh"), script("common.sh", put))
    if show:
        wr(os.path.join(folder, "bin", "showScreen"), rd(show)); os.makedirs(os.path.join(folder, "lib"))
        for p in pics: picture(os.path.join(folder, "lib", p + ".png"), *PICTURES[p])
    if own_show:
        wr(os.path.join(folder, "bin", "aa-show"), own_show); os.makedirs(os.path.join(folder, "lib"))
        for p in pics: t = os.path.join(folder, "lib", p); picture(t + ".png", *PICTURES[p]); wr(t + ".aapic", aapic(t + ".png")); os.remove(t + ".png")

RESCUE = """App connect rescue card (Beta) for the Audi MMI 3G+, made for %s
%s

It puts Audi's own menu start file back and removes App connect. It holds no Audi files: it uses the copy that the
install card left on the MMI and checks it first. The rescue-card folder on your own install card gets one more copy of
your MMI's start file during the install. That file belongs to Audi: do not share the folder after that. It works while the screen is black.

1. Windows: double-click MAKE-RESCUE-CARD.bat and choose the SD card (FAT32). It deletes nothing. The install card itself can be used too.
   Mac or Linux: copy everything in this folder to the top level of an empty FAT32 card. Keep the card in the car.
2. Switch the MMI on, wait 3 minutes, insert the card, wait 2 more minutes. There is no picture on the screen.
3. Take the card out and restart the MMI. log.txt on the card must end with "RESULT: UNDONE".
   "SWITCHED OFF ONLY" = every copy on the MMI is damaged: use the rescue-card folder of your own install card, it has one.

It also works with another software version if App connect was installed there with one of our cards.
Only for App connect that was installed with the cards from this project. Tested on a PC only, never in a car.
"""
def rescue(out, info, name="rescue-card"):
    """Can be given to others: only our own scripts."""
    f = os.path.join(out, name); card(f, "undo.sh", {"STOCK": info["start"]}, {}, None, ())
    for n in ("MAKE-RESCUE-CARD.bat", "make-rescue-card.ps1"): wr(os.path.join(f, n), rd(os.path.join(H, "pc", n)).replace(b"\r\n", b"\n").replace(b"\n", b"\r\n"))
    wr(os.path.join(f, "README.txt"), (RESCUE % (info["name"], NOTICE)).replace("\n", "\r\n").encode())

PUBLIC = """App connect install card (BETA): Android Auto on the Audi MMI 3G+
%s

READ THIS FIRST
- You need YOUR OWN Android Auto head unit certificate (hu.crt and hu.key). NONE IS INCLUDED. Without it this card changes nothing.
- This changes the software that starts your MMI's menu. If something goes wrong the screen can stay black.
- Install it ONLY if you are 100 %% sure that you can recover your MMI yourself. Make the rescue card before you start.
- Tested in ONE car: Audi A8 D4, software HN+R_EU_AU_K0942_4. A full install with this card has not been done in a car yet.
- It looks at the menu software itself, not at the version name. If yours is different it changes nothing and says so;
  then make a card from your own update files on a PC (docs/TESTERS.md in the project).
- Android Auto gets its driving restrictions while the car moves, but do not operate it while driving. No warranty.

1. Copy everything in this folder to the top level of an empty FAT32 card.
2. Put YOUR OWN Android Auto head unit certificate into the folder "certificate": hu.crt and hu.key (PEM).
   None is included and we cannot give you one. Never share a card that has yours on it.
3. Make the rescue card from the folder "rescue-card" (README.txt there) and keep it in the car.
4. Park, ignition on, wait 3 minutes. Insert the card, wait for the result picture or 3 minutes.
5. Take the card out, look at log.txt: it must end with "RESULT: INSTALLED". Restart the MMI, leave it on for a minute.
6. Parked: check the reversing camera first, then plug the phone in and choose "App connect" in the main menu.

No Audi files are on this card: the MMI puts the changed menu files together from its own software.
Off again: the rescue card. Black screen: wait 2 minutes and restart, the 4th start is Audi's own by itself, or use the rescue card.
"""
def public_card(a, info, put, pay, jxe):
    """No Audi file and no certificate: the MMI makes the menu files itself (patch/delta.py, native/aamake.c)."""
    sys.path.insert(0, os.path.join(H, "patch")); import delta
    src = rd(jxe); jar = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(pay[MADE[0]])) as z, zipfile.ZipFile(jar, "w", zipfile.ZIP_STORED) as w:      # stored: only so can the pieces be found in Audi's file
        for i in z.infolist(): w.writestr(zipfile.ZipInfo(i.filename, (2026, 1, 1, 0, 0, 0)), z.read(i))
    pay = {n: b for n, b in pay.items() if not n.startswith("program/certs/")}; pay[MADE[0]] = jar.getvalue()
    want = {n: pay[n] for n in MADE}; patch, mine, changed, own = delta.make(src, want)
    if delta.apply(src, patch) != want: stop("the differences do not give the same files")
    # our own longer texts (checked one by one): everything else of 12 letters or more could be Audi's and must not be on the card
    ours = {b"Android Auto", b"/fs/tmpfs/aa/rgi.txt", b"plus/aa-pad-mode", b"ld in Apple Ca", b" app=carplay"}   # the last two: our held-BACK note and CarPlay's status marker   # the last: the end of our own setting path /mnt/efs-persist/mmi3gplus/aa-pad-mode
    text = [x for x in re.findall(rb"[ -~]{12,}", own) if b"mmi3gplus" not in x and x not in ours]
    if text: stop("text that is not ours would be on the public card: %r" % text[:3])
    print("  differences: %d bytes, %d of our own, %d changed, for files of %d bytes" % (len(patch), mine, changed, sum(map(len, want.values()))))
    f = os.path.join(a.public, "install-card"); put = dict(put, COUNT=str(len(pay)))
    card(f, "install.sh", put, pay, None, ("ok", "already", "off", "failed", "stopped"), rd(os.path.join(a.program, "aa-show")))
    wr(os.path.join(f, "files", "menu.aap"), patch); wr(os.path.join(f, "bin", "aamake"), rd(os.path.join(a.program, "aamake")))
    wr(os.path.join(f, "certificate", "PUT-hu.crt-AND-hu.key-HERE.txt"), b"Your own Android Auto head unit certificate: hu.crt and hu.key (PEM). Never share them.\r\n")
    wr(os.path.join(f, "README.txt"), (PUBLIC % NOTICE).replace("\n", "\r\n").encode()); rescue(f, info)

def main():
    jdks = [os.environ.get("JAVA_HOME", "")] + sorted(glob.glob(r"C:\Program Files\Eclipse Adoptium\jdk-8*"), reverse=True); dl = os.path.join(H, "downloads")
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--firmware"); ap.add_argument("--rescue", action="store_true"); ap.add_argument("--program", default=os.path.join(TOP, "native", "out", "qnx")); ap.add_argument("--cert"); ap.add_argument("--check", action="store_true"); ap.add_argument("--public", metavar="FOLDER", help="also a card without Audi files and certificate, for others")
    ap.add_argument("--out", default=os.path.join(H, "cards")); ap.add_argument("--jdk", default=next((x for x in jdks if x and os.path.isfile(os.path.join(x, "jre", "lib", "rt.jar"))), ""))
    ap.add_argument("--asm", default=os.path.join(dl, "asm")); a = ap.parse_args()
    if a.rescue:
        if os.path.exists(a.out): stop("%s exists already: choose another --out or remove it yourself" % a.out)
        rescue(a.out, next(iter(KNOWN.values()))); print("DONE:", os.path.join(a.out, "rescue-card")); return
    if not a.firmware: stop("--firmware is missing")
    prog = {}
    if not a.check:
        for n in ("aa-hu", "aa-chip", "aa-sound", "aa-mic", "lmshow", "aakeys", "aa-bt", "blank25.mp4", "pages.bin"):
            p = next((q for q in (os.path.join(a.program, n), os.path.join(os.path.dirname(os.path.abspath(a.program)), n)) if os.path.isfile(q)), None)
            if not p: stop("%s is missing in %s (--program)" % (n, a.program))
            prog["program/" + n] = rd(p)
            if n not in ("pages.bin", "blank25.mp4") and prog["program/" + n][:4] != b"\x7fELF": stop(n + " is not a program for the MMI")
        if NOTICE.encode() not in prog["program/aa-hu"]: stop("aa-hu does not carry the notice against resale: get it from the official project")
        for n in ("hu.crt", "hu.key"):
            p = os.path.join(a.cert or "", n)
            if not a.cert or not os.path.isfile(p): stop("%s is missing: --cert needs your own head unit certificate" % n)
            prog["program/certs/jvc/" + n] = rd(p)
        for x in (a.out, a.public):
            if x and os.path.exists(x): stop("%s exists already: choose another folder or remove it yourself" % x)
    with tempfile.TemporaryDirectory(prefix="appconnect-") as tmp:
        step("Reading your update files"); jxe, lsdsh, show = from_firmware(a.firmware, tmp)
        sha = hashlib.sha256(rd(jxe)).hexdigest(); info = KNOWN.get(sha)
        if info: print("  known software:", info["name"])
        else:
            info = dict(name="another software version, menu " + sha[:12], start=cksum(rd(lsdsh)), menu=cksum(rd(jxe)), classes=15)
            print("\n  *** THIS SOFTWARE VERSION HAS NEVER BEEN TRIED IN A CAR. It may not work, and the menu may stay black.\n  *** Install it only if you are 100 % sure that you can recover your MMI yourself.\n  menu SHA-256", sha)
        if cksum(rd(lsdsh)) != info["start"]: stop("the update's start file is not the expected one")
        t = rd(lsdsh).decode("latin-1").replace("\r\n", "\n")
        for x in ("BOOTCLASSPATH=-Xbootclasspath\n", "MODULAR=no\n", "de.dreisoft.lsd.LSD &\n"):
            if x not in t: stop("the menu's start file is built differently in this software: no line with " + x.strip())
        jar = build_jar(a, jxe, info, tmp); blist = bundles(jxe, info)
        if a.check: print("\nCHECK OK for %s software: the changes fit. "
              "That is no proof that it works in a car." % info["name"]); return
        step("Making the cards"); icons = os.path.join(tmp, "icons"); os.makedirs(icons)
        run([sys.executable, os.path.join(JAVA_DIR, "make_icons.py"), icons], "the icon could not be drawn (is Pillow installed?)")
        start = rd(os.path.join(TOP, "car", "install-src", "aa-start.sh")).replace(b"\r\n", b"\n")
        put = {"STOCK": info["start"], "MENU": info["menu"], "TRAINNAME": info["name"]}
        pay = dict(prog, **{"program/aa-start.sh": start, "flash/bin/aa-start.sh": start, "flash/mmi3gplus.jar": rd(jar), "flash/bundles.properties": blist, "wrapper.sh": script("wrapper.sh", put)})
        for i in "123": pay["flash/appconnect/icon-%s.png" % i] = rd(os.path.join(icons, "icon-%s.png" % i))
        # Media > Source: our own icon, after Audi's last media picture (28214); AppConnect.SOURCE_ICONS uses these numbers
        srcicons = os.path.join(tmp, "source-icon"); os.makedirs(srcicons)
        run([sys.executable, os.path.join(JAVA_DIR, "make_source_icon.py"), srcicons], "the source icon could not be drawn (is Pillow installed?)")
        for i, n in zip("123", ("28215", "28216", "28217")): pay["images/HMIMediaD4/%s.png" % n] = rd(os.path.join(srcicons, "icon-%s.png" % i))
        put["COUNT"] = str(len(pay))
        card(os.path.join(a.out, "install-card"), "install.sh", put, pay, show, ("ok", "already", "off", "failed", "stopped"))
        card(os.path.join(a.out, "undo-card"), "undo.sh", put, {}, show, ("undone", "failed"))
        wr(os.path.join(a.out, "undo-card", "audi-backup", "lsd.sh"), rd(lsdsh)); rescue(a.out, info); rescue(os.path.join(a.out, "install-card"), info)
        if a.public: public_card(a, info, put, pay, jxe)
    print("\nDONE: %s\n  install-card  copy what is IN it to an empty FAT32 SD card\n  undo-card     the same for a second card: keep it in the car\nThese cards hold Audi's software and your certificate: only for your own MMI, do not share them." % a.out)

if __name__ == "__main__": main()
