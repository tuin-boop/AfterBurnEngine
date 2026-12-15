"""Decode the unmodified, attributed Doom Retro masks into native Build data."""
from pathlib import Path
import struct
import zlib
import math

root = Path(__file__).resolve().parents[1]
assets = root / 'win32/assets/doomretro-blood'
rows = ['/* Doom Retro artwork: Brad Harding/contributors, GPL-3.0-or-later. */']
dimensions = []
palette = None
for i in range(12):
    data = (assets / f'BLD2{chr(65+i)}0.png').read_bytes()
    at, packed, alpha, pal = 8, b'', b'', b''
    while at < len(data):
        n = struct.unpack_from('>I', data, at)[0]
        tag, body = data[at+4:at+8], data[at+8:at+8+n]
        at += n+12
        if tag == b'IHDR':
            w, h, depth, mode, _, _, interlace = struct.unpack('>IIBBBBB', body)
        elif tag == b'PLTE': pal = body
        elif tag == b'tRNS': alpha = body
        elif tag == b'IDAT': packed += body
    assert mode == 3 and depth == 8 and len(pal) == 768
    if palette is None: palette = pal
    assert palette == pal
    raw, cursor, pixels = zlib.decompress(packed), 0, [255] * (w*h)
    passes = ((0,0,8,8),(4,0,8,8),(0,4,4,8),(2,0,4,4),(0,2,2,4),(1,0,2,2),(0,1,1,2)) if interlace else ((0,0,1,1),)
    for ox,oy,dx,dy in passes:
        pw, ph = max(0,(w-ox+dx-1)//dx), max(0,(h-oy+dy-1)//dy)
        if not pw or not ph: continue
        previous = bytearray(pw)
        for yy in range(ph):
            f, row = raw[cursor], bytearray(raw[cursor+1:cursor+1+pw]); cursor += 1+pw
            for xx in range(pw):
                a,b,c = row[xx-1] if xx else 0, previous[xx], previous[xx-1] if xx else 0
                q = a+b-c; pa,pb,pc = abs(q-a),abs(q-b),abs(q-c)
                predictors = (0,a,b,(a+b)//2,a if pa<=pb and pa<=pc else b if pb<=pc else c)
                row[xx] = (row[xx]+predictors[f]) & 255
                opacity = alpha[row[xx]] if row[xx] < len(alpha) else 255
                pixels[(oy+yy*dy)*w+ox+xx*dx] = 0 if opacity >= 128 else 255
            previous = row
    assert cursor == len(raw)
    assert any(v != 255 for v in pixels)
    rows.append(f'static const unsigned char td_retro_mask_{i}[]={{'+','.join(map(str,pixels))+'};')
    dimensions.append((w,h))
rows.append('static const unsigned char *td_retro_masks[12]={'+','.join(f'td_retro_mask_{i}' for i in range(12))+'};')
rows.append('static const unsigned char td_retro_sizes[12][2]={'+','.join('{%d,%d}' % d for d in dimensions)+'};')
colors = []
for name in ('CRRED', 'CRBLUE', 'CRGREEN'):
    table = (assets / f'{name}.lmp').read_bytes()
    assert len(table) == 256
    colors.append(tuple(palette[table[186]*3:table[186]*3+3]))
rows.append('static const unsigned char td_retro_rgb[3][3]={'+','.join('{%d,%d,%d}' % c for c in colors)+'};')
# Tuin Doom's second blood path: the irregular pools, splats and droplets.
# Ported from platform/scene3d/blood.cpp and impacts.cpp in the supplied fork.
def hash32(x):
    x &= 0xffffffff
    x ^= x >> 16; x = (x*0x7feb352d) & 0xffffffff
    x ^= x >> 15; x = (x*0x846ca68b) & 0xffffffff
    return x ^ (x >> 16)
def unit(x,y,seed):
    return (hash32((x*73856093) ^ (y*19349663) ^ seed) & 0xffffff)/16777216
def noise(x,y,cell,seed):
    x,y = x/cell,y/cell; ix,iy = math.floor(x),math.floor(y)
    fx,fy = x-ix,y-iy; fx,fy = fx*fx*(3-2*fx),fy*fy*(3-2*fy)
    a,b,c,d = unit(ix,iy,seed),unit(ix+1,iy,seed),unit(ix,iy+1,seed),unit(ix+1,iy+1,seed)
    return (a+(b-a)*fx)*(1-fy)+(c+(d-c)*fx)*fy
enhanced_sizes = []
for v in range(9):
    original = 9 if v == 8 else v
    seed = hash32(original*7919+17)
    w,h = (64,64) if v == 0 else (32,16) if v == 8 else (8,8) if v >= 5 else (32,32)
    pixels = [255]*(w*h)
    def put(x,y,shade):
        if 0 <= x < w and 0 <= y < h: pixels[y*w+x] = max(0,min(15,round(shade*15)))
    if v == 8:
        middle = h*.5
        for y in range(h):
            for x in range(w):
                along = (x+.5)/w; reach = middle*(.95-.6*along)*(.85+.3*noise(x,0,6,seed)); d = abs(y+.5-middle)
                if d >= reach: continue
                streak = noise(x*.15,y,1.5,seed^3)
                if streak >= .2+.55*along*d/reach: put(x,y,.12+.35*streak*(1-.5*along))
    elif v >= 5:
        center = w*.5; radius = 1.6+.6*(v-5)+.4*unit(0,0,seed)
        for y in range(h):
            for x in range(w):
                d = math.hypot(x+.5-center,y+.5-center)+(unit(x,y,seed)-.5)*.9
                if d < radius: put(x,y,.3+.3*(1-d/radius))
        for n in range(hash32(seed)%3,0,-1):
            a,r = unit(n,1,seed)*math.tau,radius+1+unit(n,2,seed)
            put(int(center+math.cos(a)*r),int(center+math.sin(a)*r),.35)
    else:
        pool = v == 0; center = w*.5; phase = [unit(i,original,seed)*math.tau for i in range(3)]
        for y in range(h):
            for x in range(w):
                dx,dy = x+.5-center,y+.5-center; d,a = math.hypot(dx,dy),math.atan2(dy,dx)
                edge = w*.4*(.82+.1*math.sin(2*a+phase[0])+.06*math.sin(5*a+phase[1])+.04*math.sin(9*a+phase[2])) if pool else w*.3*(.7+.22*math.sin(3*a+phase[0])+.12*math.sin(7*a+phase[1]))
                edge += (noise(x,y,4,seed)-.5)*w*.08
                if d >= edge: continue
                rim = 1-d/edge
                put(x,y,.12+.3*noise(x,y,6,seed^1)+.12*(1-rim) if pool else .25+.45*rim**.6+.2*(noise(x,y,3,seed^2)-.5))
        for n in range(3 if pool else 6+hash32(seed)%5):
            a = unit(n,1,seed)*math.tau; reach = w*(.42 if pool else .3+.17*unit(n,2,seed))
            radius = 1.5+unit(n,3,seed)*1.5 if pool else .8+unit(n,3,seed)*1.4
            shade = .35+.25*unit(n,4,seed); px,py = center+math.cos(a)*reach,center+math.sin(a)*reach
            for y in range(int(py-radius),int(py+radius)+2):
                for x in range(int(px-radius),int(px+radius)+2):
                    if math.hypot(x+.5-px,y+.5-py) < radius: put(x,y,shade*.6 if pool else shade)
    assert 0 < sum(p != 255 for p in pixels) < w*h
    rows.append(f'static const unsigned char td_enhanced_mask_{v}[]={{'+','.join(map(str,pixels))+'};')
    enhanced_sizes.append((w,h))
rows.append('static const unsigned char *td_enhanced_masks[9]={'+','.join(f'td_enhanced_mask_{i}' for i in range(9))+'};')
rows.append('static const unsigned char td_enhanced_sizes[9][2]={'+','.join('{%d,%d}' % d for d in enhanced_sizes)+'};')
(root / 'win32/retro_blood_art.h').write_text('\n'.join(rows)+'\n')
print('Doom Retro: twelve original masks decoded; source RGB', colors)
