"""Whole aa-hu on the PC with a pretend phone, screen and chip player: viewtest.py VIEW_EXE FAKECHIP_EXE VIDEO PAGES WORKDIR"""
import atexit, os, shutil, socket, subprocess, sys, time
os.environ["AA_CHIP_SILENT"] = "8"         # the player's silence limit as before 2026-12-24 (20 s in the car), keeps this test short
exe, chip, video, pages, wd = map(os.path.abspath, sys.argv[1:6]); bad = 0; procs = []
atexit.register(lambda: [p.kill() for p in procs if p.poll() is None])
shutil.rmtree(wd, ignore_errors=True); os.makedirs(wd); os.chdir(wd); shutil.copy(video, "video.h264")
def ck(w, ok, more=""):
    global bad; bad += not ok; print("ok  " if ok else "FAIL", w, more if not ok else "")
def layers(): return open("layers.txt").read().split("\n")[:-1] if os.path.exists("layers.txt") else []
def last(): return [l.split()[-1] for l in layers() if l.startswith("aa-hu ") or " layer " in l][-1:] or ["16"]
def log(): return open("log.txt", errors="replace").read()
class Run:
    def __init__(s, mode, auto, port, *extra):
        for f in ("layers.txt", "phone", "aacover"): os.path.exists(f) and os.remove(f)
        open("mode", "w").write(mode); open("aa.conf", "w").write("autostart=%d\n" % auto)
        s.f = open("log.txt", "w"); s.p = subprocess.Popen([exe, "--screen", "--live", "/fs/aa/LIVE.mp4", "--chip", chip, "blank25.mp4", "--unacked", "1", "--pages", pages, "--settings", "aa.conf", "--port", str(port), *extra], stdout=s.f, stderr=s.f); procs.append(s.p)
        for _ in range(100):
            try: s.s = socket.create_connection(("127.0.0.1", port), 1); break
            except OSError: time.sleep(.05)
        s.s.settimeout(3); s.b = ""
    def do(s, *c):
        for x in c: s.s.sendall(x.encode() + b"\n")
    def st(s):
        s.b = ""; s.do("status"); t = time.time()
        while time.time() - t < 3:
            s.b += s.s.recv(4096).decode()
            if s.b.endswith("\n") and "status" in s.b: time.sleep(.05); break
        return s.b.strip().split("\n")[-1]
    def wait(s, what, sec):
        t = time.time()
        while time.time() - t < sec:
            if what(): return time.time() - t
            time.sleep(.03)
        return None
    def phone(s, on): open("phone", "w").close() if on else os.remove("phone")
    def end(s): s.do("quit"); r = s.p.wait(20); s.f.close(); return r
