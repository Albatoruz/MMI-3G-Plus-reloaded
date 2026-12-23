"""Moves the edges of the running video-chip picture with the keyboard (parked test, docs/VIDEO-CHIP-TEST.md)."""
import msvcrt, os, subprocess, sys, threading
H = os.path.dirname(os.path.abspath(__file__)); os.system("title Picture size")
START = [14, 6, 881, 480]; d = list(START); step = 2
LOG = os.path.join(H, "..", "work", "car-test7", "picture-size.txt")
awake = subprocess.Popen([sys.executable, "-I", os.path.join(H, "keep_awake.py"), "3600", "5"])
ssh = subprocess.Popen([r"C:\Windows\System32\OpenSSH\ssh.exe", "-F", os.path.join(H, "keys", "ssh_config"), "-o", "BatchMode=yes", "mmi",
    "echo connected; while read a; do /fs/tmpfs/vt/vrect aa_vchip $a; done"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
def show():
    for l in ssh.stdout:
        t = l.decode("ascii", "replace").strip()
        if t and "debug1" not in t: print("   MMI: " + t)
    print("connection closed")
threading.Thread(target=show, daemon=True).start()
print("Picture size - click this window, then:\n"
      "  Up / Down      bottom edge up / down\n  Left / Right   right edge in / out\n"
      "  W / S          top edge up / down\n  A / D          left edge out / in\n"
      "  F              fine steps on / off (8 or 2)\n  R              start values again\n  Esc            done, keeps the last size\n")
def send():
    ssh.stdin.write(("0 0 720 480 %d %d %d %d\n" % tuple(d)).encode()); ssh.stdin.flush()
    print("left %d  top %d  right %d  bottom %d" % tuple(d)); open(LOG, "a").write("%d %d %d %d\n" % tuple(d))
def lim(v, a, b): return max(a, min(b, v))
try:
    while ssh.poll() is None:
        c = msvcrt.getwch()
        if c == "\x1b": break
        k = msvcrt.getwch() if c in "\x00\xe0" else c.lower()
        if c in "\x00\xe0":
            if k == "H": d[3] = lim(d[3] - step, 240, 480)
            elif k == "P": d[3] = lim(d[3] + step, 240, 480)
            elif k == "K": d[2] = lim(d[2] - step, 480, 904)
            elif k == "M": d[2] = lim(d[2] + step, 480, 904)
            else: continue
        elif k == "w": d[1] = lim(d[1] - step, 0, 160)
        elif k == "s": d[1] = lim(d[1] + step, 0, 160)
        elif k == "a": d[0] = lim(d[0] - step, 0, 160)
        elif k == "d": d[0] = lim(d[0] + step, 0, 160)
        elif k == "f": step = 2 if step == 8 else 8; print("steps of %d" % step); continue
        elif k == "r": d = list(START)
        else: continue
        send()
    else: print("\nThe connection ended. Press a key to close."); msvcrt.getwch()
finally: awake.terminate(); ssh.terminate()
