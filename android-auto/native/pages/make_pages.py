"""App-Connect pages (800x480) drawn on the PC and packed for aa-hu.

    python make_pages.py            -> ../out/pages.bin, previews in aa-carplay/work/pages/

pages.bin (little endian): "AAPG", u32 count, count x u32 offset; page = 256 x u32 ARGB, then runs {u8 length, u8 colour}.
Order must match enum PG_* in fbscreen.h.
"""
import os, struct, subprocess, time
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); AA = os.path.abspath(os.path.join(HERE, "..", ".."))
WORK = os.path.join(AA, "work", "pages"); OUT = os.path.join(AA, "native", "out", "pages.bin")
EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
BLUE, GREEN = "#2EA3F2", "#3DDC5A"          # Android Auto's side blue, Apple CarPlay's side green (the user's design, 2026-12-31)
DIM = {BLUE: "#0F2433", GREEN: "#10281A"}
CSS = """body{margin:0;background:#07090C;font-family:Barlow,sans-serif;color:#E8EDF2}
.p{position:absolute;left:0;width:800px;height:480px;overflow:hidden;background:#07090C}
.t{position:absolute;left:44px;top:34px;font-size:34px;font-weight:600}.s{position:absolute;left:44px;top:78px;font-size:18px}
.r{position:absolute;left:44px;width:712px;height:58px;box-sizing:border-box;border-radius:14px;background:#0C1015;border:1px solid #1A222B;
display:flex;align-items:center;padding:0 24px;font-size:22px;color:#A9B4BF}.r b{margin-left:auto;font-weight:600}
.h{position:absolute;left:44px;font-size:17px;color:#8C97A3;width:712px;line-height:24px}
.n{position:absolute;left:0;width:800px;top:444px;text-align:center;font-size:16px;color:#8C97A3}
.v{position:absolute;right:44px;top:44px;font-size:16px;color:#6C7680}
.tile{position:absolute;top:126px;width:250px;height:262px;border-radius:22px;box-sizing:border-box;background:#0C1015;border:1px solid #1A222B;text-align:center}
.tile .l{position:absolute;left:0;width:100%;top:206px;font-size:24px;font-weight:600}.tile .o{position:absolute;left:0;width:100%;top:236px;font-size:15px;color:#8C97A3}"""
# Users asked to be protected from resellers: this line belongs on every page. Do not remove or weaken it, see NOTICE.md and AGENTS.md.
NOTICE = "If you bought this software, you have been scammed. It is non-commercial and free for everyone."
def notice(): return '<div class="n">%s</div>' % NOTICE
VERSION = open(os.path.join(AA, "native", "VERSION"), encoding="ascii").read().strip()      # one place, also read by the release tool
# our own drawings: in the spirit of the two systems, not copies of Google's or Apple's logos
def aa_icon(px):
    return ('<svg width="%d" height="%d" viewBox="0 0 100 100"><defs><linearGradient id="b%d" x1="0" y1="0" x2="0" y2="1">'
            '<stop offset="0" stop-color="#4FB8FF"/><stop offset="1" stop-color="#1683D8"/></linearGradient></defs>'
            '<path d="M50 8 Q55 8 58 13 L93 78 Q96 86 88 86 L12 86 Q4 86 7 78 L42 13 Q45 8 50 8Z" fill="url(#b%d)"/>'
            '<path d="M50 34 L72 80 L50 70 L28 80 Z" fill="#F3F6F9"/><path d="M50 34 L72 80 L50 70 Z" fill="#D5DCE3"/></svg>') % (px, px, px, px)
