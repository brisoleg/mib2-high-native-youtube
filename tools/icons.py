"""icons.py ICON_FONT OUT: keeps only the glyphs src/ui_kit.h names (\\uXXXX escapes) and drops the tables LVGL's tiny_ttf ignores."""
import re, struct, sys
from pathlib import Path
src = Path(sys.argv[1]).read_bytes()
ui = (Path(__file__).parent.parent / 'src/ui_kit.h').read_text('utf-8')
want = {int(x, 16) for x in re.findall(r'\\u([ef][0-9a-f]{3})', ui)}
T = {}
for i in range(struct.unpack('>H', src[4:6])[0]):
    tag, _, off, n = struct.unpack('>4sIII', src[12 + i * 16:28 + i * 16]); T[tag] = src[off:off + n]
count = struct.unpack('>H', T[b'maxp'][4:6])[0]; long = struct.unpack('>h', T[b'head'][50:52])[0]
loca = struct.unpack('>%d%s' % (count + 1, 'I' if long else 'H'), T[b'loca'][:(count + 1) * (4 if long else 2)])
if not long: loca = [2 * x for x in loca]
def glyph_of(cp):
    c = T[b'cmap']
    for k in range(struct.unpack('>H', c[2:4])[0]):
        o = struct.unpack('>HHI', c[4 + k * 8:12 + k * 8])[2]
        if struct.unpack('>H', c[o:o + 2])[0] == 4:
            n = struct.unpack('>H', c[o + 6:o + 8])[0] // 2
            col = lambda j, f='H': struct.unpack('>%d%s' % (n, f), c[o + 14 + j:o + 14 + j + 2 * n])
            end, start, delta, rng = col(0), col(2 * n + 2), col(4 * n + 2, 'h'), col(6 * n + 2)
            for s in range(n):
                if start[s] <= cp <= end[s]:
                    if not rng[s]: return (cp + delta[s]) & 65535
                    p = o + 16 + 6 * n + 2 * s + rng[s] + 2 * (cp - start[s]); g = struct.unpack('>H', c[p:p + 2])[0]
                    return (g + delta[s]) & 65535 if g else 0
    return 0
keep = {}
for cp in sorted(want):
    g = glyph_of(cp)
    if not g: sys.exit('no glyph U+%04X in the icon font' % cp)
    keep[g] = cp
glyf, off = b'', []
for g in range(count):
    off.append(len(glyf))
    if g in keep or g == 0:
        d = T[b'glyf'][loca[g]:loca[g + 1]]; glyf += d + bytes(-len(d) % 4)
off.append(len(glyf))
T[b'glyf'], T[b'loca'] = glyf, struct.pack('>%dI' % (count + 1), *off)
T[b'head'] = T[b'head'][:50] + struct.pack('>h', 1) + T[b'head'][52:]
use = sorted(t for t in T if t in (b'cmap', b'glyf', b'head', b'hhea', b'hmtx', b'loca', b'maxp'))
head, body, pos = struct.pack('>IHHHH', 0x10000, len(use), 0, 0, 0), b'', 12 + 16 * len(use)
for t in use:
    head += struct.pack('>4sIII', t, 0, pos + len(body), len(T[t])); body += T[t] + bytes(-len(T[t]) % 4)
Path(sys.argv[2]).write_bytes(head + body); print('icons.ttf: %d glyphs, %d bytes' % (len(keep), len(head + body)))