# 1 autostart: comes by itself, closes, opens at once, camera, replug
r = Run("ok", 1, 5381); r.phone(1); time.sleep(.5)
ck("starting: buttons are still Audi's", "phone=1 open=0" in r.st(), r.st()); r.do("ok", "down")
t = r.wait(lambda: last() == ["37"], 6); ck("autostart: Android Auto on the screen", t is not None); time.sleep(.2); ck("  buttons are ours", "open=1" in r.st(), r.st())
ck("  buttons before it was visible did not reach the phone", "phone gets ok" not in log() and "phone gets down" not in log())
r.do("ok"); ck("  a button reaches the phone", r.wait(lambda: "phone gets ok" in log(), 1) is not None)
r.do("hide"); t = r.wait(lambda: last() == ["16"], 2); ck("close: Audi's menu", t is not None and t < .5, t); time.sleep(.2); ck("  pictures paused, buttons Audi's", "phone gets pause" in log() and "open=0" in r.st())
n = log().count("phone gets"); r.do("up", "back"); time.sleep(.3); ck("  buttons while closed do not reach the phone", log().count("phone gets") == n)
r.do("show"); t = r.wait(lambda: last() == ["37"], 2); ck("open again: at once, no page in between", t is not None and t < .5 and "aa-hu 90" not in layers(), (t, layers())); time.sleep(.2)
r.do("again"); ck("Audi changed the screen: shown again", r.wait(lambda: "chip again" in layers(), 1) is not None)
r.do("window 1"); ck("Audi's volume window: chip player is told", r.wait(lambda: "chip window 1" in layers(), 1) is not None); r.do("window 0"); ck("  and that it is gone", r.wait(lambda: layers()[-1] == "chip window 0", 1) is not None, layers())
r.do("window 1"); r.wait(lambda: layers()[-1] == "chip window 1", 1); r.do("hide"); ck("  closed with a window: gone as well", r.wait(lambda: "chip hide" in layers()[-3:] and "chip window 0" in layers()[-3:], 1) is not None, layers()); r.do("window 1"); time.sleep(.3); ck("  while closed it does not count", layers()[-1] != "chip window 1", layers()); r.do("show"); r.wait(lambda: last() == ["37"], 2); time.sleep(.2)
r.do("cover"); time.sleep(.2); k = len([l for l in layers() if l.startswith("aa-hu")]); r.do("again", "uncover"); time.sleep(.3); ck("camera: aa-hu itself never touches the screen", len([l for l in layers() if l.startswith("aa-hu")]) == k)
r.phone(0); ck("phone unplugged: Audi's menu, player ends", r.wait(lambda: layers()[-1] == "chip end" and last() == ["16"], 5) is not None, layers())
ck("ends by itself for the start script", r.p.wait(15) == 10); r.f.close()
# 2 no autostart: page, phone comes, starting page, buttons there
r = Run("ok", 0, 5382); r.phone(1); time.sleep(1.5); ck("autostart off: nothing starts", not [l for l in layers() if "run" in l], layers())
r.do("show"); time.sleep(.3); ck("open: 'is starting' page at once", last() == ["90"] and "page=2" in r.st() and "open=1" in r.st(), r.st()); r.do("ok"); time.sleep(.2); ck("  its buttons go nowhere", "phone gets ok" not in log())
r.do("back"); time.sleep(.3); ck("  back closes", last() == ["16"] and "open=0" in r.st(), r.st()); time.sleep(2); ck("  and it does not come up later", last() == ["16"], layers())
r.do("show"); ck("open again", r.wait(lambda: last() == ["37"], 5) is not None); r.end()
r = Run("ok", 0, 5383); r.do("show"); time.sleep(.3); ck("without a phone: connect page", last() == ["90"] and "page=0" in r.st()); r.phone(1); time.sleep(.4); ck("phone comes: starting page", "page=2" in r.st(), r.st())
ck("  then Android Auto", r.wait(lambda: last() == ["37"], 5) is not None); r.end(); ck("  the end puts everything back", layers()[-1] == "chip end", layers())
# 3 faults
r = Run("unusable", 1, 5384); r.phone(1); ck("chip unusable: own decoder shows it", r.wait(lambda: last() == ["90"], 6) is not None, log()[-600:]); time.sleep(.3); ck("  once only, buttons ours", layers().count("chip run") == 1 and "open=1" in r.st()); r.do("window 1"); time.sleep(.3); ck("  Audi's window in front of it", [l for l in layers() if l.startswith("aa-hu")][-1] == "aa-hu 16 90", layers()[-3:]); r.do("window 0"); time.sleep(.3); ck("  and gone", [l for l in layers() if l.startswith("aa-hu")][-1] == "aa-hu 90", layers()[-3:]); r.do("hide"); time.sleep(.3); ck("  closes", last() == ["16"]); r.do("show"); time.sleep(.3); ck("  opens", last() == ["90"]); r.end()
r = Run("dieprep", 1, 5385); r.phone(1); ck("chip fails 3 times: own decoder", r.wait(lambda: last() == ["90"], 15) is not None and layers().count("chip run") == 3, layers()); r.end()
r = Run("crash", 1, 5386); r.phone(1); r.wait(lambda: "chip crash" in layers(), 6); ck("chip player crashes: menu at once, values put back", r.wait(lambda: "aa-hu 16" in layers() and "chip off" in layers(), 1) is not None, layers()); time.sleep(.5); ck("  closed, so nothing jumps back", "open=0" in r.st() and last() == ["16"], r.st()); r.do("show"); ck("  can be opened again", r.wait(lambda: last() == ["37"], 7) is not None); r.end()
r = Run("nohide", 1, 5387); r.phone(1); r.wait(lambda: last() == ["37"], 6); time.sleep(.2); r.do("hide"); t = r.wait(lambda: last() == ["16"], 5); ck("player ignores 'hide': menu after %.1f s" % (t or 99), t is not None and t < 2.6); r.end()
r = Run("hang", 1, 5388); r.phone(1); r.wait(lambda: "chip hang" in layers(), 6); r.do("hide"); t = r.wait(lambda: last() == ["16"], 5); ck("player hangs, closed: menu after %.1f s" % (t or 99), t is not None and t < 2.6); t = r.wait(lambda: "own decoder takes over" in log(), 12); ck("  own decoder from then on", t is not None); r.do("show"); ck("  opens with it", r.wait(lambda: last() == ["90"], 3) is not None)
t = r.wait(lambda: log().count("own decoder takes over") >= 3, 45); ck("  hangs every time: back twice, the third time our own decoder stays", t is not None and log().count("takes over again") == 2 and r.wait(lambda: last() == ["90"], 10) is not None, log()[-600:])
t = time.time(); r.end(); ck("  the end waits at most for its own end limit (12 s), it was shown again", time.time() - t < 14)
os.path.exists("hung") and os.remove("hung")
r = Run("hangonce", 1, 5389); r.phone(1); r.wait(lambda: "chip hang" in layers(), 6); t = r.wait(lambda: "own decoder takes over" in log(), 12); ck("player hangs once: our own decoder takes over", t is not None)
t = r.wait(lambda: "takes over again" in log(), 10); ck("  it ended: the video chip takes over again, same session", t is not None, log()[-500:])
t = r.wait(lambda: last() == ["37"], 10); ck("  the chip's picture is on the screen again, no replug", t is not None, str(layers()[-6:]))
ck("  the same session (no new connection)", "=== session 2" not in log() and log().count("fake: session") == 1, log()[-300:]); t = time.time(); r.end(); ck("  ends normally", time.time() - t < 6)
for f in ("toobig",): os.path.exists(f) and os.remove(f)
r = Run("ok", 1, 5394); ck("film at the default size", r.wait(lambda: "film: 80 KB a picture" in log(), 3) is not None, log()[-200:]); r.phone(1); r.wait(lambda: last() == ["37"], 6)
open("toobig", "w").write("103283"); t = r.wait(lambda: r.p.poll() is not None, 10)
ck("a phone's picture did not fit (S25 Ultra size): 128 KB saved, Android Auto starts again (exit 10)", t is not None and r.p.returncode == 10 and "frame_kb=128" in open("aa.conf").read() and "did not fit" in log(), str(r.p.returncode) + " " + log()[-300:])
ck("  the other settings kept", "autostart=1" in open("aa.conf").read()); r.f.close(); os.remove("toobig")
conf = open("aa.conf").read(); r = Run("ok", 1, 5395); open("aa.conf", "w").write(conf)
r.p.kill(); r.p.wait(); r.f.close(); open("aa.conf", "w").write(conf)
r2 = subprocess.Popen([exe, "--screen", "--live", "/fs/aa/LIVE.mp4", "--chip", chip, "blank25.mp4", "--unacked", "1", "--pages", pages, "--settings", "aa.conf", "--port", "5396", "--loop"], stdout=subprocess.DEVNULL, stderr=open("log2.txt", "w"))
time.sleep(2); ck("  the next start uses 128 KB", "film: 128 KB a picture" in open("log2.txt", errors="replace").read(), open("log2.txt", errors="replace").read()[-300:]); r2.kill(); r2.wait()
for ms, stuck in ((5000, 0), (16000, 1)):
    r = Run("ok", 0, 5390 + stuck); r.do("show"); time.sleep(.3); open("slowtls", "w").write(str(ms)); r.phone(1)
    t = r.wait(lambda: "fake: session" in log(), ms / 1000 + 8); time.sleep(1)
    if stuck: ck("connection setup blocks 16 s: a real hang, Audi's menu comes back", "we were stuck" in log(), log()[-300:])
    else: ck("connection setup blocks 5 s (slow encryption): no false alarm, Audi's menu does not jump in", t is not None and "we were stuck" not in log(), log()[-300:])
    r.end()
