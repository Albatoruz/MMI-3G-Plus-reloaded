"""PC head unit for Android Auto (stage 1 prototype, no car).

Transport A: the phone's Android Auto "head unit server" through adb (TCP 127.0.0.1:5277).
Transport B (--usb): USB accessory mode (AOA), like the car (transport_usb.py).
Shows the video live in our own window (viewer.py), saves it to capture/, logs everything to logs/.

    python hu.py                      # JVC certificate, car-like view (720x432 area scaled to 800x480)
    python hu.py --cert dhu           # try the DHU certificate
    python hu.py --view full          # show the whole 800x480 stream
    python hu.py --usb                # USB accessory mode, the way the car connects (needs pyusb, WinUSB)
    python hu.py --usb --loop         # like the car: waits for the phone, reconnects after unplug/replug
The video window stays on top; after the session it keeps the last picture until you close it
(or use --close-window).
Each run leaves capture/<time>/video.h264 (raw), rec.mkv (real timing), full.mp4 and carview.mp4.

Keys in the video window or in this console window (stand-in for the MMI knob):
    Left/Right arrow = turn knob    Up/Down = DPAD up/down    Enter = press    Backspace = back
    h = home    p = play/pause    n/b = next/previous track    r = refresh picture    v = voice assistant
    q = quit
    (Escape = back too)
Commands can also be sent as text lines to 127.0.0.1:5300 (left, right, up, down, ok, back, home, refresh, quit).

Rule: nothing on the phone is changed; only adb forward (PC side) is used.
"""
import argparse
import os
import queue
import socket
import struct
import subprocess
import sys
import threading
import time

import aa_proto as P
from audio_out import PcmPlayer
import mic_in
from viewer import LiveViewer

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
ADB = os.path.join(ROOT, "tools", "android", "platform-tools", "adb.exe")
FFPLAY = os.path.join(ROOT, "tools", "ffmpeg", "bin", "ffplay.exe")
FFMPEG = os.path.join(ROOT, "tools", "ffmpeg", "bin", "ffmpeg.exe")

# What we ask the phone for (same as the car plan: UI area 720x432 in the top-left of 800x480)
MARGIN_W, MARGIN_H, DPI = 80, 48, 140


# ---- transport ------------------------------------------------------------------------------
class TcpTransport:
    def __init__(self, host, port):
        self.s = socket.create_connection((host, port), timeout=5)
        self.s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.lock = threading.Lock()

    def send(self, data):
        with self.lock:
            self.s.sendall(data)

    def recv(self, timeout):
        self.s.settimeout(timeout)
        try:
            d = self.s.recv(262144)
        except socket.timeout:
            return b""
        return d if d else None

    def close(self):
        try:
            self.s.close()
        except OSError:
            pass


# ---- video viewer ---------------------------------------------------------------------------
def make_clips(capdir):
    """rec.mkv (real timing) -> full.mp4 and carview.mp4 (720x432 area scaled to 800x480)."""
    src = os.path.join(capdir, "rec.mkv")
    if not os.path.exists(src) or os.path.getsize(src) < 1000:
        return
    inp = [FFMPEG, "-hide_banner", "-loglevel", "error", "-y", "-i", src, "-an"]
    enc = ["-c:v", "libx264", "-preset", "veryfast", "-crf", "20", "-pix_fmt", "yuv420p",
           "-fps_mode", "cfr", "-r", "30", "-movflags", "+faststart"]
    crop = ["-vf", "crop=%d:%d:0:0,scale=800:480" % (800 - MARGIN_W, 480 - MARGIN_H)]
    subprocess.run(inp + enc + [os.path.join(capdir, "full.mp4")])
    subprocess.run(inp + crop + enc + [os.path.join(capdir, "carview.mp4")])


