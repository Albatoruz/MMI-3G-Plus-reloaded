"""Android Auto head-unit protocol pieces: frames, a tiny protobuf writer/reader, TLS over memory BIOs.

Personal-use prototype. Message layout follows the BMW CIC project's libcicaa/aa_core.c
(PolyForm Noncommercial 1.0.0, https://polyformproject.org/licenses/noncommercial/1.0.0),
which in turn follows the open-source aasdk/openauto head units. Written in Python so it can be
changed quickly; the QNX port will follow the same structure in C.
"""
import ssl
import struct

# ---- frame flags / channels / message ids --------------------------------------------------
F_FIRST, F_LAST, F_COMPLETE, F_CONTROL, F_ENC = 1, 2, 3, 4, 8

CH_CONTROL, CH_INPUT, CH_SENSOR, CH_VIDEO = 0, 1, 2, 3
CH_MEDIA, CH_SPEECH, CH_SYSTEM, CH_MIC = 4, 5, 6, 7

M_VER_REQ, M_VER_RESP, M_SSL, M_AUTH = 1, 2, 3, 4
M_SD_REQ, M_SD_RESP, M_CH_OPEN_REQ, M_CH_OPEN_RESP = 5, 6, 7, 8
M_PING_REQ, M_PING_RESP = 0x0B, 0x0C
M_NAV_FOCUS_REQ, M_NAV_FOCUS_RESP = 0x0D, 0x0E
M_SHUTDOWN_REQ, M_SHUTDOWN_RESP = 0x0F, 0x10
M_VOICE_SESSION_REQ = 0x11
M_AUDIO_FOCUS_REQ, M_AUDIO_FOCUS_RESP = 0x12, 0x13

AV_MEDIA_TS, AV_MEDIA = 0x0000, 0x0001
AV_SETUP_REQ, AV_START, AV_STOP, AV_SETUP_RESP, AV_ACK = 0x8000, 0x8001, 0x8002, 0x8003, 0x8004
MIC_REQ, MIC_RESP = 0x8005, 0x8006
AV_VIDEO_FOCUS_REQ, AV_VIDEO_FOCUS_IND = 0x8007, 0x8008
SENSOR_START_REQ, SENSOR_START_RESP, SENSOR_EVENT = 0x8001, 0x8002, 0x8003
INPUT_EVENT, INPUT_BINDING_REQ, INPUT_BINDING_RESP = 0x8001, 0x8002, 0x8003

CONTROL_NAMES = {
    1: "VERSION_REQUEST", 2: "VERSION_RESPONSE", 3: "SSL_HANDSHAKE", 4: "AUTH_COMPLETE",
    5: "SERVICE_DISCOVERY_REQUEST", 6: "SERVICE_DISCOVERY_RESPONSE",
    7: "CHANNEL_OPEN_REQUEST", 8: "CHANNEL_OPEN_RESPONSE", 0x0B: "PING_REQUEST",
    0x0C: "PING_RESPONSE", 0x0D: "NAVIGATION_FOCUS_REQUEST", 0x0F: "SHUTDOWN_REQUEST",
    0x10: "SHUTDOWN_RESPONSE", 0x11: "VOICE_SESSION_REQUEST", 0x12: "AUDIO_FOCUS_REQUEST",
}

# Android key codes used by AA
KEY_HOME, KEY_BACK = 3, 4
KEY_DPAD_UP, KEY_DPAD_DOWN, KEY_DPAD_LEFT, KEY_DPAD_RIGHT, KEY_DPAD_CENTER = 19, 20, 21, 22, 23
KEY_SEARCH, KEY_MEDIA_PLAY_PAUSE, KEY_MEDIA_NEXT, KEY_MEDIA_PREV = 84, 85, 87, 88
KEY_MEDIA_PLAY, KEY_MEDIA_PAUSE = 126, 127
KEY_ROTARY = 65536


# ---- protobuf --------------------------------------------------------------------------------
class PB:
    """Minimal protobuf writer: varints, length-delimited fields, nested messages."""

    def __init__(self):
        self.b = bytearray()

    @staticmethod
    def varint(v):
        out = bytearray()
        v &= (1 << 64) - 1          # negative int32/int64 -> 10-byte two's complement
        while True:
            c = v & 0x7F
            v >>= 7
            out.append(c | (0x80 if v else 0))
            if not v:
                return bytes(out)

    def u(self, field, v):
        self.b += self.varint(field << 3) + self.varint(v)
        return self

    def bytes_(self, field, data):
        self.b += self.varint((field << 3) | 2) + self.varint(len(data)) + bytes(data)
        return self

    def s(self, field, text):
        return self.bytes_(field, text.encode("utf-8"))

    def m(self, field, sub):
        return self.bytes_(field, sub.b)

    def __bytes__(self):
        return bytes(self.b)


