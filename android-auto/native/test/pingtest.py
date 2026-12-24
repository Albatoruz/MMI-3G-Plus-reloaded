"""PC: signs of life over Wi-Fi, against a pretend phone with real encryption. pingtest.py AA_HU_EXE WORKDIR MODE(quiet|lost|old)
quiet: sends nothing but answers, must stay 25 s; lost: stops answering, must be given up in about 6 s; old: never answers, must stay 25 s"""
import os, socket, ssl, subprocess, sys, time
exe, wd, mode = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), sys.argv[3]; os.makedirs(wd, exist_ok=True)
port = {"quiet": 5381, "lost": 5382, "old": 5383}[mode]; ip = "127.0.1.%d" % (port - 5380); crt = os.path.join(os.path.dirname(exe), "certs", "jvc")
srv = socket.create_server((ip, 5277)); srv.settimeout(10)
p = subprocess.Popen([exe, "--cert", crt, "--capture", wd, "--port", str(port), "--wifi", ip], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ok = False
try:
    c, _ = srv.accept(); c.settimeout(.2); buf = b""
    def frame():
        global buf
        while len(buf) < 4 or len(buf) < 4 + int.from_bytes(buf[2:4], "big"):
            d = c.recv(65536)
            if not d: raise ConnectionError
            buf += d
        n = 4 + int.from_bytes(buf[2:4], "big"); f, buf = buf[:n], buf[n:]; return f[0], f[1], f[4:]
    def out(ch, fl, b): c.sendall(bytes([ch, fl]) + len(b).to_bytes(2, "big") + b)
    frame(); out(0, 3, bytes([0, 2, 0, 1, 0, 7, 0, 0]))
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.set_ciphers("ALL:@SECLEVEL=0"); ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(os.path.join(crt, "hu.crt"), os.path.join(crt, "hu.key")); i, o = ssl.MemoryBIO(), ssl.MemoryBIO(); t = ctx.wrap_bio(i, o, server_side=True)
    c.settimeout(8); done = False
    while not done:
        _, _, b = frame(); i.write(b[2:])
        try: t.do_handshake(); done = True
        except ssl.SSLWantReadError: pass
        d = o.read()
        if d: out(0, 3, b"\0\3" + d)
    t0 = time.time(); answered = asked = 0; end = None; c.settimeout(.2)
    while time.time() - t0 < 25:
        try: ch, fl, b = frame()
        except socket.timeout: continue
        except OSError: end = time.time(); break
        if not fl & 8: continue
        i.write(b); m = t.read(65536)
        if m[:2] == b"\0\x0b":
            asked += 1
            if mode == "quiet" or (mode == "lost" and time.time() - t0 < 5): t.write(b"\0\x0c" + m[2:]); out(0, 11, o.read()); answered += 1; last = time.time()
    if mode == "lost": ok = end is not None and 5 < end - last < 8.5; x = "given up %.1f s after the last answer" % (end - last) if end else "still there"
    else: ok = end is None; x = "still there after 25 s" if ok else "wrongly given up after %.1f s" % (end - t0)
    print("ok  " if ok else "BAD ", mode, x, "(asked %d, answered %d)" % (asked, answered))
finally:
    if p.poll() is None: p.kill()
sys.exit(not ok)
