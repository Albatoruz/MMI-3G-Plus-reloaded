"""Shared by the card makers: where the Android Auto card tool and the start film are, in our work folder or in the public repository."""
import os, sys
sys.dont_write_bytecode = True
CP = os.path.dirname(os.path.abspath(__file__)); TOP = os.path.dirname(CP)
AA = next((d for d in (os.path.join(CP, "aa-snapshot"), os.path.join(TOP, "android-auto")) if os.path.isfile(os.path.join(d, "tester", "make_card.py"))), None)
if not AA: sys.exit("android-auto/tester/make_card.py is missing beside this folder")
sys.path.insert(0, os.path.join(AA, "tester"))
import make_card as aa
def blank25():
    """black film that starts the MMI's player; docs/BUILDING.md says how to make it"""
    for p in (os.environ.get("BLANK25", ""), os.path.join(CP, "blank25.mp4"), os.path.join(TOP, "car", "menu-install", "files", "program", "blank25.mp4")):
        if p and os.path.isfile(p): return aa.rd(p)
    aa.stop("blank25.mp4 is missing: make it (docs/BUILDING.md) and put it into the folder carplay")
