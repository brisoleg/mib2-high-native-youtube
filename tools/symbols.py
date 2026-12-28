"""Prints the function names a firmware library exports, one a line. usage: symbols.py LIBRARY > tools/unit-NAME.txt"""
import struct
import sys

d = open(sys.argv[1], 'rb').read()
phoff, = struct.unpack_from('<I', d, 28)
count, = struct.unpack_from('<H', d, 44)
heads = [struct.unpack_from('<8I', d, phoff + 32 * i) for i in range(count)]
load = [h for h in heads if h[0] == 1]


def at(address):
    for h in load:
        if h[2] <= address < h[2] + h[4]:
            return address - h[2] + h[1]
    raise SystemExit('address %x outside the file' % address)


dyn = {}
pos = next(h for h in heads if h[0] == 2)[1]
while True:
    tag, value = struct.unpack_from('<2I', d, pos)
    if not tag:
        break
    dyn.setdefault(tag, value)
    pos += 8
symbols, strings = at(dyn[6]), at(dyn[5])
total = struct.unpack_from('<2I', d, at(dyn[4]))[1]
names = set()
for i in range(total):
    name, value, size, info, other, section = struct.unpack_from('<3I2BH', d, symbols + 16 * i)
    if section and info & 15 in (0, 2) and info >> 4 and name:
        s = d[strings + name:d.index(b'\0', strings + name)].decode('latin1')
        if not s.startswith(('__aeabi', '_init', '_fini', '__bss', '__end', '_end', '__data', '_btext', '_start')):
            names.add(s)
print('\n'.join(sorted(names)))
