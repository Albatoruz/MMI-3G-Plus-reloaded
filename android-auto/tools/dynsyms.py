"""dynsyms.py ELF [REGEX]: exported functions of a stripped QNX program (dynamic symbol table)"""
import struct, sys, re
d = open(sys.argv[1], 'rb').read(); rx = re.compile(sys.argv[2] if len(sys.argv) > 2 else '.')
ph, = struct.unpack_from('<I', d, 28); pn, = struct.unpack_from('<H', d, 44)
P = [struct.unpack_from('<8I', d, ph + i * 32) for i in range(pn)]
def off(v):
    for p in P:
        if p[0] == 1 and p[2] <= v < p[2] + p[4]: return p[1] + v - p[2]
    raise ValueError(hex(v))
dyn = next(p for p in P if p[0] == 2); T = {}
start = next(x for x in range(dyn[1] - 16, dyn[1] + 16, 4) if struct.unpack_from('<I', d, x)[0] == 1 and struct.unpack_from('<I', d, x + 8)[0] in (1, 12, 14, 15))   # images unpacked from the IFS are shifted by some bytes
for o in range(start, start + dyn[4] + 16, 8):
    t, v = struct.unpack_from('<II', d, o)
    if t == 0: break
    T.setdefault(t, []).append(v)
st = off(T[5][0]); sy = off(T[6][0]); n = struct.unpack_from('<I', d, off(T[4][0]) + 4)[0]
nm = lambda x: d[st + x:d.index(b'\0', st + x)].decode('latin1')
print('needs', [nm(x) for x in T.get(1, [])])
R = []
for i in range(n):
    a, v, sz, inf, oth, shn = struct.unpack_from('<IIIBBH', d, sy + i * 16)
    if shn and inf & 15 == 2 and rx.search(nm(a)): R.append((v, sz, nm(a)))
for r in sorted(R): print('%08x %5d %s' % r)
