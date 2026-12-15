"""Check localized red surface wash independently of bloom and source artwork."""
import json,struct
from pathlib import Path
root=Path(__file__).resolve().parents[1]/'build/verification'
a=(root/'bleed-wrap-0-presented-frame.bmp').read_bytes()
b=(root/'bleed-wrap-150-presented-frame.bmp').read_bytes()
w,h=struct.unpack_from('<ii',a,18);h=abs(h);offset=struct.unpack_from('<I',a,10)[0]
assert (w,h)==(1280,720) and len(a)==len(b)
def rgb(buf,x,y):
 p=offset+(y*w+x)*4
 return buf[p+2],buf[p+1],buf[p]
gains={}
for name,(x1,y1,x2,y2) in {'wall':(40,100,430,440),'floor':(900,510,1080,620)}.items():
 improved=0;gain=0;brightness=set();original_levels=set()
 for y in range(y1,y2):
  for x in range(x1,x2):
   old=rgb(a,x,y);new=rgb(b,x,y)
   delta=(2*new[0]-new[1]-new[2])-(2*old[0]-old[1]-old[2])
   gain+=delta;improved+=delta>6;brightness.add(max(new));original_levels.add(max(old))
 assert improved>1000 and gain>10000,(name,improved,gain)
 # Saturated ramps have fewer entries in Duke's fixed palette than neutral
 # ramps. Preserve meaningful tonal distinctions/range rather than require
 # more red shades than the palette supplies in this material region.
 assert len(brightness)>=max(2,len(original_levels)//2),'Color wash flattened material detail'
 assert max(brightness)-min(brightness)>=(max(original_levels)-min(original_levels))/2,'Color wash lost material contrast'
 gains[name]={'stronger_red_pixels':improved,'red_chroma_gain':gain,'material_brightness_levels':len(brightness)}
hud=0
for y in range(h*185//200,h*195//200):
 for x in list(range(h*8//200,h*22//200))+list(range(h*31//200,h*45//200)):
  hud+=rgb(a,x,y)!=rgb(b,x,y)
assert hud==0
gains['opaque_hud_changed']=hud
text=json.dumps(gains,indent=2);(root/'color-bleed-surface-check.json').write_text(text);print(text)