# ---- input ----------------------------------------------------------------------------------
CMD_KEYS = {"up": P.KEY_DPAD_UP, "down": P.KEY_DPAD_DOWN, "ok": P.KEY_DPAD_CENTER,
            "back": P.KEY_BACK, "home": P.KEY_HOME, "play": P.KEY_MEDIA_PLAY_PAUSE,
            "next": P.KEY_MEDIA_NEXT, "prev": P.KEY_MEDIA_PREV, "dleft": P.KEY_DPAD_LEFT,
            "dright": P.KEY_DPAD_RIGHT, "search": P.KEY_SEARCH}


def keyboard_thread(q):
    try:
        import msvcrt
    except ImportError:
        return
    if not sys.stdin.isatty():
        return
    while True:
        c = msvcrt.getwch()
        if c in ("\x00", "\xe0"):
            c2 = msvcrt.getwch()
            q.put({"K": "left", "M": "right", "H": "up", "P": "down"}.get(c2, ""))
        else:
            q.put({"\r": "ok", "\x08": "back", "h": "home", "p": "play", "n": "next",
                   "b": "prev", "r": "refresh", "v": "search", "q": "quit"}.get(c.lower(), ""))


def command_server(q, port=5300):
    srv = socket.socket()
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", port))
    srv.listen(2)
    while True:
        c, _ = srv.accept()
        with c:
            for line in c.makefile("r"):
                q.put(line.strip().lower())


