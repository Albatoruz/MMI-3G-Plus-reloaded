"""App connect's icon for Media > Source, in the style of Audi's source icons (45 x 45, grey + alpha, three states). Drawn by us."""
import os, sys
from PIL import Image, ImageDraw
O = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "work", "source-icon")
K = 8; S = 45
def icon(v):
    a = Image.new("L", (S * K, S * K), 0); d = ImageDraw.Draw(a)
    d.rounded_rectangle((12 * K, 4 * K, 33 * K, 41 * K), 4 * K, fill=255)                 # the phone
    d.rounded_rectangle((14.5 * K, 9 * K, 30.5 * K, 34 * K), 1 * K, fill=0)                # its screen
    d.rounded_rectangle((19 * K, 36.5 * K, 26 * K, 38.5 * K), 1 * K, fill=0)               # its button
    # a solid navigation arrow head on the screen (a common navigation sign; not Google's logo)
    d.polygon([(22.5 * K, 12 * K), (29.5 * K, 31 * K), (22.5 * K, 27 * K), (15.5 * K, 31 * K)], fill=255)
    a = a.resize((S, S), Image.LANCZOS)
    return Image.merge("LA", [Image.new("L", (S, S), v), a])
for name, v in (("1", 255), ("2", 97), ("3", 255)):
    icon(v).save(os.path.join(O, "icon-%s.png" % name))
print("ok", O)
