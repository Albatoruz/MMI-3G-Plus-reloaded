"""PC: the phone calls aa-hu (normal wireless start), hangs up, calls again. listentest.py AA_HU_EXE WORKDIR"""
import os, socket, subprocess, sys, time
exe, wd = map(os.path.abspath, sys.argv[1:3]); os.makedirs(wd, exist_ok=True); bad = 0
p = subprocess.Popen([exe, "--cert", os.path.join(os.path.dirname(exe), "certs", "jvc"), "--capture", wd, "--port", "5391", "--loop", "--wifi", "listen:5392"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    for n in (1, 2, 3):
        end = time.time() + 8
        while True:
            try: c = socket.create_connection(("127.0.0.1", 5392), 1); break
            except OSError:
                if time.time() > end: raise
                time.sleep(.2)
        c.settimeout(6); d = c.recv(64); ok = d[:4] == bytes([0, 3, 0, 6]); bad += not ok; print("ok  " if ok else "BAD ", "call", n, d.hex(" ")); c.close()
    s = socket.create_connection(("127.0.0.1", 5391), 2); t = time.time(); s.sendall(b"quit\n"); p.wait(8); print("ok   quit %.1f s" % (time.time() - t))
finally:
    if p.poll() is None: p.kill(); bad += 1
print("RESULT", "BAD" if bad else "all ok"); sys.exit(bad)