# ---- session --------------------------------------------------------------------------------
class Session:
    def __init__(self, io, log, viewer_factory, capdir):
        self.io, self.log, self.viewer_factory, self.capdir = io, log, viewer_factory, capdir
        self.viewer = None
        self.sessions = {}           # channel -> media session id
        self.vframes = self.vbytes = 0
        self.audio = {}
        self.players = {}            # channel -> PcmPlayer (PC speakers)
        self.mic_device = None       # dshow device for the AA microphone channel
        self.mic = None
        self.mic_unacked = 0
        self.mic_max_unacked = 2
        self.mic_sent = 0
        self.play_audio = True
        self.first_video = []
        self.t0 = time.time()
        self.ended = False
        self.audio_mode = "usb"

    # -- service discovery --
    def sd_response(self):
        sd = P.PB()
        # sensor channel: DRIVING_STATUS(13)
        sub = P.PB().m(1, P.PB().u(1, 13))
        sd.m(1, P.PB().u(1, P.CH_SENSOR).m(2, sub))
        # video: 800x480 (1), 30 fps (2), margins, dpi, UI area in the top-left corner
        cfg = (P.PB().u(1, 1).u(2, 2).u(3, MARGIN_W).u(4, MARGIN_H).u(5, DPI)
               .m(11, P.PB().m(1, P.PB().u(2, MARGIN_H).u(4, MARGIN_W))))
        sub = P.PB().u(1, 3).m(4, cfg).u(5, 1)
        sd.m(1, P.PB().u(1, P.CH_VIDEO).m(3, sub))
        # input: rotary + DPAD + media keys, no touch screen (rotary UI)
        sub = P.PB()
        for kc in (3, 4, 19, 20, 21, 22, 23, 65536, 84, 85, 87, 88, 126, 127):
            sub.u(1, kc)
        sd.m(1, P.PB().u(1, P.CH_INPUT).m(4, sub))
        if self.audio_mode == "usb":
            # audio over USB: speech (ch5) + system (ch6) as 16 kHz mono PCM, plus a microphone
            # descriptor (mic requests are refused). Media (ch4) is never announced.
            for ch, kind in ((P.CH_SPEECH, 1), (P.CH_SYSTEM, 2)):
                acfg = P.PB().u(1, 16000).u(2, 16).u(3, 1)
                sub = P.PB().u(1, 1).u(2, kind).m(3, acfg).u(5, 1)
                sd.m(1, P.PB().u(1, ch).m(3, sub))
            mcfg = P.PB().u(1, 16000).u(2, 16).u(3, 1)
            sd.m(1, P.PB().u(1, P.CH_MIC).m(5, P.PB().u(1, 1).m(2, mcfg).u(3, 1)))
        if self.audio_mode == "mic":
            # only the microphone descriptor: AA refuses a head unit with no audio at all
            # ("startRequiredServices failed" right after CAR.AUDIO capture setup, 2026-12-22).
            # Mic requests are refused, so the assistant should fall back to Bluetooth HFP.
            mcfg = P.PB().u(1, 16000).u(2, 16).u(3, 1)
            sd.m(1, P.PB().u(1, P.CH_MIC).m(5, P.PB().u(1, 1).m(2, mcfg).u(3, 1)))
        # audio "bt": no audio channels at all (phone refuses this, kept for tests). The phone keeps music, navigation prompts,
        # assistant and calls on the car's own Bluetooth (A2DP + HFP via the MMI): car microphone,
        # call screens and track info in the MMI and the instrument cluster stay Audi's.
        sd.s(2, "MMI3G PC").s(3, "A8 D4").s(4, "2011").s(5, "0000000001").u(6, 0)
        sd.s(7, "MMI lab").s(8, "PC prototype").s(9, "1").s(10, "0.1").u(11, 0).u(12, 0)
        self.io.send(P.CH_CONTROL, P.M_SD_RESP, bytes(sd))
        self.log("tx SERVICE_DISCOVERY_RESPONSE %d bytes (margins %dx%d -> UI %dx%d, dpi %d, audio %s)"
                 % (len(sd.b), MARGIN_W, MARGIN_H, 800 - MARGIN_W, 480 - MARGIN_H, DPI,
                    {"usb": "over USB (speech/system/mic)", "mic": "mic channel only, rest on car Bluetooth",
                     "bt": "none: car Bluetooth"}[self.audio_mode]))

    def refresh(self):
        """Ask the phone for a fresh key frame: video focus NATIVE then PROJECTED (as the CIC does)."""
        self.focus(2)
        self.focus(1)
        self.log("video refresh: focus native -> projected (phone sends a new key frame)")

    def focus(self, mode):
        self.io.send(P.CH_VIDEO, P.AV_VIDEO_FOCUS_IND, bytes(P.PB().u(1, mode).u(2, 0)))

    # -- input --
    def send_key(self, code):
        for down in (1, 0):
            ts = int((time.time() - self.t0) * 1e6) & 0xFFFFFFFF
            key = P.PB().u(1, code).u(2, down).u(3, 0).u(4, 0)
            ev = P.PB().u(1, ts).m(4, P.PB().m(1, key))
            self.io.send(P.CH_INPUT, P.INPUT_EVENT, bytes(ev))

    def send_rotary(self, delta):
        ts = int((time.time() - self.t0) * 1e6) & 0xFFFFFFFF
        rel = P.PB().u(1, P.KEY_ROTARY).u(2, delta)
        ev = P.PB().u(1, ts).m(6, P.PB().m(1, rel))
        self.io.send(P.CH_INPUT, P.INPUT_EVENT, bytes(ev))

    def command(self, cmd):
        if not cmd:
            return True
        if cmd == "quit":
            self.io.send(P.CH_CONTROL, P.M_SHUTDOWN_REQ, bytes(P.PB().u(1, 1)))
            self.log("tx SHUTDOWN_REQUEST (quit)")
            return False
        if cmd == "refresh":
            self.refresh()
            return True
        if cmd in ("left", "right"):
            self.send_rotary(-1 if cmd == "left" else 1)
        elif cmd in CMD_KEYS:
            self.send_key(CMD_KEYS[cmd])
        else:
            self.log("unknown command %r" % cmd)
            return True
        self.log("input %s" % cmd)
        return True

    # -- dispatch --
    def handle(self, ch, fl, mid, body):
        """Return False to end the session."""
        io, log = self.io, self.log
        media = mid in (P.AV_MEDIA, P.AV_MEDIA_TS) and ch in (P.CH_VIDEO, P.CH_SPEECH, P.CH_SYSTEM, P.CH_MEDIA)
        if not media:
            name = P.CONTROL_NAMES.get(mid, "") if (ch == 0 or fl & P.F_CONTROL) else ""
            log("rx ch=%d fl=0x%02x msg=0x%04x %s len=%d %s" % (ch, fl, mid, name, len(body), body[:24].hex()))
        if fl & P.F_CONTROL and mid == P.M_CH_OPEN_REQ:
            io.send(ch, P.M_CH_OPEN_RESP, bytes(P.PB().u(1, 0)), control=True)
            log("channel %d opened" % ch)
            if ch == P.CH_SENSOR:
                self.sensor_events()
            return True
        if ch == P.CH_CONTROL:
            if mid == P.M_SD_REQ:
                d = P.pb_parse(body)
                log("phone: %s" % ", ".join(v.decode("utf-8", "replace") for f in sorted(d)
                                             for v in d[f] if isinstance(v, bytes) and v.isascii()))
                self.sd_response()
            elif mid == P.M_PING_REQ:
                ts = P.pb_first(P.pb_parse(body), 1, 0)
                io.send(0, P.M_PING_RESP, bytes(P.PB().u(1, ts)))
            elif mid == P.M_AUDIO_FOCUS_REQ:
                req = P.pb_first(P.pb_parse(body), 1, 1)
                state = 3 if req == 4 else 7 if req == 3 else req
                io.send(0, P.M_AUDIO_FOCUS_RESP, bytes(P.PB().u(1, state)))
                log("audio focus request %d -> state %d" % (req, state))
            elif mid == P.M_NAV_FOCUS_REQ:
                io.send(0, P.M_NAV_FOCUS_RESP, bytes(P.PB().u(1, 2)))
            elif mid == P.M_SHUTDOWN_REQ:
                io.send(0, P.M_SHUTDOWN_RESP)
                log("phone requested shutdown")
                self.ended = True
                return False
            elif mid == P.M_SHUTDOWN_RESP:
                log("phone confirmed shutdown")
                self.ended = True
                return False
            return True
        if ch == P.CH_SENSOR and mid == P.SENSOR_START_REQ:
            io.send(ch, P.SENSOR_START_RESP, bytes(P.PB().u(1, 0)))
            self.sensor_events()
            return True
        if ch == P.CH_INPUT and mid == P.INPUT_BINDING_REQ:
            io.send(ch, P.INPUT_BINDING_RESP, bytes(P.PB().u(1, 0)))
            log("input binding accepted")
            return True
        if ch == P.CH_MIC and mid == P.MIC_REQ:
            # MicrophoneRequest {1 open, 4 max_unacked}; answer {1 session 0, 2 status 0 = OK / 1 = refused}
            d = P.pb_parse(body)
            want = P.pb_first(d, 1, 0)
            self.mic_max_unacked = max(1, P.pb_first(d, 4, 2))
            if want and self.mic_device:
                if self.mic is None:
                    self.mic = mic_in.MicCapture(FFMPEG, self.mic_device)
                    self.mic_unacked = 0
                io.send(ch, P.MIC_RESP, bytes(P.PB().u(1, 0).u(2, 0)))
                log("microphone OPEN by the phone (assistant listening): PC microphone on, max_unacked %d"
                    % self.mic_max_unacked)
            elif want:
                io.send(ch, P.MIC_RESP, bytes(P.PB().u(1, 0).u(2, 1)))
                log("microphone request refused (no microphone)")
            else:
                self.stop_mic("phone closed the microphone")
                io.send(ch, P.MIC_RESP, bytes(P.PB().u(1, 0).u(2, 0)))
            return True
        if ch == P.CH_MIC and mid == P.AV_ACK:
            self.mic_unacked = max(0, self.mic_unacked - 1)
            return True
        if ch in (P.CH_VIDEO, P.CH_SPEECH, P.CH_SYSTEM, P.CH_MEDIA):
            return self.av(ch, mid, body)
        return True

    def sensor_events(self):
        self.io.send(P.CH_SENSOR, P.SENSOR_EVENT, bytes(P.PB().m(13, P.PB().u(1, 0))))
        self.log("tx sensor event: driving status unrestricted (parked)")

    def av(self, ch, mid, body):
        io, log = self.io, self.log
        if mid == P.AV_SETUP_REQ:
            io.send(ch, P.AV_SETUP_RESP, bytes(P.PB().u(1, 2).u(2, 1).u(3, 0)))
            log("ch %d setup answered (%s)" % (ch, body.hex()))
            if ch == P.CH_VIDEO:
                self.focus(1)
                log("video focus given (projected)")
        elif mid == P.AV_START:
            self.sessions[ch] = P.pb_first(P.pb_parse(body), 1, 0)
            log("ch %d start, session %d" % (ch, self.sessions[ch]))
            if ch == P.CH_VIDEO and self.viewer is None:
                self.viewer = self.viewer_factory()
            if ch != P.CH_VIDEO and ch not in self.audio:
                self.audio[ch] = open(os.path.join(self.capdir, "audio-ch%d.pcm" % ch), "ab")
            if ch != P.CH_VIDEO and self.play_audio and ch not in self.players:
                name = {P.CH_SPEECH: "speech", P.CH_SYSTEM: "system"}.get(ch, "ch%d" % ch)
                self.players[ch] = PcmPlayer(FFPLAY, 16000, 1, name)
                log("ch %d (%s) audio -> PC speakers" % (ch, name))
        elif mid == P.AV_STOP:
            log("ch %d stop" % ch)
        elif mid == P.AV_VIDEO_FOCUS_REQ:
            mode = P.pb_first(P.pb_parse(body), 2, 1)
            self.focus(1 if mode != 2 else 2)
            log("video focus request mode %d (%s)" % (mode, "exit to car" if mode == 2 else "projected"))
        elif mid in (P.AV_MEDIA, P.AV_MEDIA_TS):
            data = body[8:] if mid == P.AV_MEDIA_TS else body
            if ch == P.CH_VIDEO:
                self.vframes += 1
                self.vbytes += len(data)
                if len(self.first_video) < 3:
                    self.first_video.append(data[:64].hex())
                    log("video msg %d id=%d len=%d: %s" % (self.vframes, mid, len(data), data[:32].hex()))
                if self.viewer:
                    self.viewer.push(data)
                if self.vframes % 150 == 0:
                    el = time.time() - self.t0
                    log("video %d msgs, %.1f MB, %.0f kbit/s avg, viewer backlog %s" % (
                        self.vframes, self.vbytes / 1e6, self.vbytes * 8 / 1000 / max(el, 1),
                        self.viewer.backlog() if self.viewer else "-"))
            elif ch in self.audio:
                self.audio[ch].write(data)
                if ch in self.players:
                    self.players[ch].push(data)
            io.send(ch, P.AV_ACK, bytes(P.PB().u(1, self.sessions.get(ch, 0)).u(2, 1)))
        return True

    def stop_mic(self, why):
        if self.mic is not None:
            self.mic.close()
            self.log("microphone closed (%s): %d chunks = %.1f s sent" % (why, self.mic_sent, self.mic_sent * 0.032))
            self.mic = None
            self.mic_sent = 0

    def pump_mic(self):
        """Send captured microphone audio: msg 0x0000 = 8-byte timestamp (us, BE) + 1024 bytes PCM."""
        if self.mic is None:
            return
        for chunk in self.mic.get_all():
            if self.mic_unacked >= self.mic_max_unacked + 4:     # phone falling behind: drop old audio
                continue
            ts = int(time.monotonic() * 1e6)
            self.io.send(P.CH_MIC, P.AV_MEDIA_TS, struct.pack(">Q", ts) + chunk)
            self.mic_unacked += 1
            self.mic_sent += 1

    def close(self):
        self.stop_mic("session end")
        for pl in self.players.values():
            pl.close()
        if self.players:
            self.log("audio played: %s" % ", ".join("ch%d %.1f s" % (c, pl.bytes / 32000.0)
                                                    for c, pl in self.players.items()))
        for f in self.audio.values():
            f.close()


