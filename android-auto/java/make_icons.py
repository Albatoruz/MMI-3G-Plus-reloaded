"""App-Connect's icon for Audi's own main menu ring, in Audi's three states: normal, disabled, selected. Drawn by us."""
import os, sys
from PIL import Image, ImageDraw
O = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "work", "appconnect-icons") if len(sys.argv) < 2 else sys.argv[1]; K = 8; W, H = 74, 47
def grad(size, a, b):
    g = Image.new("RGBA", (1, size[1]))
    for y in range(size[1]): g.putpixel((0, y), tuple(int(p + (q - p) * y / (size[1] - 1)) for p, q in zip(a, b)) + (255,))
    return g.resize(size)
def part(im, box, r, a, b):
    x0, y0, x1, y1 = (int(v * K) for v in box); m = Image.new("L", (x1 - x0, y1 - y0)); ImageDraw.Draw(m).rounded_rectangle((0, 0, x1 - x0 - 1, y1 - y0 - 1), int(r * K), fill=255)
    im.paste(grad(m.size, a, b), (x0, y0), m)
def icon(back, sign):
    im = Image.new("RGBA", (W * K, H * K), (0, 0, 0, 0))
    part(im, (0.5, 0.5, W - 0.5, H - 0.5), 4, (246, 246, 246), (128, 128, 128)); part(im, (3.5, 3.5, W - 3.5, H - 3.5), 2, *back)
    part(im, (12, 9, 27, 38), 3, *sign); part(im, (14, 13, 25, 33), 1, *back)                      # phone
    for i in range(6): x = 35 + i % 3 * 10; y = 14.5 + i // 3 * 10.5; part(im, (x, y, x + 7.5, y + 7.5), 1.8, *sign)     # apps
    return im.resize((W, H), Image.LANCZOS)
n = icon(((38, 38, 40), (4, 4, 5)), ((255, 255, 255), (196, 196, 196))); s = icon(((150, 212, 248), (52, 138, 200)), ((16, 24, 32), (4, 8, 12)))
d = Image.merge("RGBA", [c.point(lambda v: int(v * .38)) for c in n.split()[:3]] + [n.split()[3]])
for name, im in (("icon-1", n), ("icon-2", d), ("icon-3", s)): im.save(os.path.join(O, name + ".png"))
