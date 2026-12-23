"""Speech through the whole aa-hu (PC, pretend phone and player): soundtest.py VIEW_EXE FAKESOUND_EXE PAGES WORKDIR"""
import atexit, os, shutil, socket, struct, subprocess, sys, time
exe, snd, pages, wd = map(os.path.abspath, sys.argv[1:5]); bad = 0
shutil.rmtree(wd, ignore_errors=True); os.makedirs(wd); os.chdir(wd); open("phone", "w").close(); open("video.h264", "wb").close()
def ck(w, ok, more=""):
    global bad; bad += not ok; print("ok  " if ok else "FAIL", w, more if not ok else "")
f = open("log.txt", "w"); p = subprocess.Popen([exe, "--screen", "--pages", pages, "--settings", "aa.conf", "--port", "5391", "--sound", snd, "44100", "100"], stdout=f, stderr=f); atexit.register(p.kill)
for _ in range(100):
    try: s = socket.create_connection(("127.0.0.1", 5391), 1); break
    except OSError: time.sleep(.05)
s.settimeout(.02); buf = ""
def want():                                    # the newest state told to the menu software
    global buf
    try:
        while 1: buf += s.recv(4096).decode()
    except OSError: pass
    l = [x for x in buf.split("\n")[:-1] if x.startswith("status")]; return int(l[-1].split("sound=")[1]) if l else -1
def wait(v, sec):
    t = time.time()
    while time.time() - t < sec:
        if want() == v: return time.time() - t
        time.sleep(.01)
    return None
def speak(ms): open("speak.new", "w").write(str(ms)); os.replace("speak.new", "speak")
def say(x): s.sendall(x.encode() + b"\n")
def heard(): d = open("heard.pcm", "rb").read() if os.path.exists("heard.pcm") else b""; return list(struct.unpack("<%dh" % (len(d) // 2), d))
def log(): return open("log.txt", errors="replace").read()
def clear():
    for x in ("heard.pcm", "sound.txt"): os.path.exists(x) and os.remove(x)
say("status"); time.sleep(.5); ck("silent at first", want() == 0)
speak(1500); t = wait(1, 1); ck("speech: the connection is asked for", t is not None and t < .2, t); time.sleep(.8); ck("  the player already has the output, but nothing is played before the answer", os.path.exists("sound.txt") and not heard())
say("sound on"); t = wait(0, 6); ck("  played, then given back", t is not None, log()[-500:]); h = heard(); ck("  every sample, in order, nothing lost at the start", h == [((i + 1 + 32768) % 65536) - 32768 for i in range(24000)], len(h)); ck("  rate and loudness arrive", open("sound.txt").read().startswith("start 44100 100"))
clear(); speak(400); wait(1, 1); say("sound on"); time.sleep(.75); speak(400); time.sleep(.3); ck("next piece shortly after: same connection", want() == 1); wait(0, 5); ck("  one player, both pieces", open("sound.txt").read().count("start") == 1 and len(heard()) == 12800, len(heard()))
time.sleep(.3); clear(); speak(600); wait(1, 1); t = wait(0, 6); ck("no answer: silent after 4 s, not asked for longer", t and 3.5 < t < 4.6 and not heard(), t)
time.sleep(.3); speak(600); wait(1, 1); say("sound off"); t = wait(0, 1); ck("refused: given up at once", t is not None and not heard())
time.sleep(.3); speak(5000); wait(1, 1); say("sound on"); time.sleep(.6); say("sound off"); t = wait(0, 2); ck("phone call while speaking: stops at once", t is not None and t < .6, t); time.sleep(.5); ck("  the rest of this piece does not come later", want() == 0)
time.sleep(4); clear(); speak(400); wait(1, 1); say("sound on"); ck("the next piece works again", wait(0, 5) is not None and len(heard()) == 6400, len(heard()))
time.sleep(.3)
for m, w in (("die", "player dies"), ("busy", "Audi has the output")):
    open("smode", "w").write(m); clear(); speak(1500); t = wait(1, 1.2); ck(w + ": the music is not touched at all", t is None); time.sleep(1.2)
open("smode", "w").write("hang"); clear(); speak(60000); wait(1, 1); say("sound on"); t = wait(0, 12); ck("player hangs: the music is back after %.1f s" % (t or 99), t is not None and t < 9, log()[-400:]); ck("  aa-hu goes on", "gets" in (say("up"), time.sleep(.3), log())[2])
speak(0); time.sleep(1); open("smode", "w").write("ok"); clear(); speak(4000); wait(1, 1); say("sound on"); time.sleep(.5); os.remove("phone"); on = want() == 1; r = p.wait(5); time.sleep(.3); clear()
ck("phone unplugged while speaking: aa-hu and the player end (the menu software then gives the connection back)", on and r in (0, 10), (on, r))
print("RESULT", "%d FAILED" % bad if bad else "all ok"); sys.exit(bad)
