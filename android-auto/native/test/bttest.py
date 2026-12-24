"""PC test of aa-bt with a pretend Bluetooth device and phone. bttest.py EXE LIBRARY(copy of libbssservice.so)"""
import subprocess, sys, os, re, struct, tempfile, shutil, threading, time
exe, lib = map(os.path.abspath, sys.argv[1:3]); d = tempfile.mkdtemp(); raw = open(lib, "rb").read(); bad = 0
img = bytearray(0x1f3000); ph = struct.unpack_from("<I", raw, 28)[0]          # the library as it lies in memory (base 0)
for i in range(struct.unpack_from("<H", raw, 44)[0]):
    t, o, v, _, n = struct.unpack_from("<5I", raw, ph + 32 * i)
    if t == 1: img[v:v + n] = raw[o:o + n]
PREC, PREJ, PREJ2, ROOM = 0x15f834, 0x15e308, 0x15e320, 0x1f2e00
struct.pack_into("<I", img, PREC, 0x153990); struct.pack_into("<I", img, PREJ, 0x11b5c8); struct.pack_into("<I", img, PREJ2, 0x11b65c); orig = bytes(img)
A = 0x153993; R = 0x11b5c8; AA = bytes.fromhex("4de17a0052cb11e6bdf40800200c9a66"); ADDR = "02:00:00:AA:00:01"
def check(n, ok):
    global bad; print("ok  " if ok else "BAD ", n); bad += not ok
def run(mode, creds="TestNet\nsecret12\n00:11:22:33:44:55\n", secs="4", change=None):
    f = os.path.join(d, "lib"); b = bytearray(orig)
    if change: b[change] ^= 1
    open(f, "wb").write(b); start = bytes(b)
    p = subprocess.Popen([exe, f, secs], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=0)
    def hang_up():
        try: p.stdin.close()
        except OSError: pass
    threading.Timer(7 if mode == "drop" else 2.5, hang_up).start()          # no alarm() on the PC
    p.stdin.write(creds.encode()); out = []; t = threading.Thread(target=lambda: out.append(p.stdout.read())); t.start()
    closes = []; opens = []; dropped = []; os.environ["AABT_SESSION_FLAG"] = os.path.join(d, "wifi-session"); calls = []; calls_bths = []; got = b""; during = None; buf = ""; told = False; pend = None; inq = []; seen = []
    def ans(s, step=9999):
        s = (s + (";\0" if mode != "plain" else ";\n")).encode()
        for i in range(0, len(s), step): p.stdin.write(s[i:i + step])
    def data(b):
        nonlocal pend
        inq.append(b)
        if pend: give()
    def give():
        nonlocal pend
        if pend and inq: ans(("RESP AABT:%s BSS_BTHS_Read data=" + "'%s' error=READ_ERROR_NONE") % (pend, inq.pop(0).hex().upper()), 7 if mode == "split" else 9999); pend = None
    def request(): ans("EVNT AABT BSS_GAP_SERVICE_REQUEST name='x; y', address='%s', service='%s' " % (ADDR, "BTHS"))
    while True:
        try: c = p.stderr.read(1)
        except OSError: break
        if not c: break
        buf += c.decode()
        if not buf.endswith(";"): continue
        m = buf; buf = ""; calls.append(m); k = re.match(r"CALL AABT:(\d+) BSS_(?:SPPCRD|BTHS)_(\w+)|CALL AABT:(\d+) (\w+)", m)
        try:
            if not k: continue
            i, f_ = (k[1], "BSS_SPPCRD_" + k[2]) if k[1] else (k[3], k[4])
            if "BSS_BTHS_" in m: calls_bths.append(m)
            if f_ == "BSS_GAP_RegisterEvents": ans("CTRL CNFG GCFROUTER MODE=STANDARD"); ans("RESP AABT:%s %s error=BSS_GAP_ERROR_NONE" % (i, f_))
            elif f_ == "BSS_SPPCRD_Close":
                ans("RESP AABT:%s %s error=BSS_SPPCRD_ERROR_NONE" % (i, "BSS_BTHS_Close" if "BSS_BTHS_" in m else "BSS_SPPCRD_Close")); closes.append(m)
            elif f_ == "BSS_SPPCRD_Open" and "BSS_BTHS_" in m:
                ans("RESP AABT:%s BSS_BTHS_Open handle=1 error=BTHS_ERROR_NONE" % i)
            elif f_ == "BSS_SPPCRD_Open":
                opens.append(m); during = during or open(f, "rb").read()
                if mode == "full": ans("RESP AABT:%s %s handle=0 error=BSS_SPPCRD_ERROR_NO_FREE_INSTANCE" % (i, f_)); continue
                ans("RESP AABT:%s %s handle=2 error=BSS_SPPCRD_ERROR_NONE" % (i, f_)); request()
            elif f_ == "BSS_SPPCRD_Connect" and mode == "refuse1" and not seen: seen.append(m); ans("RESP AABT:%s BSS_BTHS_Connect error=BSS_BTHS_ERROR_DEFAULT" % i); request()
            elif f_ == "BSS_SPPCRD_Connect": seen.append(m); got = b""; told = False; ans("RESP AABT:%s %s error=BSS_SPPCRD_ERROR_NONE" % (i, f_.replace("SPPCRD", "BTHS") if "BSS_BTHS_" in m else f_))
            elif f_ == "BSS_SPPCRD_Read": pend = i; give()
            elif f_ == "BSS_SPPCRD_Write":
                got += bytes.fromhex(re.search(r"data='(\w+)'", m).group(1)); ans("RESP AABT:%s %s error=WRITE_ERROR_NONE" % (i, f_.replace("SPPCRD", "BTHS") if "BSS_BTHS_" in m else f_))
                n, t_ = struct.unpack(">HH", got[:4])
                if len(got) == n + 4 and t_ == 1: first = got; data(b"\0\0"); data(b"\0\2")
                elif got[len(first):][:4][2:4] == b"\0\3" and len(got) > len(first) + 4 and not inq and not told:
                    told = True
                    data(b"\0\2\0\7\x18\0\0\2\0\6\x08\0"); data(b"\0\3\0\x08abc")
                if mode == "drop" and b"\0\3\0\x09abc" in got and not dropped:            # a Wi-Fi session runs, then ends
                    dropped.append(1); fl = os.path.join(d, "wifi-session"); open(fl, "w").write("1\n"); ans("EVNT AABT NOISE x=1"); time.sleep(2.6); os.remove(fl); ans("EVNT AABT NOISE x=2")
                if mode == "again" and len(seen) == 1 and b"\0\3\0\x09abc" in got: ans("EVNT AABT BSS_%s_DISCONNECTED handle=2," % "BTHS" + " reason=BSS_DISCONNECT_REASON_REMOTE_TERMINATION"); pend = None; inq.clear(); request()
        except (OSError, ValueError): continue
    p.wait(); t.join(); return p.returncode, out[0].decode(), calls, got, during, open(f, "rb").read(), start, (seen, calls_bths, closes, opens)