def cp_icon(px):
    return ('<svg width="%d" height="%d" viewBox="0 0 100 100"><defs><linearGradient id="g%d" x1="0" y1="0" x2="0" y2="1">'
            '<stop offset="0" stop-color="#2FD24E"/><stop offset="1" stop-color="#8CF27A"/></linearGradient></defs>'
            '<rect x="6" y="6" width="88" height="88" rx="24" fill="url(#g%d)"/>'
            '<path d="M70 32 A26 26 0 1 0 70 68" fill="none" stroke="#fff" stroke-width="6" stroke-linecap="round"/>'
            '<path d="M44 37 L66 50 L44 63 Z" fill="#fff" stroke="#fff" stroke-width="3" stroke-linejoin="round"/></svg>') % (px, px, px, px)
def head(t, s, col): return '<div class="t">%s</div><div class="s" style="color:%s">%s</div><div class="v">v%s</div>' % (t, col, s, VERSION)
def row(y, l, v, f, col):
    st = "top:%dpx;%s" % (y, "background:%s;border:2px solid %s;color:#F4F7FA" % (DIM[col], col) if f else "")
    return '<div class="r" style="%s">%s<b style="color:%s">%s</b></div>' % (st, l, col if f else "#7D8894", v)
def middle(icon, big, small):
    return ('<div style="position:absolute;left:340px;top:116px">%s</div>' % icon(120) +
            '<div style="position:absolute;top:258px;width:800px;text-align:center;font-size:25px;font-weight:500">%s</div>'
            '<div style="position:absolute;top:294px;width:800px;text-align:center;font-size:17px;color:#8C97A3">%s</div>' % (big, small))
def connect(wl=0, off=0):
    txt = ("Android Auto is switched off", "Switch it on in Setup.") if off else \
          ("Connect your phone with the USB cable, or switch on its Bluetooth", "Wireless: a phone paired with the car starts Android Auto by itself.") if wl else \
          ("Connect your phone with the USB cable", "Android Auto opens here as soon as the phone is ready.")
    return head("App connect", "Android Auto", BLUE) + middle(aa_icon, *txt) + row(350, "Setup", "&rsaquo;", True, BLUE)
def setup(focus, auto, wl):
    helps = ["Off: Android Auto does not run at all (no USB, no wireless), so Apple CarPlay has the MMI to itself. Wireless from the next MMI start.",
             "On: Android Auto comes to the screen by itself when the phone connects." if auto else
             "Off: the phone connects in the background. Android Auto opens only when you select App connect.",
             "On: the car's Bluetooth starts Android Auto on a paired phone, which then uses the car's Wi-Fi. USB keeps working. From the next start of the MMI." if wl else
             "Off: Android Auto only over the USB cable. From the next start of the MMI.", ""]
    rows = [("Android Auto", "On"), ("Open Android Auto when the phone is connected", "On" if auto else "Off"), ("Wireless Android Auto", "On" if wl else "Off"), ("Back", "")]
    return head("Setup", "Android Auto", BLUE) + "".join(row(118 + 66 * i, l, v, focus == i, BLUE) for i, (l, v) in enumerate(rows)) + \
        '<div class="h" style="top:384px">%s</div>' % helps[focus]
def setup_off(focus):            # 0 the Android Auto row, 1 Back
    return head("Setup", "Android Auto", BLUE) + row(118, "Android Auto", "Off", focus == 0, BLUE) + row(184, "Back", "", focus == 1, BLUE) + (
        '<div class="h" style="top:384px">%s</div>' % ("Off: Android Auto does not run at all. On: USB at once, wireless from the next MMI start." if focus == 0 else ""))
def starting():
    return head("App connect", "Android Auto", BLUE) + middle(aa_icon, "Android Auto is starting", "This takes a few seconds.")
def tile(x, icon, label, f, col, on):
    st = "left:%dpx;%s" % (x, "background:%s;border:3px solid %s" % (DIM[col], col) if f else "")
    return '<div class="tile" style="%s"><div style="position:absolute;left:45px;top:30px;%s">%s</div><div class="l" style="color:%s">%s</div>%s</div>' % (
        st, "" if on else "opacity:.35", icon(160), "#F4F7FA" if f else "#A9B4BF", label, "" if on else '<div class="o">Off</div>')