class ViewerHolder:
    """One video window for the whole run, kept across sessions (replugs)."""

    def __init__(self, args, capdir, inq):
        self.args, self.capdir, self.inq, self.v = args, capdir, inq, None
        self.mic_device = None

    def __call__(self):
        if self.v is None:
            crop = (800 - MARGIN_W, 480 - MARGIN_H) if self.args.view == "car" else None
            self.v = LiveViewer(FFMPEG, self.capdir, crop, self.inq,
                                title="Android Auto on PC (%s view)" % self.args.view)
        return self.v


def run(args):
    stamp = time.strftime("%Y%m%d-%H%M%S")
    os.makedirs(os.path.join(HERE, "logs"), exist_ok=True)
    capdir = os.path.join(HERE, "capture", stamp)
    os.makedirs(capdir, exist_ok=True)
    logf = open(os.path.join(HERE, "logs", "session-%s.log" % stamp), "w", encoding="utf-8")
    t0 = time.time()

    def log(msg):
        line = "%8.3f %s" % (time.time() - t0, msg)
        print(line, flush=True)
        logf.write(line + "\n")
        logf.flush()

    log("PC head unit, cert=%s view=%s usb=%s loop=%s capture=%s" % (args.cert, args.view, args.usb, args.loop, capdir))
    inq = queue.Queue()
    viewer = ViewerHolder(args, capdir, inq)
    if not args.no_mic and args.audio == "usb":
        dev, name = mic_in.find_microphone(FFMPEG)
        viewer.mic_device = dev
        log("microphone for the assistant: %s" % (name if dev else "none found"))
    threading.Thread(target=keyboard_thread, args=(inq,), daemon=True).start()
    threading.Thread(target=command_server, args=(inq,), daemon=True).start()
    if args.usb:
        subprocess.run([ADB, "kill-server"], capture_output=True)   # adb holds the phone's WinUSB interface
        log("USB mode (accessory, like the car); adb server stopped on the PC")
    elif args.wifi:
        log("Wi-Fi mode: no cable, no adb")
    elif args.adb:
        r = subprocess.run([ADB, "forward", "tcp:%d" % args.port, "tcp:5277"], capture_output=True, text=True)
        log("adb forward tcp:%d tcp:5277 -> rc=%d %s" % (args.port, r.returncode, (r.stdout + r.stderr).strip()))

    n = 0
    stop = False
    try:
        while not stop:
            n += 1
            log("=== session %d: waiting for the phone ===" % n)
            t = connect(args, log, inq)
            if t is None:                      # user quit while waiting
                break
            t_start = time.time()
            result, stop = run_session(args, t, log, inq, viewer, capdir)
            log("=== session %d ended after %.1f s: %s ===" % (n, time.time() - t_start, result))
            if not args.loop or stop:
                break
            if args.usb:
                # AA on the phone does not restart on an accessory that is still plugged in:
                # like a car, wait for the cable to be pulled and plugged in again.
                if not wait_replug(log, inq):
                    break
            else:
                time.sleep(1.0)
    finally:
        if viewer.v is not None:
            viewer.v.close()
            make_clips(capdir)
            log("clips written: full.mp4, carview.mp4")
        log("RESULT %d session(s)" % n)
        logf.close()
        if viewer.v is not None and not args.close_window and not viewer.v.closed.is_set():
            print("Done. The video window stays open with the last picture; close it to exit.")
            viewer.v.closed.wait()


