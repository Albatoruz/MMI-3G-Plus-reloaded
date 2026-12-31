"""The own source's music hand-over on the PC (docs/AA-AUDIO-SOURCE.md): the whole aa-hu (audio build) with the pretend phone,
and this test in the place of the long-running player (aa-player -i tcp:PORT). musictest2.py VIEWTEST_AUDIO_EXE FAKECHIP PAGES WORKDIR
Checks: every byte of the phone's music arrives in order; the connection closes at the session's end (the player stays); the next
session connects again; without a player our program goes on (no crash, no wait)."""
import atexit, os, shutil, socket, struct, subprocess, sys, threading, time
exe, chip, pages, wd = map(os.path.abspath, sys.argv[1:5]); bad = 0; procs = []; PORT = 5391; CTRL = 5392
atexit.register(lambda: [p.kill() for p in procs if p.poll() is None])
shutil.rmtree(wd, ignore_errors=True); os.makedirs(wd); os.chdir(wd)
def ck(w, ok, more=""):
    global bad; bad += not ok; print("ok  " if ok else "FAIL", w, more if not ok else "")
def log(): return open("log.txt", errors="replace").read() if os.path.exists("log.txt") else ""

class Player:                                # stands in for aa-player -i tcp:PORT
    def __init__(s):
        s.ls = socket.socket(); s.ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.ls.bind(("127.0.0.1", PORT)); s.ls.listen(1)
        s.sessions = []; threading.Thread(target=s.run, daemon=True).start()
    def run(s):
        while True:
            c, _ = s.ls.accept(); got = bytearray(); s.sessions.append(got)
            while True:
                b = c.recv(65536)
                if not b: break
                got += b
            s.sessions.append(None)               # this session's connection closed
            c.close()

def start(*extra):
    open("aa.conf", "w").write("autostart=1\n"); open("aa-media-source", "w").close()
    f = open("log.txt", "w")
    p = subprocess.Popen([exe, "--screen", "--live", "/fs/aa/LIVE.mp4", "--chip", chip, "blank25.mp4", "--unacked", "1", "--pages", pages,
                          "--settings", "aa.conf", "--port", str(CTRL), "--loop", *extra], stdout=f, stderr=subprocess.STDOUT, cwd=wd)
    procs.append(p); time.sleep(1.5); return p, f
def counting(b):                             # the pretend phone's music is a count 0, 1, 2 ... (15 bit), 16 bit little endian
    n = len(b) // 2; v = struct.unpack("<%dh" % n, bytes(b[:2 * n]))
    return all(v[i] == (i & 0x7fff) for i in range(n))

# 1 a player listens: the music arrives, in order, and the connection closes at the session's end
pl = Player(); p, f = start("--media-port", str(PORT))
open("phone", "w").close(); time.sleep(1.5); open("music", "w").write("1000"); time.sleep(2.5)
data = [x for x in pl.sessions if x is not None]
ck("the phone's music reaches the player", len(data) == 1 and len(data[0]) > 0, str([len(x) for x in data]))
ck("  all of it (1 s of 48 kHz stereo = 192000 bytes)", data and len(data[0]) == 192000, str([len(x) for x in data]))
ck("  in order, nothing lost or doubled", data and counting(data[0]))
os.remove("phone"); time.sleep(2.5)
ck("the session ends: the connection to the player closes (the player stays)", None in pl.sessions, str(pl.sessions[-1:]))
ck("  and the log says so", "the player stays" in log(), log()[-600:])
# 2 the next session connects again
open("phone", "w").close(); time.sleep(1.5); open("music", "w").write("500"); time.sleep(2)
data = [x for x in pl.sessions if x is not None]
ck("the next session connects again and its music arrives", len(data) == 2 and len(data[1]) == 96000, str([len(x) for x in data]))
os.remove("phone"); time.sleep(1)
p.terminate(); p.wait(10); f.close()
# 3 no player: our program goes on
shutil.copy("log.txt", "log1.txt")
p, f = start("--media-port", str(PORT + 10))
open("phone", "w").close(); time.sleep(1.5); open("music", "w").write("1000"); time.sleep(2.5)
ck("no player: our program goes on", p.poll() is None, log()[-400:])
ck("  and says the player does not answer (tried again only every 2 s)", 1 <= log().count("the player does not answer") <= 3, str(log().count("the player does not answer")))
os.remove("phone"); time.sleep(1); p.terminate(); p.wait(10); f.close()
print("RESULT", "all ok" if not bad else "%d PROBLEMS" % bad)
sys.exit(bad != 0)
