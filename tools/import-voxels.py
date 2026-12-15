"""Import a user's local KVX pack; never copy assets into tracked source folders."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import struct
import zipfile
import zlib

ROOT = Path(__file__).resolve().parents[1]


def md4(data):
    # RFC 1320, used by the pack's mapinfo declarations.
    length = len(data) * 8
    data += b'\x80' + b'\0' * ((55 - len(data)) % 64) + struct.pack('<Q', length)
    state = [0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476]
    def rol(x, n):
        x &= 0xffffffff
        return ((x << n) | (x >> (32 - n))) & 0xffffffff
    for off in range(0, len(data), 64):
        words = struct.unpack_from('<16I', data, off)
        a, b, c, d = state
        for rnd in range(3):
            order = (range(16), [i + j for i in range(4) for j in (0, 4, 8, 12)],
                     [0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15])[rnd]
            shifts = ((3, 7, 11, 19), (3, 5, 9, 13), (3, 9, 11, 15))[rnd]
            for step, k in enumerate(order):
                f = ((b & c) | (~b & d)) if rnd == 0 else (((b & c) | (b & d) | (c & d)) if rnd == 1 else b ^ c ^ d)
                a = rol(a + f + words[k] + (0, 0x5a827999, 0x6ed9eba1)[rnd], shifts[step % 4])
                a, b, c, d = d, a, b, c
        state = [(x + y) & 0xffffffff for x, y in zip(state, (a, b, c, d))]
    return struct.pack('<4I', *state).hex()


def strip_comments(text):
    return re.sub(r'/\*.*?\*/|//[^\r\n]*', '', text, flags=re.S)


def validate_kvx(data):
    offset = 0
    for mip in range(5):
        if offset + 28 > len(data) - 768:
            raise ValueError('KVX needs five mip levels')
        size, x, y, z, px, py, pz = struct.unpack_from('<7I', data, offset)
        if not (0 < x <= 256 and 0 < y <= 256 and 0 < z <= 256):
            raise ValueError('KVX dimensions exceed original renderer extension')
        start, end = offset + 28, offset + 4 + size
        table_size = (x + 1) * 4 + x * (y + 1) * 2
        if start + table_size > end or end > len(data) - 768:
            raise ValueError('KVX truncated tables')
        xoffs = struct.unpack_from(f'<{x+1}I', data, start)
        for xx in range(x):
            if not (table_size <= xoffs[xx] <= xoffs[xx+1] <= end - start):
                raise ValueError('KVX bad X offsets')
            ys = struct.unpack_from(f'<{y+1}H', data, start + (x+1)*4 + xx*(y+1)*2)
            for yy in range(y):
                pos, stop = start + xoffs[xx] + ys[yy], start + xoffs[xx] + ys[yy+1]
                if not (start + xoffs[xx] <= pos <= stop <= start + xoffs[xx+1]):
                    raise ValueError('KVX bad Y offsets')
                while pos < stop:
                    if pos + 3 > stop:
                        raise ValueError('KVX truncated slab')
                    zz, count = data[pos:pos+2]
                    if not count or zz + count > z or pos + 3 + count > stop:
                        raise ValueError('KVX invalid slab')
                    pos += 3 + count
        offset = end
    if offset + 768 != len(data):
        raise ValueError('KVX unexpected trailing data')


def grp_entries(path):
    with path.open('rb') as f:
        if f.read(12) != b'KenSilverman':
            raise ValueError('Invalid GRP signature')
        count, = struct.unpack('<I', f.read(4))
        directory = [struct.unpack('<12sI', f.read(16)) for _ in range(count)]
        for name, size in directory:
            raw = f.read(size)
            name = name.rstrip(b'\0').decode('ascii').upper()
            if name.endswith('.MAP'):
                yield name, raw


def map_sprite_tiles(data):
    if struct.unpack_from('<I', data)[0] != 7:
        raise ValueError('Maphacks require the original version-7 map layout')
    sectors, = struct.unpack_from('<H', data, 20)
    offset = 22 + sectors * 40
    walls, = struct.unpack_from('<H', data, offset)
    offset += 2 + walls * 32
    sprites, = struct.unpack_from('<H', data, offset)
    offset += 2
    if offset + sprites * 44 != len(data):
        raise ValueError('Invalid map sprite table')
    return [struct.unpack_from('<H', data, offset + i*44 + 14)[0] for i in range(sprites)]


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('--archive', type=Path, required=True)
    args.add_argument('--grp', type=Path)
    args.add_argument('--output', type=Path, default=ROOT / 'build/playable/voxels')
    opt = args.parse_args()
    assert md4(b'') == '31d6cfe0d16ae931b73c59d7e0c089c0'
    assert md4(b'abc') == 'a448017aaf21d8525fc10ae87aa6729d'
    grp = opt.grp or Path(json.loads((ROOT / 'local.settings.json').read_text())['gameData']['grpPath'])
    out = opt.output
    out.mkdir(parents=True, exist_ok=True)
    models, mappings, infos, included, model_rows = {}, {}, [], set(), []
    with zipfile.ZipFile(opt.archive) as pack:
        def read(name):
            path = PurePosixPath(name.replace('\\', '/'))
            if path.is_absolute() or '..' in path.parts:
                raise ValueError('Unsafe archive reference')
            return pack.read(str(path))
        def visit(name):
            if name in included:
                return
            included.add(name)
            text = strip_comments(read(name).decode('utf-8-sig'))
            # Only active includes: atomic.def is intentionally commented out.
            for inc in re.findall(r'\binclude\s+(?:"([^"]+)"|([^\s]+))', text):
                visit(inc[0] or inc[1])
            for path, body in re.findall(r'\bvoxel\s+"([^"]+)"\s*\{([^}]+)\}', text):
                tokens = body.split()
                tiles, first, last, scale, rotate = [], None, None, 1., 0
                i = 0
                while i < len(tokens):
                    key = tokens[i]; i += 1
                    if key == 'rotate':
                        rotate = 1; continue
                    if key not in ('tile', 'tile0', 'tile1', 'scale') or i == len(tokens):
                        raise ValueError(f'Unsupported voxel declaration: {body}')
                    value = tokens[i]; i += 1
                    if key == 'tile': tiles.append(int(value))
                    elif key == 'tile0': first = int(value)
                    elif key == 'tile1': last = int(value)
                    else: scale = float(value)
                if first is not None or last is not None:
                    if first is None or last is None or first > last:
                        raise ValueError('Incomplete tile range')
                    tiles.extend(range(first, last+1))
                if not tiles or not 0 < scale <= 16:
                    raise ValueError('Invalid voxel tiles/scale')
                if path not in models:
                    data = read(path); validate_kvx(data)
                    index = len(models)
                    if index >= 2048: raise ValueError('Too many voxel models')
                    models[path] = index
                    (out / f'{index:04d}.kvx').write_bytes(data)
                    model_rows.append(f'{index} {len(data)} {zlib.crc32(data)}\n')
                for tile in tiles:
                    if not 0 <= tile < 6144: raise ValueError('Invalid tile')
                    mappings[tile] = (models[path], round(scale*65536), rotate)
            for body in re.findall(r'\bmapinfo\s*\{([^}]+)\}', text):
                fields = {}
                for key, quoted, bare in re.findall(r'(mapfile|mapmd4|mhkfile)\s+(?:"([^"]+)"|(\S+))', body):
                    fields[key] = quoted or bare
                if set(fields) != {'mapfile', 'mapmd4', 'mhkfile'}: raise ValueError('Incomplete mapinfo')
                infos.append(fields)
        visit('duke3d.def')
        rows = [f'{t} {m} {s} {r}\n' for t, (m,s,r) in sorted(mappings.items())]
        (out / 'tiles.txt').write_text(''.join(rows), encoding='ascii')
        (out / 'models.txt').write_text(''.join(model_rows), encoding='ascii')
        hacks, matched = [], []
        for name, data in grp_entries(grp):
            digest = md4(data)
            matches = [i for i in infos if i['mapfile'].upper() == name and i['mapmd4'].lower() == digest]
            if not matches: continue
            original_tiles = map_sprite_tiles(data)
            text = strip_comments(read(matches[-1]['mhkfile']).decode('utf-8-sig'))
            # The shipped E2L9 hack contains a numeric value followed by a lone
            # slash before its comment. Treat only that punctuation as whitespace.
            text = re.sub(r'(?<=\d)/(?=\s|$)', ' ', text)
            text = re.sub(r'^\s*(KEYS|HIDDEN)\s*$', '', text, flags=re.M)
            tokens = text.split(); sprite = None; changes = {}
            i = 0
            while i < len(tokens):
                key = tokens[i]; i += 1
                if key == 'sprite':
                    sprite = int(tokens[i]); i += 1
                    if not 0 <= sprite < 4096: raise ValueError('Invalid maphack sprite')
                elif key in ('angoff','mdposxoff','mdposyoff','mdposzoff'):
                    if sprite is None: raise ValueError('Maphack without sprite')
                    value = int(tokens[i]); i += 1
                    changes.setdefault(sprite, [0,0,0,0,0])[('angoff','mdposxoff','mdposyoff','mdposzoff').index(key)] = value
                elif key == 'notmd':
                    if sprite is None: raise ValueError('Maphack without sprite')
                    changes.setdefault(sprite, [0,0,0,0,0])[4] = 1
                else: raise ValueError(f'Unsupported maphack token {key}')
            for sprite, values in sorted(changes.items()):
                if sprite >= len(original_tiles): raise ValueError('Maphack index exceeds original sprite table')
                hacks.append(f'{name} {zlib.crc32(data)} {len(data)} {sprite} {original_tiles[sprite]} ' + ' '.join(map(str, values)) + '\n')
            matched.append({'map':name,'md4':digest,'file':matches[-1]['mhkfile'],'sprites':len(changes)})
        (out / 'maphacks.txt').write_text(''.join(hacks), encoding='ascii')
        (out / 'pack-readme.txt').write_bytes(read('readme.txt'))
    report = {'archive':str(opt.archive),'sha256':hashlib.sha256(opt.archive.read_bytes()).hexdigest(),
              'models':len(models),'mapped_tiles':len(mappings),'active_def_files':sorted(included),'matched_maps':matched}
    (out / 'import-report.json').write_text(json.dumps(report,indent=2))
    print(f"Imported {len(models)} KVX models, {len(mappings)} tile mappings, {len(matched)} checksum-matched maps")


if __name__ == '__main__':
    main()
