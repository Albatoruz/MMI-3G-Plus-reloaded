"""The Bluetooth half of the wireless Android Auto start, played by this laptop: tells the phone which Wi-Fi to join and where the head unit is.
bt_start.py --phone AA:BB:CC:DD:EE:FF [--ip 192.168.1.1 --port 5288 --seconds 120]      bt_start.py --selftest
Interface facts from WirelessAndroidAutoDongle (MIT). The Wi-Fi password is read from Windows' own profile and never printed."""
import argparse, ctypes as C, re, socket, struct, subprocess, sys, threading, time, uuid
AA = uuid.UUID("4de17a00-52cb-11e6-bdf4-0800200c9a66"); HSP_AG = uuid.UUID("00001112-0000-1000-8000-00805f9b34fb"); HFP_AG = uuid.UUID("0000111f-0000-1000-8000-00805f9b34fb")
NAMES = {1: "start request", 2: "asks for the Wi-Fi", 3: "Wi-Fi details", 4: "version request", 5: "version answer", 6: "connect status", 7: "start answer", 8: "ping", 9: "ping answer"}
T0 = time.time()
def log(*a): print("%7.2f" % (time.time() - T0), *a, flush=True)
def var(v):
    o = b""
    while v > 127: o += bytes([v & 127 | 128]); v >>= 7
    return o + bytes([v])
def txt(f, s): b = s.encode(); return var(f << 3 | 2) + var(len(b)) + b
def num(f, v): return var(f << 3) + var(v)
def start_msg(ip, port): return txt(1, ip) + num(2, port)
def wifi_msg(ssid, key, bssid): return txt(1, ssid) + txt(2, key) + txt(3, bssid) + num(4, 8) + num(5, 0)      # 8 = WPA2 personal, 0 = fixed access point
def send(s, i, b): s.sendall(struct.pack(">HH", len(b), i) + b); log("to phone:  ", NAMES[i], "(%d bytes)" % len(b))
def full(s, n):
    b = b""
    while len(b) < n:
        d = s.recv(n - len(b))
        if not d: raise ConnectionError("phone closed the Bluetooth connection")
        b += d
    return b
def talk(s, ip, port, wifi):
    send(s, 1, start_msg(ip, port))
    while True:
        n, i = struct.unpack(">HH", full(s, 4)); b = full(s, n); log("from phone:", NAMES.get(i, "message %d" % i), b.hex(" "))
        if i == 2: send(s, 3, wifi_msg(*wifi))
        elif i == 8: send(s, 9, b)
        elif i == 6: log("the phone", "JOINED the Wi-Fi" if b[:2] in (b"", b"\x08\x00") else "could NOT join the Wi-Fi")

class GUID(C.Structure): _fields_ = [("b", C.c_ubyte * 16)]
def guid(u): return GUID((C.c_ubyte * 16)(*u.bytes_le))
class SA(C.Structure): _pack_ = 1; _fields_ = [("fam", C.c_ushort), ("addr", C.c_ulonglong), ("svc", GUID), ("port", C.c_ulong)]
class SOCKADDR(C.Structure): _fields_ = [("p", C.c_void_p), ("n", C.c_int)]
class CSADDR(C.Structure): _fields_ = [("local", SOCKADDR), ("remote", SOCKADDR), ("type", C.c_int), ("proto", C.c_int)]
class QUERY(C.Structure):
    _fields_ = [("size", C.c_ulong), ("name", C.c_wchar_p), ("cls", C.POINTER(GUID)), ("ver", C.c_void_p), ("comment", C.c_wchar_p), ("ns", C.c_ulong), ("nsid", C.c_void_p),
                ("ctx", C.c_wchar_p), ("nproto", C.c_ulong), ("protos", C.c_void_p), ("query", C.c_wchar_p), ("ncs", C.c_ulong), ("cs", C.POINTER(CSADDR)), ("out", C.c_ulong), ("blob", C.c_void_p)]
