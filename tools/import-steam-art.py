"""Convert locally owned Megaton weapon/HUD PNGs to original-palette tiles."""
import json, pathlib, re, struct, zlib
root = pathlib.Path(__file__).resolve().parent.parent
if not (root/'local.settings.json').exists():
    print('Local game data settings absent; using original artwork.')
    raise SystemExit(0)
grp = pathlib.Path(json.loads((root/'local.settings.json').read_text(encoding='utf-8-sig'))['gameData']['grpPath'])
steam = grp.parent
definition = steam/'duke3d-megaton.def'
if not definition.exists():
    print('Megaton artwork absent; original art remains available.')
    raise SystemExit(0)
data = grp.read_bytes(); count = struct.unpack_from('<I',data,12)[0]; off = 16+count*16
for i in range(count):
    name,size=struct.unpack_from('<12sI',data,16+i*16)
    if name.rstrip(b'\0') == b'PALETTE.DAT': palette=data[off:off+768]
    off+=size
colors=[tuple(min(255,c*4) for c in palette[i*3:i*3+3]) for i in range(255)]
memo={}
def index(rgb):
    if rgb not in memo:
        memo[rgb]=min(range(255),key=lambda i:sum((colors[i][j]-rgb[j])**2 for j in range(3)))
    return memo[rgb]
def png(path):
    data=path.read_bytes(); pos=8; packed=b''; pal=b''; alpha=b''
    while pos<len(data):
        n=struct.unpack_from('>I',data,pos)[0]; kind=data[pos+4:pos+8]; chunk=data[pos+8:pos+8+n]; pos+=n+12
        if kind==b'IHDR': w,h,depth,mode,_,_,interlace=struct.unpack('>IIBBBBB',chunk)
        elif kind==b'PLTE': pal=chunk
        elif kind==b'tRNS': alpha=chunk
        elif kind==b'IDAT': packed+=chunk
    assert depth==8 and not interlace and mode in (2,3,6), path
    bpp={2:3,3:1,6:4}[mode]; stride=w*bpp; raw=zlib.decompress(packed); rows=[]; previous=bytearray(stride)
    for y in range(h):
        f=raw[y*(stride+1)]; row=bytearray(raw[y*(stride+1)+1:(y+1)*(stride+1)])
        for x in range(stride):
            a=row[x-bpp] if x>=bpp else 0; b=previous[x]; c=previous[x-bpp] if x>=bpp else 0
            p=a+b-c; pa,pb,pc=abs(p-a),abs(p-b),abs(p-c)
            predictor=(0,a,b,(a+b)//2,a if pa<=pb and pa<=pc else b if pb<=pc else c)[f]
            row[x]=(row[x]+predictor)&255
        rows.append(row); previous=row
    pixels=bytearray(w*h)
    for y,row in enumerate(rows):
        for x in range(w):
            q=row[x*bpp:(x+1)*bpp]
            if mode==3: rgb=tuple(pal[q[0]*3:q[0]*3+3]); opacity=alpha[q[0]] if q[0]<len(alpha) else 255
            else: rgb=tuple(q[:3]); opacity=q[3] if mode==6 else 255
            pixels[x*h+y]=255 if opacity<128 else index(rgb)
    return w,h,pixels
items=[]
for tile,body in re.findall(r'tilefromtexture\s+(\d+)\s*\{([^}]+)\}',definition.read_text()):
    file=re.search(r'file\s+"([^"]+)"',body)[1]
    offsets=[int(m[1]) if (m:=re.search(k+r'\s+(-?\d+)',body)) else 0 for k in ('xoffset','yoffset')]
    items.append((int(tile),file,*offsets))
for tile,file in [(6000,'health_frame'),(6001,'ammo_frame'),(6002,'inv_frame')]+[(6010+i,f'huddigit_{i}') for i in range(10)]:
    items.append((tile,f'hires/{file}.png',0,0))
for i,file in enumerate(('firstaid_icon','steroids_icon','holoduke_icon','jetpack_icon','nightvision_icon','airtank_icon','boots_icon')):
    items.append((6020+i,f'hires/{file}.png',0,0))
output=bytearray(b'TDAS'+struct.pack('<I',len(items)))
for tile,file,x,y in items:
    w,h,pixels=png(steam/file)
    output+=struct.pack('<IHHii',tile,w,h,x,y)+pixels
out=root/'build/playable/steam-art.bin'; out.write_bytes(output)
print(f'Imported {len(items)} local weapon/HUD tiles ({len(output)} bytes). No game assets are distributed.')
