"""strings(1) replacement: print printable ASCII runs (>= N chars) with hex offsets.
usage: python strs.py FILE [minlen] > out.txt"""
import re, sys
data = open(sys.argv[1], 'rb').read()
n = int(sys.argv[2]) if len(sys.argv) > 2 else 5
for m in re.finditer(rb'[\x20-\x7e\t]{%d,}' % n, data):
    sys.stdout.write('%08x %s\n' % (m.start(), m.group().decode('ascii')))