ws = C.WinDLL("ws2_32", use_last_error=True)
def announce(channel, on=True):
    sa = SA(32, ME, GUID(), channel); cs = CSADDR(); cs.local = SOCKADDR(C.cast(C.byref(sa), C.c_void_p), C.sizeof(sa)); cs.type, cs.proto = 1, 3
    g = guid(AA); q = QUERY(); q.size = C.sizeof(q); q.name = "AA Wireless"; q.cls = C.pointer(g); q.ns = 16; q.ncs = 1; q.cs = C.pointer(cs)
    if ws.WSASetServiceW(C.byref(q), 0 if on else 2, 0): raise OSError("Windows refuses the service, error %d" % ws.WSAGetLastError())
def headset(addr, svc, name, keep):
    s = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_STREAM, socket.BTPROTO_RFCOMM); sa = SA(32, int(addr.replace(":", ""), 16), guid(svc), 0)
    ws.connect.argtypes = [C.c_size_t, C.c_void_p, C.c_int]
    if ws.connect(s.fileno(), C.byref(sa), C.sizeof(sa)): log(name, "on the phone: no, error", ws.WSAGetLastError()); s.close(); return
    log(name, "on the phone: connected"); keep.append(s)
def own_wifi():
    enc = "oem"; i = subprocess.run(["netsh", "wlan", "show", "interfaces"], capture_output=True).stdout.decode(enc, "replace")
    ssid = re.search(r"^\s+SSID\s+: (.+?)\s*$", i, re.M).group(1); bssid = re.search(r"BSSID\s+: (\S+)", i).group(1)
    k = subprocess.run(["netsh", "wlan", "show", "profile", "name=" + ssid, "key=clear"], capture_output=True).stdout.decode(enc, "replace")
    m = re.search(r"Key Content\s+: (.+?)\s*$", k, re.M)
    if not m: sys.exit("Windows has no saved password for " + ssid)
    return ssid, m.group(1), bssid.upper()
def main():
    a = argparse.ArgumentParser(); a.add_argument("--phone"); a.add_argument("--ip", default="192.168.1.1"); a.add_argument("--port", type=int, default=5288); a.add_argument("--seconds", type=int, default=120); a.add_argument("--selftest", action="store_true"); a = a.parse_args()
    srv = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_STREAM, socket.BTPROTO_RFCOMM); srv.bind(("00:00:00:00:00:00", -1)); srv.listen(2); me, ch = srv.getsockname(); global ME; ME = int(me.replace(":", ""), 16)
    announce(ch); log("Android Auto service announced on Bluetooth channel", ch)
    if a.selftest:
        announce(ch, False); srv.close(); log("and taken back")
        x, y = socket.socketpair(); r = []
        def phone():
            g = lambda: (lambda h: (h[1], full(y, h[0])))(struct.unpack(">HH", full(y, 4)))
            r.append(g()); y.sendall(b"\0\0\0\2"); r.append(g()); y.sendall(b"\0\2\0\6\x08\0"); y.close()
        t = threading.Thread(target=phone); t.start()
        try: talk(x, "192.168.1.1", 5288, ("TestNet", "secret12", "00:11:22:33:44:55"))
        except ConnectionError: pass
        t.join(); ok = r[0] == (1, b"\x0a\x0b192.168.1.1\x10\xa8\x29") and r[1] == (3, b"\x0a\x07TestNet\x12\x08secret12\x1a\x1100:11:22:33:44:55\x20\x08\x28\x00"); print("RESULT", "all ok" if ok else "BAD %r" % r); return
    wifi = own_wifi(); log("Wi-Fi to give out:", wifi[0]); keep = []; srv.settimeout(1); end = time.time() + a.seconds
    def knock():
        while time.time() < end:                      # again after each loss: the phone may be unpaired and paired meanwhile
            for u, n in ((HSP_AG, "headset link"), (HFP_AG, "hands-free link")):
                if not keep: headset(a.phone, u, n, keep)
            while keep:
                try:
                    d = keep[0].recv(256)
                    if not d: raise OSError("closed")
                    log("headset link says", d[:60])
                except OSError as e: log("headset link lost:", e); keep.clear()
            time.sleep(5)
    if a.phone: threading.Thread(target=knock, daemon=True).start()
    try:
        while time.time() < end:
            try: s, who = srv.accept()
            except socket.timeout: continue
            log("the phone opens Android Auto's Bluetooth service"); s.settimeout(max(5, end - time.time()))
            try: talk(s, a.ip, a.port, wifi)
            except OSError as e: log("Bluetooth talk ended:", e)
        log("time is up")
    finally: announce(ch, False)
main()
