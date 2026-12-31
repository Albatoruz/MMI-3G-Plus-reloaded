"""Linked chip program (TI COFF) -> one block for the loader, start values filled in.
File: 'CPDS', load address, length, address of the function table, address of the status, checksum (sum of words), then the block.
Own code, from TI's public description of the format (SPRAAO8)."""
import re, struct, sys
b = open(sys.argv[1], 'rb').read(); mp = open(sys.argv[2]).read()
ver, n, _, _, _, opt, _, tid = struct.unpack_from('<HHIIIHHH', b, 0); assert ver == 0xc2 and tid == 0x99, (hex(ver), hex(tid))
S = []
for i in range(n):
    nm, pa, va, size, at, _, _, _, _, fl, _, _ = struct.unpack_from('<8sIIIIIIIIIHH', b, 22 + opt + 48 * i)
    S.append((nm.rstrip(b'\0').decode('latin1'), pa if pa >= 0x80000000 else va, size, at, fl))      # code for the chip's own memory: where it is kept, not where it runs
base = 0x81470080; mem = bytearray(0x7ff80); end = 0; cinit = b''
for nm, pa, size, at, fl in S:
    if nm == '.cinit': cinit = b[at:at + size]; continue
    if fl & 0x10 or not size or not base <= pa < base + len(mem): continue      # COPY sections, empty ones
    if at and not fl & 0x80: mem[pa - base:pa - base + size] = b[at:at + size]
    end = max(end, pa - base + size); print('  %-10s %08x %6d bytes' % (nm, pa, size))
o = 0
while o + 8 <= len(cinit):                                                       # records: length, address, data, to 8 bytes
    k, a = struct.unpack_from('<iI', cinit, o)
    if k == 0: break
    assert k > 0 and base <= a < base + end, (hex(a), k)
    mem[a - base:a - base + k] = cinit[o + 8:o + 8 + k]; o = (o + 8 + k + 7) & ~7
end = (end + 127) & ~127; d = bytes(mem[:end])
sym = lambda s: int(re.search(r'^([0-9a-f]{8})\s+%s\s*$' % s, mp, re.M).group(1), 16)
if '_cp_hot_load' in mp:                                                         # the kept copy must be exactly the code in the listing
    l0, r0, z0 = sym('_cp_hot_load'), sym('_cp_hot_run'), sym('_cp_hot_size'); k = 0
    for l in open(sys.argv[4]):
        m = re.match(r'([0-9a-f]{8})\s+([0-9a-f]{8})\b', l)
        if m and r0 <= int(m.group(1), 16) < r0 + z0: k += 4; assert struct.unpack_from('<I', d, int(m.group(1), 16) - r0 + l0 - base)[0] == int(m.group(2), 16), l
    assert k > z0 * 0.9, (k, z0); print('  %d bytes of it run from the memory on the chip at %08x' % (z0, r0))
h = struct.pack('<4s5I', b'CPDS', base, end, sym('_cp_hook_table'), sym('_cp_hook_stat'), sum(struct.unpack('<%dI' % (end // 4), d)) & 0xffffffff)
open(sys.argv[3], 'wb').write(h + d); print('  block %d bytes, table %08x, status %08x' % ((end,) + struct.unpack_from('<2I', h, 12)))
if len(sys.argv) > 5:                                                            # for the simulator: the listing without the start values
    skip = False
    with open(sys.argv[5], 'w') as f:
        for l in open(sys.argv[4]):
            m = re.match(r'(TEXT|DATA) Section (\S+)', l)
            if m: skip = m.group(2).startswith('.cinit')
            if not skip: f.write(l)
