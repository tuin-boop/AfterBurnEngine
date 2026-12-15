"""Check real GPU 4x output against the upstream HQ4x pattern/LUT algorithm."""
import json
import struct
from pathlib import Path

root = Path(__file__).resolve().parents[1]
artifacts = root / 'build/verification'
source = (artifacts / 'hq4x-reference-original-engine-frame.bmp').read_bytes()
output = (artifacts / 'hq4x-reference-upscaled-frame.bmp').read_bytes()
lut = (root / 'win32/shaders/hq4x-lut.rgba').read_bytes()
start = struct.unpack_from('<I', source, 10)[0]
offset = struct.unpack_from('<I', output, 10)[0]
w, h = struct.unpack_from('<ii', source, 18)
ow, oh = struct.unpack_from('<ii', output, 18)
assert h < 0 and oh == h * 4 and ow == w * 4
h = -h
pitch = (w + 3) & ~3
palette = [tuple(source[54+i*4+c] for c in (2, 1, 0)) for i in range(256)]

def pixel(x, y):
    return palette[source[start + min(h-1, max(0, y))*pitch + min(w-1, max(0, x))]]

def yuv(c):
    r, g, b = (v/255.0 for v in c)
    # Match the half-precision constants baked into the upstream GLSL
    # translation, including decisions exactly at the original 6/7 thresholds.
    return (.299072266*r+.586914062*g+.114013672*b,
            -.168945312*r-.331054688*g+.5*b,
            .5*r-.418945312*g-.0809936523*b)

def different(a, b):
    return any(abs(x-y) > t for x, y, t in zip(a, b, (.188232422, .0274505615, .0235290527)))

checked = changed = flat = max_error = 0
for y in range(0, h, 11):
    for x in range(0, w, 13):
        colors = [pixel(x+dx, y+dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1)]
        values = list(map(yuv, colors))
        pattern = sum((1 << bit) for bit, n in enumerate((0, 1, 2, 3, 5, 6, 7, 8))
                      if different(values[4], values[n]))
        cross = sum((1 << bit) for bit, (a, b) in enumerate(((3, 1), (1, 5), (7, 3), (5, 7)))
                    if different(values[a], values[b]))
        for sy in range(4):
            for sx in range(4):
                qx, qy = (-1 if sx < 2 else 1), (-1 if sy < 2 else 1)
                selected = (pixel(x, y), pixel(x+qx, y+qy), pixel(x+qx, y), pixel(x, y+qy))
                at = ((cross*16+sy*4+sx)*256+pattern)*4
                weights = lut[at:at+4]
                total = sum(weights)
                assert total > 0
                expected = [sum(c[k]*weight for c, weight in zip(selected, weights))/total for k in range(3)]
                p = offset + ((y*4+sy)*ow+x*4+sx)*4
                actual = [output[p+c] for c in (2, 1, 0)]
                error = max(abs(a-e) for a, e in zip(actual, expected))
                max_error = max(max_error, error)
                assert error <= 1.01, (x, y, sx, sy, actual, expected, pattern, cross)
                checked += 1
                changed += tuple(actual) != colors[4]
                if all(c == colors[4] for c in colors):
                    assert tuple(actual) == colors[4], 'HQ4x blurred a flat region'
                    flat += 1
assert changed > 100 and flat > 100
report = {'hq4x_subpixels_checked': checked, 'reconstructed_subpixels': changed,
          'flat_subpixels_preserved': flat, 'max_channel_error': round(max_error, 6),
          'cpu_reference_errors': 0}
text = json.dumps(report, indent=2)
(artifacts / 'hq4x-reference-check.json').write_text(text)
print(text)