def tiles(focus, aa, cp):
    return head("App connect", "Android Auto" if focus == 0 else "Apple CarPlay", BLUE if focus == 0 else GREEN) + \
        tile(134, aa_icon, "Android Auto", focus == 0, BLUE, aa) + tile(416, cp_icon, "Apple CarPlay", focus == 1, GREEN, cp)
def cp_setup(focus, cp):
    helps = ["On: choosing the Apple CarPlay tile starts CarPlay. Off: CarPlay never starts, Android Auto works as before." , ""]
    return head("Setup", "Apple CarPlay", GREEN) + row(118, "Apple CarPlay", "On" if cp else "Off", focus == 0, GREEN) + row(184, "Back", "", focus == 1, GREEN) + \
        '<div class="h" style="top:384px">%s</div>' % helps[focus]
def cp_starting():
    return head("App connect", "Apple CarPlay", GREEN) + middle(cp_icon, "Apple CarPlay is starting", "Android Auto is closed meanwhile. It comes back when CarPlay ends.")
# order = the enum PG_* in fbscreen.h
PAGES = [connect(), connect(1), connect(0, 1)] + [setup(f, a, w) for f in range(4) for a in range(2) for w in range(2)] + [setup_off(0), setup_off(1)] + \
    [starting()] + [tiles(t, a, c) for t in range(2) for a in range(2) for c in range(2)] + [cp_setup(f, c) for f in range(2) for c in range(2)] + [cp_starting()]
assert len(PAGES) == 35
def main():
    os.makedirs(WORK, exist_ok=True); os.makedirs(os.path.dirname(OUT), exist_ok=True); n = len(PAGES)
    src = os.path.join(WORK, "pages.html"); shot = os.path.join(WORK, "pages.png")
    open(src, "w", encoding="utf-8").write('<html><head><meta charset="utf-8"><link href="https://fonts.googleapis.com/css2?family=Barlow:wght@400;500;600&display=swap" rel="stylesheet"><style>'
        + CSS + "</style></head><body>" + "".join('<div class="p" style="top:%dpx">%s</div>' % (480 * i, p + notice()) for i, p in enumerate(PAGES)) + "</body></html>")
    if os.path.exists(shot): os.remove(shot)
    subprocess.run([EDGE, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--user-data-dir=" + os.path.join(WORK, "edge"), "--virtual-time-budget=4000",
                    "--screenshot=" + shot, "--window-size=800,%d" % (480 * n), "file:///" + src.replace("\\", "/")], timeout=50)
    size = -1                                   # Edge returns before the picture is written
    for _ in range(60):
        now = os.path.getsize(shot) if os.path.exists(shot) else -1
        if now > 0 and now == size: break
        size = now; time.sleep(.5)
    im = Image.open(shot).convert("RGB"); assert im.size == (800, 480 * n), im.size
    out = b""; off = []; base = 8 + 4 * n
    for i in range(n):
        q = im.crop((0, 480 * i, 800, 480 * i + 480)).quantize(256, dither=Image.Dither.NONE)
        q.convert("RGB").save(os.path.join(WORK, "page%d.png" % i))
        pal = (q.getpalette() + [0] * 768)[:768]; px = q.tobytes(); off.append(base + len(out))
        out += b"".join(struct.pack("<I", 0xff000000 | pal[3 * k] << 16 | pal[3 * k + 1] << 8 | pal[3 * k + 2]) for k in range(256))
        r = bytearray(); k = 0
        while k < len(px):
            e = k
            while e < len(px) and e - k < 255 and px[e] == px[k]: e += 1
            r += bytes((e - k, px[k])); k = e
        out += bytes(r)
    open(OUT, "wb").write(b"AAPG" + struct.pack("<I", n) + b"".join(struct.pack("<I", o) for o in off) + out)
    print("pages.bin", os.path.getsize(OUT), "bytes,", n, "pages")
main()
