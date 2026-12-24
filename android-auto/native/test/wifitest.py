"""PC: aa-hu over Wi-Fi against a pretend phone: found among 16 addresses, dropped, back again, silent. wifitest.py AA_HU_EXE WORKDIR"""
import os, socket, subprocess, sys, time
exe, wd = map(os.path.abspath, sys.argv[1:3]); os.makedirs(wd, exist_ok=True); bad = 0
def check(n, ok, x=""):
    global bad; bad += not ok; print("ok  " if ok else "BAD ", n, x)
srv = socket.create_server(("127.0.0.110", 5277)); srv.settimeout(12)
p = subprocess.Popen([exe, "--cert", os.path.join(os.path.dirname(exe), "certs", "jvc"), "--capture", wd, "--port", "5378", "--loop", "--wifi", "127.0.0.*"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
def log(): return open(os.path.join(wd, "aa-hu.log"), errors="replace").read()
def hello():
    c, a = srv.accept(); c.settimeout(5); return c, c.recv(64)
try:
    c, d = hello(); check("found, version request comes", d[:4] == bytes([0, 3, 0, 6]), d.hex(" ")); c.close(); time.sleep(1); check("session ended", "session 1 ended" in log())
    t = time.time(); c, d = hello(); check("back by itself", d[:2] == b"\0\3", "after %.1f s" % (time.time() - t))
    c.sendall(bytes([0, 3, 0, 8, 0, 2, 0, 1, 0, 7, 0, 0])); d = c.recv(4096); check("goes on to the encryption", len(d) > 60 and d[5] == 3, "%d bytes" % len(d))
    t = time.time(); c.settimeout(25)
    try: e = c.recv(4096)
    except OSError as x: e = x
    check("silent phone is given up", e == b"" or isinstance(e, ConnectionError), "after %.0f s" % (time.time() - t)); c.close()
    s = socket.create_connection(("127.0.0.1", 5378), 2); t = time.time(); s.sendall(b"quit\n"); p.wait(8); check("quit", True, "%.1f s" % (time.time() - t))
finally:
    if p.poll() is None: p.kill(); check("ended by itself", False)
print("\n".join(l[:120] for l in log().splitlines() if "Wi-Fi" in l or "===" in l)); print("RESULT", "BAD" if bad else "all ok"); sys.exit(bad)
