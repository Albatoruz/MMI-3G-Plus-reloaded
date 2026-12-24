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
C = "#B79CFF"
CSS = """body{margin:0;background:#07090C;font-family:Barlow,sans-serif;color:#E8EDF2}
.p{position:absolute;left:0;width:800px;height:480px;overflow:hidden;background:#07090C}
.t{position:absolute;left:44px;top:34px;font-size:34px;font-weight:600}.s{position:absolute;left:44px;top:78px;font-size:18px;color:#B79CFF}
.r{position:absolute;left:44px;width:712px;height:62px;box-sizing:border-box;border-radius:14px;background:#0C1015;border:1px solid #1A222B;
display:flex;align-items:center;padding:0 24px;font-size:23px;color:#A9B4BF}.r b{margin-left:auto;font-weight:600}
.r.f{background:#1B1730;border:2px solid #B79CFF;color:#F4F7FA}.h{position:absolute;left:44px;font-size:17px;color:#8C97A3;width:712px;line-height:24px}
.n{position:absolute;left:0;width:800px;top:444px;text-align:center;font-size:16px;color:#C9B6FF}"""
# Users asked to be protected from resellers: this line belongs on every page. Do not remove or weaken it, see NOTICE.md and AGENTS.md.
NOTICE = "If you bought this software, you have been scammed. It is non-commercial and free for everyone."
def notice(): return '<div class="n">%s</div>' % NOTICE
def head(t, s): return '<div class="t">%s</div><div class="s">%s</div>' % (t, s)
def row(y, l, v, f): return '<div class="r%s" style="top:%dpx">%s<b style="color:%s">%s</b></div>' % (" f" if f else "", y, l, C if f else "#7D8894", v)
def connect(wl=0):
    return head("App connect", "Android Auto") + (
        '<svg style="position:absolute;left:340px;top:128px" width="120" height="120" viewBox="0 0 24 24" fill="none" stroke="%s" stroke-width="1.3" stroke-linecap="round" '
        'stroke-linejoin="round"><path d="M7 2h10v20H7z M11 18.5h2 M3 8v8 M21 8v8"/></svg>' % C +
        '<div style="position:absolute;top:264px;width:800px;text-align:center;font-size:26px;font-weight:500">%s</div>'
        '<div style="position:absolute;top:300px;width:800px;text-align:center;font-size:17px;color:#8C97A3">%s</div>' % (
        ("Connect your phone with the USB cable, or switch on its Bluetooth", "Wireless: a phone paired with the car starts Android Auto by itself.") if wl else
        ("Connect your phone with the USB cable", "Android Auto opens here as soon as the phone is ready."))) + row(368, "Setup", "&rsaquo;", True)
def setup(focus, auto, wl):
    helps = [("On: Android Auto comes to the screen by itself when the phone connects." if auto else
              "Off: the phone connects in the background. Android Auto opens only when you select App connect."),
             ("On: the car's Bluetooth starts Android Auto on a paired phone, which then uses the car's Wi-Fi. USB keeps working. From the next start of the MMI." if wl else
              "Off: Android Auto only over the USB cable. From the next start of the MMI."), ""]
    return head("Setup", "App connect") + row(134, "Open Android Auto when the phone is connected", "On" if auto else "Off", focus == 0) + \
        row(208, "Wireless Android Auto", "On" if wl else "Off", focus == 1) + row(282, "Back", "", focus == 2) + (
        '<div class="h" style="top:366px">%s</div>' % helps[focus])
def starting():
    return head("App connect", "Android Auto") + (
        '<svg style="position:absolute;left:340px;top:150px" width="120" height="120" viewBox="0 0 24 24" fill="none" stroke="%s" stroke-width="1.3" stroke-linecap="round" '
        'stroke-linejoin="round"><path d="M12 3a9 9 0 1 1-8.5 6 M12 7v5l3 2"/></svg>' % C +
        '<div style="position:absolute;top:296px;width:800px;text-align:center;font-size:26px;font-weight:500">Android Auto is starting</div>'
        '<div style="position:absolute;top:334px;width:800px;text-align:center;font-size:17px;color:#8C97A3">This takes a few seconds.</div>')
# order = enum PG_* in fbscreen.h: PG_SETUP + 4 * focused row + 2 * autostart + wireless
PAGES = [connect()] + [setup(f, a, w) for f in range(3) for a in range(2) for w in range(2)] + [starting(), connect(1)]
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
