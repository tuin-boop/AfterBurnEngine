"""Read locally owned ART/Steam tiles for cached HQ4x reconstruction."""
import hashlib,json,pathlib,struct,sys
root=pathlib.Path(__file__).resolve().parents[1]
out=root/'build/texture-filter';out.mkdir(parents=True,exist_ok=True)
settings=json.loads((root/'local.settings.json').read_text(encoding='utf-8-sig'))
grp=pathlib.Path(settings['gameData']['grpPath']).read_bytes()
steam=(root/'build/playable/steam-art.bin').read_bytes() if (root/'build/playable/steam-art.bin').exists() else b''
stamp=hashlib.sha256(grp+steam+pathlib.Path(__file__).read_bytes()+(root/'tools/hq4x-art.cpp').read_bytes()+(root/'win32/shaders/hq4x-lut.rgba').read_bytes()).hexdigest()
cache=root/'build/playable/hq4x-art.bin';stampfile=out/'stamp.txt'
if cache.exists() and stampfile.exists() and stampfile.read_text()==stamp:
 (out/'pending-stamp.txt').unlink(missing_ok=True)
 print('HQ4x artwork cache current');sys.exit(0)
count=struct.unpack_from('<I',grp,12)[0];offset=16+count*16;entries={}
for i in range(count):
 name,size=struct.unpack_from('<12sI',grp,16+i*16);entries[name.rstrip(b'\0').decode().upper()]=grp[offset:offset+size];offset+=size
tiles={}
for name,data in entries.items():
 if not name.endswith('.ART'):continue
 version,total,first,last=struct.unpack_from('<4I',data);n=last-first+1
 widths=struct.unpack_from('<'+'H'*n,data,16);heights=struct.unpack_from('<'+'H'*n,data,16+n*2);position=16+n*8
 for i,(w,h) in enumerate(zip(widths,heights)):
  pixels=data[position:position+w*h];position+=w*h
  if w and h and w<=1024 and h<=1024:tiles[first+i]=(w,h,pixels)
if steam:
 assert steam[:4]==b'TDAS';n=struct.unpack_from('<I',steam,4)[0];position=8
 for _ in range(n):
  tile,w,h,x,y=struct.unpack_from('<IHHii',steam,position);position+=16
  pixels=steam[position:position+w*h];position+=w*h;tiles[tile]=(w,h,pixels)
with (out/'input.bin').open('wb') as f:
 f.write(entries['PALETTE.DAT'][:768]);f.write(struct.pack('<I',len(tiles)))
 for tile,(w,h,pixels) in sorted(tiles.items()):f.write(struct.pack('<IHH',tile,w,h));f.write(pixels)
(out/'pending-stamp.txt').write_text(stamp)
print(f'Prepared {len(tiles)} source tiles')
