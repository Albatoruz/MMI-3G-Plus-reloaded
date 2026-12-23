"""The car microphone through the whole aa-hu (PC, pretend phone and microphone): miclive.py VIEW_EXE FAKEMIC_EXE PAGES WORKDIR"""
import atexit, os, shutil, socket, struct, subprocess, sys, time
exe, mic, pages, wd = map(os.path.abspath, sys.argv[1:5]); bad = 0
shutil.rmtree(wd, ignore_errors=True); os.makedirs(wd); os.chdir(wd); open("phone", "w").close(); open("video.h264", "wb").close()
def ck(w, ok, more=""):
    global bad; bad += not ok; print("ok  " if ok else "FAIL", w, more if not ok else "")
def run(port, *x):
    f = open("log.txt", "w"); p = subprocess.Popen([exe, "--screen", "--pages", pages, "--settings", "aa.conf", "--port", str(port), *x], stdout=f, stderr=f); atexit.register(p.kill)
    for _ in range(100):
        try: return p, socket.create_connection(("127.0.0.1", port), 1)
        except OSError: time.sleep(.05)
def log(): return open("log.txt", errors="replace").read()
def listen(on): open("listen", "w").close() if on else os.remove("listen")
def said():
    d = open("said.pcm", "rb").read() if os.path.exists("said.pcm") else b""; os.path.exists("said.pcm") and os.remove("said.pcm"); return list(struct.unpack("<%dh" % (len(d) // 2), d))
def end(p, s): s.sendall(b"quit\n"); return p.wait(15)
def clean(h): return h == [((i + 1 + 32768) % 65536) - 32768 for i in range(len(h))]
p, s = run(5394, "--mic", mic); time.sleep(.6); ck("microphone off until the assistant wants it", "helper started" not in log())
listen(1); time.sleep(2); listen(0); time.sleep(.6); h = said(); ck("listening: sound arrives, complete and in order", len(h) > 16000 and clean(h), len(h)); ck("  closed afterwards", "helper stopped" in log())
n = len(said()); time.sleep(.5); ck("  nothing more is sent", n == 0 and not said())
for i in range(5): listen(1); time.sleep(.25); listen(0); time.sleep(.25)
h = said(); time.sleep(.3); ck("five quick times: still works, no helper left", log().count("helper started") == 6 and log().count("helper stopped") == 6)
open("mmode", "w").close(); listen(1); time.sleep(.8); listen(0); time.sleep(.3); ck("microphone in use: reason in the log, program goes on", "not free: Device busy" in log() and p.poll() is None and not said(), log()[-400:]); os.remove("mmode")
listen(1); time.sleep(.6); ck("ends while listening", end(p, s) == 0 and log().count("started") >= 7); os.remove("listen"); said()
p, s = run(5395); listen(1); time.sleep(.8); ck("without a microphone program: refused", "microphone refused" in log()); listen(0); end(p, s)
print("RESULT", "FAILED" if bad else "all ok"); sys.exit(bad)