def wait_replug(log, inq):
    """Wait until the phone is unplugged (accessory gone) and plugged in again. False = user quit."""
    import transport_usb
    log("loop: unplug the phone, then plug it in again (q = quit)")
    seen_gone = False
    while True:
        st = transport_usb.phone_state()
        if st == "none" and not seen_gone:
            seen_gone = True
            log("loop: phone unplugged")
        if seen_gone and st != "none":
            log("loop: phone plugged in again (%s mode)" % st)
            time.sleep(1.0)                    # let Windows finish enumerating it
            return True
        try:
            if inq.get(timeout=0.3) == "quit":
                return False
        except queue.Empty:
            pass


def find_phone(port, net="192.168.1.", ids=range(96, 112)):
    """The car's hotspot only gives out 192.168.1.96 to .111: the first address that answers on the head unit server's port."""
    import concurrent.futures

    def ask(i):
        try:
            socket.create_connection((net + str(i), port), timeout=1.5).close()
            return net + str(i)
        except OSError:
            return None
    with concurrent.futures.ThreadPoolExecutor(16) as ex:
        return next((a for a in ex.map(ask, ids) if a), None)


def connect(args, log, inq):
    """Return a transport, retrying in loop mode until the phone is there. None = user quit."""
    while True:
        try:
            if args.usb:
                import transport_usb
                transport_usb.switch_to_accessory(log)
                return transport_usb.UsbTransport(log)
            if args.wifi:
                ip = args.wifi if args.wifi != "find" else find_phone(args.port)
                if not ip:
                    raise OSError("no phone with a running head unit server on the car's Wi-Fi")
                log("Wi-Fi: phone at %s, port %d" % (ip, args.port))
                return TcpTransport(ip, args.port)
            return TcpTransport("127.0.0.1", args.port)
        except Exception as e:  # noqa: BLE001
            log("connect: %s" % e)
            if not args.loop:
                return None
        end = time.time() + 2
        while time.time() < end:
            try:
                if inq.get(timeout=0.2) == "quit":
                    return None
            except queue.Empty:
                pass