def pb_parse(data):
    """Return {field: [values]}; varints as int, length-delimited as bytes. Others skipped."""
    out, i, n = {}, 0, len(data)

    def rd_var():
        nonlocal i
        v = shift = 0
        while True:
            if i >= n:
                raise ValueError("truncated varint")
            c = data[i]
            i += 1
            v |= (c & 0x7F) << shift
            shift += 7
            if not c & 0x80:
                return v

    while i < n:
        key = rd_var()
        f, wt = key >> 3, key & 7
        if wt == 0:
            val = rd_var()
        elif wt == 2:
            ln = rd_var()
            val = bytes(data[i:i + ln])
            i += ln
        elif wt == 1:
            val = data[i:i + 8]
            i += 8
        elif wt == 5:
            val = data[i:i + 4]
            i += 4
        else:
            raise ValueError("wire type %d" % wt)
        out.setdefault(f, []).append(val)
    return out


def pb_first(d, field, default=None):
    v = d.get(field)
    return v[0] if v else default


# ---- TLS (head unit is the TLS client) --------------------------------------------------------
class AATls:
    def __init__(self, crt_path, key_path):
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        ctx.check_hostname = False
        ctx.verify_mode = ssl.CERT_NONE           # phone certificate is logged, not verified
        ctx.minimum_version = ssl.TLSVersion.TLSv1_2
        ctx.maximum_version = ssl.TLSVersion.TLSv1_2
        ctx.set_ciphers("ECDHE-RSA-AES128-GCM-SHA256:ECDHE-RSA-AES256-GCM-SHA384:"
                        "AES128-GCM-SHA256:ECDHE-RSA-AES128-SHA:@SECLEVEL=1")
        ctx.load_cert_chain(crt_path, key_path)
        self.inc, self.out = ssl.MemoryBIO(), ssl.MemoryBIO()
        self.obj = ctx.wrap_bio(self.inc, self.out, server_side=False)
        self.done = False

    def handshake_step(self, incoming=b""):
        """Feed phone bytes, return (bytes_to_send, finished)."""
        if incoming:
            self.inc.write(incoming)
        try:
            self.obj.do_handshake()
            self.done = True
        except ssl.SSLWantReadError:
            pass
        return self.out.read(), self.done

    def encrypt(self, data):
        self.obj.write(data)
        return self.out.read()

    def decrypt(self, data):
        self.inc.write(data)
        parts = []
        while True:
            try:
                chunk = self.obj.read(65536)
            except ssl.SSLWantReadError:
                break
            if not chunk:
                break
            parts.append(chunk)
        return b"".join(parts)

    def info(self):
        cert = self.obj.getpeercert(binary_form=True)
        return self.obj.version(), self.obj.cipher(), len(cert) if cert else 0


# ---- frame layer ------------------------------------------------------------------------------
class FrameIO:
    """Reads/writes AA frames on a byte transport and reassembles (decrypted) messages."""

    def __init__(self, transport, log):
        self.t, self.log = transport, log
        self.rx = bytearray()
        self.tls = None            # set after AUTH_COMPLETE: frames are then encrypted
        self.parts = {}            # channel -> bytearray of the message being assembled

    def send(self, ch, msgid, body=b"", control=False):
        m = struct.pack(">H", msgid) + bytes(body)
        flags = F_COMPLETE | (F_CONTROL if control else 0)
        if self.tls is not None:
            payload = self.tls.encrypt(m)
            flags |= F_ENC
        else:
            payload = m
        if len(payload) > 0xFFFF:
            raise ValueError("message too large for one frame")
        self.t.send(struct.pack(">BBH", ch, flags, len(payload)) + payload)

    def poll(self, timeout):
        """Return a list of complete messages (ch, flags, msgid, body)."""
        data = self.t.recv(timeout)
        if data is None:
            raise EOFError("transport closed")
        self.rx += data
        msgs = []
        while len(self.rx) >= 4:
            ch, fl, sz = struct.unpack_from(">BBH", self.rx)
            hdr = 8 if (fl & F_COMPLETE) == F_FIRST else 4
            if len(self.rx) < hdr + sz:
                break
            payload = bytes(self.rx[hdr:hdr + sz])
            del self.rx[:hdr + sz]
            if fl & F_ENC:
                if self.tls is None:
                    self.log("skipped encrypted frame before TLS")
                    continue
                payload = self.tls.decrypt(payload)
            buf = self.parts.setdefault(ch, bytearray())
            if (fl & F_COMPLETE) in (F_FIRST, F_COMPLETE):
                buf.clear()
            buf += payload
            if fl & F_LAST:
                m = bytes(buf)
                buf.clear()
                if len(m) >= 2:
                    msgs.append((ch, fl, (m[0] << 8) | m[1], m[2:]))
        return msgs
