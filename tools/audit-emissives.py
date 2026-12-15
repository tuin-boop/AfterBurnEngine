"""Read-only GRP/ART audit of display, panel, lamp and animated-picture families."""
import collections
import csv
import json
import pathlib
import re
import struct
import sys

root = pathlib.Path(__file__).resolve().parent.parent
out = root / 'build' / 'verification'
out.mkdir(parents=True, exist_ok=True)
settings = json.loads((root / 'local.settings.json').read_text(encoding='utf-8-sig'))
data = pathlib.Path(settings['gameData']['grpPath']).read_bytes()
count = struct.unpack_from('<I', data, 12)[0]
offset = 16 + count * 16
entries = {}
for i in range(count):
    raw, size = struct.unpack_from('<12sI', data, 16 + i * 16)
    entries[raw.rstrip(b'\0').decode()] = data[offset:offset + size]
    offset += size
names = collections.defaultdict(list)
for name, tile in re.findall(r'^#define\s+(\w+)\s+(\d+)', (root / 'upstream-original/source/NAMES.H').read_text(), re.M):
    names[int(tile)].append(name)
tiles = {}
for name, art in entries.items():
    if not name.endswith('.ART'):
        continue
    _, _, first, last = struct.unpack_from('<4I', art)
    n = last - first + 1
    widths = struct.unpack_from(f'<{n}h', art, 16)
    heights = struct.unpack_from(f'<{n}h', art, 16 + 2 * n)
    flags = struct.unpack_from(f'<{n}I', art, 16 + 4 * n)
    offset = 16 + 8 * n
    for i, (w, h) in enumerate(zip(widths, heights)):
        tiles[first + i] = (w, h, flags[i], art[offset:offset + w * h])
        offset += w * h
usage = collections.defaultdict(set)
for name, m in entries.items():
    if not name.endswith('.MAP') or len(m) < 22 or struct.unpack_from('<I', m)[0] != 7:
        continue
    ns = struct.unpack_from('<h', m, 20)[0]
    for i in range(ns):
        for field in (16, 24):
            usage[struct.unpack_from('<h', m, 22 + i * 40 + field)[0]].add(name)
    p = 22 + ns * 40
    nw = struct.unpack_from('<h', m, p)[0]
    for i in range(nw):
        for field in (16, 18):
            usage[struct.unpack_from('<h', m, p + 2 + i * 32 + field)[0]].add(name)
    p += 2 + nw * 32
    for i in range(struct.unpack_from('<h', m, p)[0]):
        usage[struct.unpack_from('<h', m, p + 2 + i * 44 + 14)[0]].add(name)
candidates = set(t for t, ns in names.items() if any(re.search(r'SCREEN|FEMPIC|TECHWALL|^ATM|NEON|LIGHT', n) for n in ns))
candidates.update((100, 871, 872, 966))
controls = {t for t, ns in names.items() if any(re.search(r'SWITCH|NUKEBUTTON', n) for n in ns) and t >= 100}
candidates.update(controls)
candidates.update(t + i for t in controls for i in range(4 if t == 146 else 2))
if '--controls' in sys.argv:
    candidates = {t + i for t in controls for i in range(4 if t == 146 else 2)}
if '--tiles' in sys.argv:
    candidates={int(t) for t in sys.argv[sys.argv.index('--tiles')+1].split(',')}
if '--map' in sys.argv:
    map_name = sys.argv[sys.argv.index('--map') + 1].upper()
    candidates = {t for t, maps in usage.items() if map_name in maps}
for tile in list(candidates):
    flags = tiles.get(tile, (0, 0, 0, b''))[2]
    if flags & 192:
        direction = -1 if flags & 192 == 192 else 1
        candidates.update(tile + direction * i for i in range((flags & 63) + 1))
candidates = sorted(t for t in candidates if t in tiles and tiles[t][0] and tiles[t][1])
rows = []
for t in candidates:
    w, h, flags, pixels = tiles[t]
    rows.append(dict(tile=t, name=' / '.join(names[t]), width=w, height=h,
                     animation_frames=(flags & 63) + 1 if flags & 192 else 1,
                     animation_type=flags & 192, speed=(flags >> 24) & 15,
                     map_count=len(usage[t]), maps=' '.join(sorted(usage[t]))))
with (out / 'emissive-audit.csv').open('w', newline='') as f:
    writer = csv.DictWriter(f, fieldnames=rows[0].keys())
    writer.writeheader()
    writer.writerows(rows)
# Contact sheet is only an inspection artifact; no commercial art is packaged.
pal = entries['PALETTE.DAT']
digits = ['111101101101111', '010110010010111', '111001111100111', '111001111001111', '101101111001001',
          '111100111001111', '111100111101111', '111001001001001', '111101111101111', '111101111001111']
W, H = 960, ((len(candidates) + 7) // 8) * 112
sheet = bytearray(W * H * 3)
for slot, t in enumerate(candidates):
    w, h, _, pixels = tiles[t]
    left, top = slot % 8 * 120, slot // 8 * 112
    for j, ch in enumerate(str(t)):
        for y in range(5):
            for x in range(3):
                if digits[int(ch)][y * 3 + x] == '1':
                    for yy in range(2):
                        for xx in range(2):
                            p = ((top + y * 2 + yy) * W + left + j * 9 + x * 2 + xx) * 3
                            sheet[p:p + 3] = b'\xff\xff\xff'
    scale = min(116 / w, 94 / h)
    for y in range(int(h * scale)):
        for x in range(int(w * scale)):
            idx = pixels[int(x / scale) * h + int(y / scale)]
            p = ((top + 14 + y) * W + left + x) * 3
            sheet[p:p + 3] = bytes(min(255, pal[idx * 3 + c] * 4) for c in (2, 1, 0))
header = struct.pack('<2sIHHI', b'BM', 54 + len(sheet), 0, 0, 54)
header += struct.pack('<IiiHHIIiiII', 40, W, -H, 1, 24, 0, len(sheet), 0, 0, 0, 0)
(out / 'emissive-contact.bmp').write_bytes(header + sheet)
print(f'Audited {len(tiles)} ART tiles, {len(candidates)} candidate/frame tiles, {sum(n.endswith(".MAP") for n in entries)} maps.')
for r in rows:
    if r['animation_frames'] > 1 or re.search(r'SCREENBREAK|FEMPIC|VIEWSCREEN|ATM', r['name']):
        print(r['tile'], r['name'], 'frames', r['animation_frames'], 'maps', r['map_count'])
