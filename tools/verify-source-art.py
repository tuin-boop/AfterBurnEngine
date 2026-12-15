"""Independent checks of cached, alpha-aware source HQ4x tiles and projection."""
import json, mmap, struct
from pathlib import Path
root=Path(__file__).resolve().parents[1]
raw=(root/'build/texture-filter/input.bin').read_bytes();palette=[tuple(raw[i*3+k]*4 for k in range(3)) for i in range(256)]
lut=(root/'win32/shaders/hq4x-lut.rgba').read_bytes();n=struct.unpack_from('<I',raw,768)[0];position=772;tiles={}
for _ in range(n):
 tile,w,h=struct.unpack_from('<IHH',raw,position);position+=8;tiles[tile]=(w,h,raw[position:position+w*h]);position+=w*h
def yuv(c):
 r,g,b=(x/255 for x in c)
 return (.299072266*r+.586914062*g+.114013672*b,-.168945312*r-.331054688*g+.5*b,.5*r-.418945312*g-.0809936523*b)
values=list(map(yuv,palette))
def different(a,b):
 if a==255 or b==255:return a!=b
 return any(abs(x-y)>t for x,y,t in zip(values[a],values[b],(.188232422,.0274505615,.0235290527)))
memo={}
def quantize(rgb):
 key=tuple(min(63,max(0,int(x/4+.5))) for x in rgb)
 if key not in memo:memo[key]=min(range(255),key=lambda i:sum((key[k]*4-palette[i][k])**2 for k in range(3)))
 return memo[key]
checked=flat=alpha=0
with (root/'build/playable/hq4x-art.bin').open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as cache:
 assert cache[:4]==b'TDH4'
 selection=sorted(tiles)[::max(1,len(tiles)//50)]+[162,163,966,1009,6000,6010]
 for tile in selection:
  if tile not in tiles:continue
  w,h,pixels=tiles[tile];cw,ch,checksum,wrap_offset,clamp_offset=struct.unpack_from('<HHIII',cache,12+tile*16);assert (cw,ch)==(w,h)
  for wrapping,offset in ((True,wrap_offset),(False,clamp_offset)):
   def at(x,y):
    x=x%w if wrapping else min(w-1,max(0,x));y=y%h if wrapping else min(h-1,max(0,y));return pixels[x*h+y]
   for x,y in ((0,0),(w-1,h-1),(w//2,h//2),(w//3,h//3),(w//2,0)):
    p=[at(x+dx,y+dy) for dy in (-1,0,1) for dx in (-1,0,1)]
    pattern=sum(1<<bit for bit,k in enumerate((0,1,2,3,5,6,7,8)) if different(p[4],p[k]))
    cross=sum(1<<bit for bit,(a,b) in enumerate(((3,1),(1,5),(7,3),(5,7))) if different(p[a],p[b]))
    for sy in range(4):
     for sx in range(4):
      qx=-1 if sx<2 else 1;qy=-1 if sy<2 else 1;selected=(p[4],at(x+qx,y+qy),at(x+qx,y),at(x,y+qy))
      idx=((cross*16+sy*4+sx)*256+pattern)*4;weights=lut[idx:idx+4];total=sum(weights)
      opaque=[(c,wt) for c,wt in zip(selected,weights) if c!=255 and wt];mass=sum(wt for c,wt in opaque);expected=255
      if mass and mass*2>=total:
       ids={c for c,wt in opaque}
       expected=next(iter(ids)) if len(ids)==1 else quantize([sum(palette[c][k]*wt for c,wt in opaque)/mass for k in range(3)])
      actual=cache[offset+(x*4+sx)*(h*4)+y*4+sy];assert actual==expected,(tile,x,y,sx,sy,actual,expected)
      checked+=1
      if all(c==p[4] for c in p):assert actual==p[4];flat+=1
      if expected==255:alpha+=1
report={'source_subpixels_checked':checked,'flat_subpixels_preserved':flat,'transparent_subpixels_preserved':alpha,'source_cache_errors':0}
print(json.dumps(report,indent=2));(root/'build/verification/source-art-check.json').write_text(json.dumps(report,indent=2))