# 5 over Wi-Fi the phone calls again within a second while the last player still ends (car 2026-12-25: starting the film at once made it hang)
open("wifi", "w").close(); r = Run("slowend", 1, 5397); r.phone(1)
ck("Wi-Fi session: Android Auto on the screen", r.wait(lambda: last() == ["37"], 6) is not None, layers())
ck("  a normal session never asks the phone for its picture format again", "asking the phone again" not in log(), log()[-300:])
r.phone(0); time.sleep(.3); r.phone(1)
ck("  the phone is back within a second: a new session, same program", r.wait(lambda: "=== session 2: waiting" in log() and log().count("fake: session") >= 2, 5) is not None, log()[-400:])
ck("  the film waits for the old player", "still ending: the picture follows" in log(), log()[-400:])
t = r.wait(lambda: "the last player has ended" in log(), 8); ck("  it ended: then the film for the new session", t is not None, log()[-400:])
ck("  and Android Auto is on the screen again through the chip", r.wait(lambda: last() == ["37"] and len([l for l in layers() if l == "chip run"]) >= 2, 8) is not None, layers())
L = layers(); ends = [i for i, l in enumerate(L) if l == "chip end"]; runs = [i for i, l in enumerate(L) if l == "chip run"]
ck("  the new player started only after the old one ended", len(runs) >= 2 and ends and ends[0] < runs[1], L)
n = log().count("asking the phone again"); ck("  its picture format had gone by meanwhile: the phone was asked again %d time(s), at most 3" % n, 1 <= n <= 3, log()[-400:])
r.end(); os.remove("wifi")
# 6 the picture lead from a file beside aa.conf (a test of a quicker picture, 2026-12-26)
open("aa-lead", "w").write("3\n"); r = Run("ok", 0, 5399); time.sleep(1.5)
ck("a file aa-lead (3) sets the picture lead", "picture lead 3 from aa-lead" in log(), log()[-300:]); r.end(); os.remove("aa-lead")
r = Run("ok", 0, 5400); time.sleep(1.5); ck("  without it the start script's value stays", "picture lead" not in log(), log()[-300:]); r.end()
print("RESULT", "%d FAILED" % bad if bad else "all ok"); sys.exit(bad)