def run_session(args, t, log, inq, viewer, capdir):
    """One AA session on transport t. Returns (result text, user asked to quit)."""
    crt = os.path.join(HERE, "certs", args.cert, "hu.crt")
    key = os.path.join(HERE, "certs", args.cert, "hu.key")
    io = P.FrameIO(t, log)
    sess = Session(io, log, viewer, capdir)
    sess.audio_mode = args.audio
    sess.play_audio = not args.mute
    sess.mic_device = viewer.mic_device
    t0 = time.time()
    result = "no response from phone"
    quit_req = False
    try:
        # 1. version
        io.send(0, P.M_VER_REQ, struct.pack(">HH", 1, 1))
        msgs = wait(io, 5)
        ch, fl, mid, body = msgs[0]
        if mid != P.M_VER_RESP or len(body) < 6:
            raise RuntimeError("unexpected first message 0x%04x %s" % (mid, body.hex()))
        maj, mnr, status = struct.unpack(">HHH", body[:6])
        log("VERSION_RESPONSE %d.%d status=%d (%s)" % (maj, mnr, status, "match" if status == 0 else "MISMATCH"))
        if status != 0:
            raise RuntimeError("version mismatch")
        result = "version ok"
        # 2. TLS
        tls = P.AATls(crt, key)
        out, done = tls.handshake_step()
        while not done:
            if out:
                io.send(0, P.M_SSL, out)
                log("tx SSL_HANDSHAKE %d bytes" % len(out))
            msgs = wait(io, 8)
            for ch, fl, mid, body in msgs:
                if mid == P.M_SSL:
                    log("rx SSL_HANDSHAKE %d bytes" % len(body))
                    out, done = tls.handshake_step(body)
                else:
                    log("rx during TLS: 0x%04x %s" % (mid, body[:32].hex()))
        if out:
            io.send(0, P.M_SSL, out)
            log("tx SSL_HANDSHAKE %d bytes (final)" % len(out))
        ver, cipher, plen = tls.info()
        log("TLS OK %s %s (phone certificate %d bytes, not verified)" % (ver, cipher[0], plen))
        result = "tls ok"
        # 3. AUTH_COMPLETE in clear, then everything encrypted
        io.send(0, P.M_AUTH, bytes(P.PB().u(1, 0)))
        io.tls = tls
        log("tx AUTH_COMPLETE; session running (q = quit)")
        last = time.time()
        running = True
        while running and not sess.ended:
            while not inq.empty():
                c = inq.get()
                if c == "quit":
                    quit_req = True
                running = sess.command(c) and running
            sess.pump_mic()
            msgs = io.poll(0.02)
            if msgs:
                last = time.time()
            for m in msgs:
                if not sess.handle(*m):
                    running = False
                    sess.ended = True
            if time.time() - last > 60:
                log("60 s without data from the phone")
                break
            if args.seconds and time.time() - t0 > args.seconds:
                log("time limit %d s reached" % args.seconds)
                quit_req = True
                sess.command("quit")
                end = time.time() + 3
                try:
                    while time.time() < end and not sess.ended:
                        for m in io.poll(0.1):
                            sess.handle(*m)
                except EOFError:
                    pass
                break
        result = "%d video messages, %.1f MB%s" % (sess.vframes, sess.vbytes / 1e6,
                                                    ", clean shutdown" if sess.ended else "")
    except EOFError:
        result = ("%d video messages, %.1f MB, clean shutdown" % (sess.vframes, sess.vbytes / 1e6)
                  if sess.ended else "phone gone / connection closed after %d video messages" % sess.vframes)
        log("connection closed (unplugged or phone ended it)")
    except Exception as e:  # noqa: BLE001 - USB errors on unplug land here too
        result = "%s: %s (after %d video messages)" % (type(e).__name__, e, sess.vframes)
        log("session error %s" % result)
    finally:
        sess.close()
        t.close()
    return result, quit_req


