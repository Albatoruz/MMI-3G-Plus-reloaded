"""Dressed H.264 (cp_dress) -> MP4 at 30 pictures/s for Audi's player: mkfilm.py IN.h264 OUT.mp4 [OUT-as-the-player-sends-it.h264]
Everything stays in the samples, also the stand-in header and the real one behind it. Own code."""
import re, struct, sys
d = open(sys.argv[1], 'rb').read(); W, H = 800, 480
p = [(m.start(), m.end()) for m in re.finditer(b'\0\0\0\1|\0\0\1', d)] + [(len(d), 0)]
N = [d[b:e].rstrip(b'\0') if e < len(d) else d[b:e] for (a, b), (e, _) in zip(p, p[1:])]
sps = next(x for x in N if x[0] & 31 == 7); pps = next(x for x in N if x[0] & 31 == 8)
S, K, cur, slice_ = [], [], [], False
for x in N:
    t = x[0] & 31
    if slice_ and (t not in (1, 5) or x[1] & 0x80): S.append(cur); cur = []; slice_ = False
    cur.append(x); slice_ |= t in (1, 5)
    if t == 5 and (not K or K[-1] != len(S) + 1): K.append(len(S) + 1)
S.append(cur); A = [b''.join(struct.pack('>I', len(x)) + x for x in s) for s in S]
B = lambda t, *c: struct.pack('>I4s', 8 + sum(map(len, c)), t) + b''.join(c)
I = lambda *v: struct.pack('>%dI' % len(v), *v)
M = I(0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000); n = len(A); dur = n * 1000 // 30
avcc = B(b'avcC', b'\1' + sps[1:4] + b'\xff\xe1' + struct.pack('>H', len(sps)) + sps + b'\1' + struct.pack('>H', len(pps)) + pps)
avc1 = B(b'avc1', I(0, 1) + bytes(16) + struct.pack('>HH', W, H) + I(0x480000, 0x480000, 0) + struct.pack('>H', 1) + bytes(32) + struct.pack('>Hh', 24, -1) + avcc)
def moov(o):
    stbl = B(b'stbl', B(b'stsd', I(0, 1), avc1), B(b'stts', I(0, 1, n, 512)), B(b'stss', I(0, len(K), *K)), B(b'stsc', I(0, 1, 1, n, 1)), B(b'stsz', I(0, 0, n, *map(len, A))), B(b'stco', I(0, 1, o)))
    minf = B(b'minf', B(b'vmhd', I(1, 0, 0)), B(b'dinf', B(b'dref', I(0, 1), B(b'url ', I(1)))), stbl)
    mdia = B(b'mdia', B(b'mdhd', I(0, 0, 0, 15360, n * 512, 0x55c40000)), B(b'hdlr', I(0, 0), b'vide', bytes(12), b'VideoHandler\0'), minf)
    return B(b'moov', B(b'mvhd', I(0, 0, 0, 1000, dur, 0x10000, 0x1000000, 0, 0) + M + bytes(24) + I(2)), B(b'trak', B(b'tkhd', I(3, 0, 0, 1, 0, dur, 0, 0, 0, 0) + M + I(W << 16, H << 16)), mdia))
f = B(b'ftyp', b'isom', I(0x200), b'isomiso2avc1mp41'); o = len(f) + len(moov(0)) + 8
open(sys.argv[2], 'wb').write(f + moov(o) + B(b'mdat', *A))
if len(sys.argv) > 3: open(sys.argv[3], 'wb').write(b''.join(b'\0\0\0\1' + x for x in [sps, pps] + N))
print(n, 'pictures, key pictures', len(K), 'biggest', max(map(len, A)))