WANT = b"\0\x10\0\1\x0a\x0b192.168.1.1\x10\xa8\x29"; W3 = b"\x0a\x07TestNet\x12\x08secret12\x1a\x1100:11:22:33:44:55\x20\x08\x28\x00"
for mode in ("plain", "split", "again", "bths", "refuse1"):
    e, o, c, g, du, end, st, (seen, cb, _cl, _op) = run(mode)
    check(mode + ": both messages exact, test answered", g == WANT + struct.pack(">HH", len(W3), 3) + W3 + b"\0\3\0\x09abc")
    check(mode + ": phone joined, right address", "JOINED" in o and "CONNECTED" in o and ADDR in seen[0] and "handle=1" in seen[0] and "BSS_BTHS_Connect" in seen[0] and any("BSS_BTHS_Close handle=1" in x for x in c) and len(seen) == (2 if mode in ("again", "refuse1") else 1))
    diff = [i for i in range(len(st)) if du[i] != st[i]] if du != st else []
    rec, rej, rej2 = (struct.unpack_from("<I", du, x)[0] for x in (PREC, PREJ, PREJ2)); t2 = du[rej2:rej2 + 80].split(b"\0")[0]; txt = du[rej:rej + 80].split(b"\0")[0]
    check(mode + ": record and reject text lead to our copies", du[rec:rec + 19] == b"\x35\x11\x1c" + AA and txt == b"CALL BSS_GAP_ServiceReject:%d BSS_SPPCRD_Rejecx address='%s' ;" and t2 == b"CALL BSS_GAP_ServiceReject:%d BSS_BTHS_Rejecx address='%s' ;")
    check(mode + ": nothing else changed", all(PREC <= i < PREC + 4 or PREJ <= i < PREJ + 4 or PREJ2 <= i < PREJ2 + 4 or ROOM <= i < ROOM + 192 for i in diff))
    check(mode + ": service closed and bytes back", e == 0 and end == st and any("BSS_SPPCRD_Close handle=2" in x for x in c))
    check(mode + ": password and address never printed (also not in hex)", "secret12" not in o and b"secret12".hex().upper() not in o.upper() and ADDR not in o and "00:11:22" not in o and "TestNet".encode().hex().upper() not in o.upper())
    if mode == "plain": print(o)
DURING = du
fl = os.path.join(d, "wifi-session"); open(fl, "w").write("1\n"); os.environ["AABT_SESSION_FLAG"] = fl
e, o, c, g, du, end, st, (seen, cb, cl, _op) = run("plain"); check("a Wi-Fi session runs: a reconnect gets the full start again, the offer stays", seen and g.startswith(b"\0\x10\0\1") and "full start again" in o and not cl and end == st)
os.remove(fl)
e, o, c, g, du, end, st, (seen, cb, cl, op) = run("drop", secs="9")
check("the session ended: our Bluetooth link is dropped, the phone may knock again", any("BSS_BTHS_Disconnect handle=1" in x for x in c) and "dropping our Bluetooth link" in o and not cl)
check("  at the end everything is back", end == st)
e, o, c, g, du, end, st, s = run("full"); check("no free place: says so, bytes back", "does not open" in o and end == st)
e, o, c, g, du, end, st, s = run("plain", creds="\n\n\n"); check("no Wi-Fi details: nothing changed", e == 1 and end == st and not c)
for w in (A + 5, R + 20, 0x11b670, PREC, PREJ, PREJ2, ROOM + 50, ROOM + 150):
    e, o, c, g, du, end, st, s = run("plain", change=w); check("unexpected bytes at %x: stays out" % w, e == 1 and end == st and not c)
b = bytearray(DURING); f = os.path.join(d, "u"); open(f, "wb").write(b)
r = subprocess.run([exe, f, "undo"], capture_output=True); check("undo alone", r.returncode == 0 and open(f, "rb").read() == orig)
shutil.rmtree(d); print("RESULT", "all ok" if not bad else "%d BAD" % bad); sys.exit(bad)
