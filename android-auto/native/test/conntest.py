"""Offline check of aa-hu's App-Connect commands (never touches a phone: --no-usb): conntest.py AA_HU_EXE WORKDIR"""
import os, socket, subprocess, sys, time
exe, wd = map(os.path.abspath, sys.argv[1:3]); os.makedirs(wd, exist_ok=True); cfg = os.path.join(wd, "aa.conf"); bad = 0
import atexit
runs = []
atexit.register(lambda: [p.kill() for p in runs if p.poll() is None])
def start(*more):
    p = subprocess.Popen([exe, "--cert", os.path.join(os.path.dirname(exe), "certs", "jvc"), "--capture", wd, "--port", "5377", "--settings", cfg, "--loop", "--no-usb", *more],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    runs.append(p)
    for _ in range(50):
        try: s = socket.create_connection(("127.0.0.1", 5377), 1); break
        except OSError: time.sleep(.1)
    s.settimeout(3); return p, s
def ask(s, *cmds):
    for c in cmds: s.sendall(c.encode() + b"\n")
    time.sleep(.6); return s.recv(4096).decode().strip().splitlines()[-1]
def check(name, got, want):
    global bad; ok = want in got; bad += not ok; print("ok  " if ok else "BAD ", name, "->", got)
if os.path.exists(cfg): os.remove(cfg)
p, s = start()
check("first start", ask(s, "status"), "phone=0 open=0 autostart=1")
check("open", ask(s, "show"), "open=1")
check("show twice", ask(s, "show", "status"), "open=1")
check("close", ask(s, "hide"), "open=0")
check("switch off", ask(s, "autostart off"), "autostart=0")
check("file", open(cfg).read(), "autostart=0")
s.close(); time.sleep(.3); s = socket.create_connection(("127.0.0.1", 5377), 1); s.settimeout(3)
check("reconnect", ask(s, "status"), "autostart=0")
t = time.time(); s.sendall(b"quit\n"); p.wait(15); check("quit while waiting", "%.1f s" % (time.time() - t), "0.")
p, s = start(); check("setting kept", ask(s, "status"), "autostart=0"); check("wireless off by default", ask(s, "status"), "wireless=0"); check("junk", ask(s, "autostart maybe", "x" * 300, "status"), "autostart=0")
check("close first", ask(s, "hide", "status"), "open=0 autostart=0 page=-1")
check("page without phone", ask(s, "show"), "open=1 autostart=0 page=0")
check("knob turn ignored", ask(s, "right", "status"), "page=0 row=0")
check("Setup", ask(s, "ok"), "page=1 row=0"); check("Android Auto on by default", ask(s, "status"), "aa=1 carplay=-1")
check("to the autostart row", ask(s, "right"), "page=1 row=1")
check("switch on", ask(s, "ok"), "autostart=1 page=1 row=1"); check("saved", open(cfg).read(), "autostart=1")
check("next row", ask(s, "right"), "page=1 row=2"); check("wireless on", ask(s, "ok"), "page=1 row=2 cover=0 wireless=1 sound=0"); check("saved too", open(cfg).read(), "autostart=1\nwireless=1")
check("wireless off", ask(s, "ok"), "wireless=0"); check("by command", ask(s, "wireless on"), "page=1 row=2 cover=0 wireless=1 sound=0"); check("autostart kept", open(cfg).read(), "autostart=1\nwireless=1")
check("Back row", ask(s, "right"), "page=1 row=3"); check("stops at the end", ask(s, "right", "status"), "page=1 row=3"); check("up", ask(s, "left"), "page=1 row=2"); check("down again", ask(s, "right"), "page=1 row=3")
check("Back", ask(s, "ok"), "page=0 row=0"); check("back closes (no CarPlay: no tiles)", ask(s, "back"), "open=0 autostart=1 page=-1")
check("keys after closing", ask(s, "ok", "back", "status"), "open=0 autostart=1 page=-1")
s2 = socket.create_connection(("127.0.0.1", 5377), 1); s2.settimeout(3)
check("two at once: the second is heard", ask(s2, "show"), "open=1"); check("the first is told", s.recv(4096).decode().strip().splitlines()[-1], "open=1")
check("the first still works", ask(s, "hide"), "open=0"); s2.recv(4096); s2.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b"\1\0\0\0"); s2.close(); time.sleep(.3)
check("second gone hard, first works", ask(s, "status"), "open=0")
many = [socket.create_connection(("127.0.0.1", 5377), 1) for _ in range(6)]; time.sleep(1); check("too many: the first works", ask(s, "status"), "open=0"); [m.close() for m in many]; time.sleep(1)
check("seq is answered", ask(s, "hide", "seq 7"), "open=0"); s.sendall(b"yield\nseq 8\n"); time.sleep(.6); check("seq order", s.recv(4096).decode().splitlines()[0], "seq 8")
check("camera on", ask(s, "cover", "status"), "cover=1"); check("flag file", str(os.path.exists(os.path.join(wd, "aacover")) or os.path.exists("aacover")), "True")
check("camera off", ask(s, "uncover", "status"), "cover=0"); check("flag gone", str(os.path.exists("aacover")), "False")
s.sendall(b"quit\n"); p.wait(15)
# Android Auto off and back on
p, s = start(); ask(s, "show"); ask(s, "ok")
check("Android Auto off", ask(s, "ok"), "page=1 row=0"); check("saved off", open(cfg).read(), "aa=0"); check("status says off", ask(s, "status"), "aa=0")
check("off: down jumps to Back", ask(s, "right"), "page=1 row=3"); check("off: up back to the top", ask(s, "left"), "page=1 row=0")
check("on again", ask(s, "ok"), "aa=1"); check("saved on", open(cfg).read(), "aa=1")
s.sendall(b"quit\n"); p.wait(15)
# with Apple CarPlay installed: the two tiles
p, s = start("--carplay")
check("tiles first", ask(s, "show"), "page=3 row=0"); check("carplay installed and on", ask(s, "status"), "carplay=1")
check("to CarPlay", ask(s, "right"), "page=3 row=1"); check("back to Android Auto", ask(s, "left"), "page=3 row=0")
check("Android Auto tile opens its page", ask(s, "ok"), "page=0 row=0"); check("back: tiles again", ask(s, "back"), "page=3 row=0")
check("back on tiles closes", ask(s, "back"), "open=0 autostart=1 page=-1"); check("open again: tiles", ask(s, "show"), "page=3")
ask(s, "right"); check("CarPlay off in settings", ask(s, "autostart on", "status"), "page=3 row=1")
open(cfg + ".tmp", "w").write(open(cfg).read()); s.sendall(b"quit\n"); p.wait(15)
open(cfg, "w").write(open(cfg + ".tmp").read().replace("carplay=1", "carplay=0")); os.remove(cfg + ".tmp")
p, s = start("--carplay"); ask(s, "show")
check("CarPlay off: its tile opens its Setup", ask(s, "right", "ok"), "page=4 row=0")
check("switch CarPlay on", ask(s, "ok"), "carplay=1"); check("saved", open(cfg).read(), "carplay=1")
check("Back to the tiles", ask(s, "right", "ok"), "page=3 row=1")
t = time.time(); s.sendall(b"ok\n"); r = p.wait(15)
check("choosing CarPlay ends aa-hu with code 20", "%d %.0f" % (r, time.time() - t), "20 ")
print("RESULT", "FAILED" if bad else "all ok"); sys.exit(bad)
