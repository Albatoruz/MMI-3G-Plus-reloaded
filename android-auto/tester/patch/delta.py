"""A file as a list of pieces of the MMI's own menu software plus our changes. The MMI puts it together itself (aamake.c), so that no Audi file is on the card.
"AAP1", size of lsd.jxe, number of files; file: name (40), size, pieces; piece: place in lsd.jxe or 0xffffffff = our own bytes, length, then
our bytes, or the number of changed bytes and for each: distance from the one before (2 bytes), new value (1 byte)."""
import struct
K = 6
def index(src, outs):
    need = set()
    for d in outs:
        for p in range(len(d) - K + 1): need.add(d[p:p + K])
    idx = {}
    for p in range(len(src) - K + 1):
        k = src[p:p + K]
        if k in need:
            v = idx.setdefault(k, [])
            if len(v) < 60: v.append(p)
    return idx
def reach(src, d, p, q):
    """how far d[p:] follows src[q:], a few changed bytes allowed"""
    s = best = 0.0; n = 0; e = 0; m = min(len(d) - p, len(src) - q, 60000)
    while e < m:
        if d[p + e] == src[q + e]:
            s += 1; e += 1
            if s > best: best = s; n = e
        else:
            s -= .7; e += 1
            if best - s > 12: break
    return best, n
def pieces(src, idx, d):
    out = []; p = 0; own = bytearray()
    while p < len(d):
        b = (0.0, 0, 0)
        for q in idx.get(d[p:p + K], ()):
            s, n = reach(src, d, p, q)
            if s > b[0]: b = (s, n, q)
        if b[0] >= K:
            if own: out.append((None, bytes(own))); own = bytearray()
            out.append((b[2], d[p:p + b[1]])); p += b[1]
        else: own.append(d[p]); p += 1
    if own: out.append((None, bytes(own)))
    return [x for q, b in out for x in ([(q, b)] if q is not None else [(None, b[i:i + 60000]) for i in range(0, len(b), 60000)])]
def make(src, files):
    """files: {name: bytes} -> (patch, bytes of ours, changed bytes)"""
    idx = index(src, files.values()); o = b"AAP1" + struct.pack("<II", len(src), len(files)); mine = changed = 0; ownbytes = b""
    for n, d in files.items():
        ps = pieces(src, idx, d); o += n.encode().ljust(40, b"\0") + struct.pack("<II", len(d), len(ps)); body = []
        for q, b in ps:
            if q is None: body.append(struct.pack("<II", 0xffffffff, len(b)) + b); mine += len(b); ownbytes += b + b"\n"; continue
            ch = [(i, b[i]) for i in range(len(b)) if src[q + i] != b[i]]; last = 0; s = b""
            for i, v in ch: s += struct.pack("<HB", i - last, v); last = i
            body.append(struct.pack("<III", q, len(b), len(ch)) + s); changed += len(ch)
        o += b"".join(body)
    return o, mine, changed, ownbytes
def apply(src, patch):
    assert patch[:4] == b"AAP1"; size, nf = struct.unpack_from("<II", patch, 4); assert size == len(src); p = 12; r = {}
    for _ in range(nf):
        n = patch[p:p + 40].rstrip(b"\0").decode(); total, np = struct.unpack_from("<II", patch, p + 40); p += 48; o = bytearray()
        for _ in range(np):
            q, l = struct.unpack_from("<II", patch, p); p += 8
            if q == 0xffffffff: o += patch[p:p + l]; p += l; continue
            c, = struct.unpack_from("<I", patch, p); p += 4; b = bytearray(src[q:q + l]); at = 0
            for _ in range(c): g, v = struct.unpack_from("<HB", patch, p); p += 3; at += g; b[at] = v
            o += b
        assert len(o) == total; r[n] = bytes(o)
    return r
