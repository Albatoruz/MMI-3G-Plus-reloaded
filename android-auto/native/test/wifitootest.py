"""PC: --wifi-too with --no-usb (NEVER touch a phone on the laptop's USB: it may be the laptop's internet), the phone calls over Wi-Fi three times. wifitootest.py AA_HU_EXE WORKDIR"""
import os, socket, subprocess, sys, time
exe, wd = map(os.path.abspath, sys.argv[1:3]); os.makedirs(wd, exist_ok=True); bad = 0
DI = os.path.join(wd, "aa-diary.log"); open(DI, "w").write("x" * 17000 + "\n")      # a full diary: must be moved aside at the first new line
CAR = sys.argv[3:4] == ["car"]      # "car": without --loop, as the start script runs it: Wi-Fi sessions must follow each other all the same
p = subprocess.Popen([exe, "--cert", os.path.join(os.path.dirname(exe), "certs", "jvc"), "--capture", wd, "--port", "5391", *([] if CAR else ["--loop"]), "--settings", os.path.join(wd, "aa.conf"), "--no-usb", "--wifi-too", "listen:5392"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    for n in (1, 2, 3):
        end = time.time() + 8
        while True:
            try: c = socket.create_connection(("127.0.0.1", 5392), 1); break
            except OSError:
                if time.time() > end: raise
                time.sleep(.2)
        rf = os.path.join(wd, "wifi-ready"); t = time.time()
        c.settimeout(6); d = c.recv(64); ok = d[:4] == bytes([0, 3, 0, 6]); bad += not ok; print("ok  " if ok else "BAD ", "call", n, d.hex(" "))
        f = os.path.join(wd, "wifi-session"); ok = os.path.exists(f); bad += not ok; print("ok  " if ok else "BAD ", "  marker while the Wi-Fi session runs")
        ok = not os.path.exists(rf); bad += not ok; print("ok  " if ok else "BAD ", "  no 'ready' note while a session runs")
        c.close(); t = time.time()
        while os.path.exists(f) and time.time() - t < 10: time.sleep(.2)
        ok = not os.path.exists(f); bad += not ok; print("ok  " if ok else "BAD ", "  marker gone after it (%.1f s)" % (time.time() - t))
        t = time.time()
        while not os.path.exists(rf) and time.time() - t < 10: time.sleep(.2)
        ok = os.path.exists(rf) and open(rf).read().strip() == str(p.pid); bad += not ok; print("ok  " if ok else "BAD ", "  'ready' note with our number while waiting again (%.1f s)" % (time.time() - t))
    s = socket.create_connection(("127.0.0.1", 5391), 2); t = time.time(); s.sendall(b"quit\n"); p.wait(8); print("ok   quit %.1f s" % (time.time() - t))
    ok = not os.path.exists(os.path.join(wd, "wifi-ready")); bad += not ok; print("ok  " if ok else "BAD ", "'ready' note removed at the end")
finally:
    if p.poll() is None: p.kill(); bad += 1
d = open(DI).read() if os.path.exists(DI) else ""
ok = os.path.exists(DI + ".1") and len(d) < 4000; bad += not ok; print("ok  " if ok else "BAD ", "diary: the full one moved aside, the new one small (%d bytes)" % len(d))
need = ["MMI clock", "the phone calls", "=== session 1 ended", "=== session 3 ended", "aa-hu exit"]
ok = all(n in d for n in need) and all(l[2] == ":" and " aa-hu " in l for l in d.splitlines()); bad += not ok; print("ok  " if ok else "BAD ", "diary: start, calls, session ends, exit; clock time on every line")
ok = "USB: waiting" not in d and "video" not in d; bad += not ok; print("ok  " if ok else "BAD ", "diary: no everyday lines")
print(d)
print("RESULT", "BAD" if bad else "all ok"); sys.exit(bad)