def wait(io, seconds):
    end = time.time() + seconds
    while time.time() < end:
        msgs = io.poll(0.1)
        if msgs:
            return msgs
    raise TimeoutError("no answer from the phone in %d s" % seconds)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--cert", default="jvc", choices=("jvc", "dhu"))
    ap.add_argument("--view", default="car", choices=("car", "full"))
    ap.add_argument("--port", type=int, default=5277)
    ap.add_argument("--usb", action="store_true", help="USB accessory mode (AOA) instead of the adb head unit server")
    ap.add_argument("--wifi", nargs="?", const="find", help="over the car's Wi-Fi: the phone's head unit server at this address (without one: look for it)")
    ap.add_argument("--no-adb", dest="adb", action="store_false", help="do not run adb forward")
    ap.add_argument("--seconds", type=int, default=0, help="stop after N seconds (tests)")
    ap.add_argument("--close-window", action="store_true", help="close the live window when the session ends")
    ap.add_argument("--audio", default="usb", choices=("usb", "mic", "bt"),
                    help="usb (default, the only set the phone accepts): speech (prompts, assistant voice) + "
                         "system sounds + mic channel over USB; music and calls stay on the car's Bluetooth. "
                         "mic / bt: mic only / no audio channels: the phone refuses both (startRequiredServices failed)")
    ap.add_argument("--no-mic", action="store_true", help="refuse the AA microphone (no PC microphone use)")
    ap.add_argument("--mute", action="store_true", help="do not play AA's prompts/system sounds on the PC speakers")
    ap.add_argument("--loop", action="store_true", help="keep waiting for the phone: new session after each unplug/replug")
    run(ap.parse_args())
