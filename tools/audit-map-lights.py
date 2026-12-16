"""Read-only inventory of lighting fixtures and native circuits in local GRP maps."""
import argparse, csv, json, re, struct
from collections import Counter
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def archive(path):
 data=Path(path).read_bytes()
 if data[:12]!=b'KenSilverman':raise ValueError('Not a Build GRP')
 count=struct.unpack_from('<I',data,12)[0];offset=16+count*16;result={}
 for i in range(count):
  name,size=struct.unpack_from('<12sI',data,16+i*16);name=name.split(b'\0')[0].decode('ascii').upper()
  result[name]=data[offset:offset+size];offset+=size
 if offset!=len(data):raise ValueError('Invalid GRP directory')
 return result
def map_records(data):
 if struct.unpack_from('<i',data)[0]!=7:raise ValueError('Unsupported map format')
 pos=20;sets=[]
 for size in (40,32,44):
  count=struct.unpack_from('<H',data,pos)[0];pos+=2
  if pos+count*size>len(data):raise ValueError('Truncated map')
  sets.append([data[pos+i*size:pos+(i+1)*size] for i in range(count)]);pos+=count*size
 return sets
def short(data,offset):return struct.unpack_from('<h',data,offset)[0]
def main():
 parser=argparse.ArgumentParser();parser.add_argument('--grp');parser.add_argument('--output',default='build/verification/map-light-audit');args=parser.parse_args()
 grp=args.grp or json.loads((ROOT/'local.settings.json').read_text())['gameData']['grpPath']
 files=archive(grp);names={int(v):k for k,v in re.findall(r'#define\s+(\w+)\s+(\d+)',(ROOT/'upstream-original/source/NAMES.H').read_text())}
 rules={int(r[0]):r for r in csv.reader(line for line in (ROOT/'config/texture-lights.csv').read_text().splitlines() if line and not line.startswith('#'))}
 lamps={120,122,124,551,685,701,703,705,979,1020,2484,4370,4377,4550}
 broken={121:120,123:122,125:124,702:701,704:703,706:705}
 usage=Counter();controllers=Counter();rows=[];maps=0
 for name,data in sorted(files.items()):
  if not re.fullmatch(r'E\dL\d+\.MAP',name):continue
  maps+=1;sectors,walls,sprites=map_records(data);circuits={}
  for i,s in enumerate(sprites):
   if short(s,14)==1 and short(s,38) in (3,4,8,9,12):
    sect=short(s,24);kind=short(s,38);controllers[kind]+=1;circuits.setdefault(sect,[]).append(f'SE{kind}:{short(s,40)}')
  placements=[]
  for i,s in enumerate(sectors):placements.extend([('ceiling',i,i,short(s,16)),('floor',i,i,short(s,24))])
  owner={w:i for i,s in enumerate(sectors) for w in range(short(s,0),short(s,0)+short(s,2))}
  for i,w in enumerate(walls):
   placements.append(('wall',i,owner[i],short(w,16)))
   if short(w,14)&48:placements.append(('masked-wall',i,owner[i],short(w,18)))
  placements.extend(('sprite',i,short(s,24),short(s,14)) for i,s in enumerate(sprites))
  for surface,index,sect,tile in placements:
   usage[tile]+=1
   if tile not in lamps and tile not in broken:continue
   rows.append(dict(map=name,surface=surface,index=index,sector=sect,tile=tile,name=names.get(tile,str(tile)),rule='broken/off' if tile in broken else 'covered' if tile in rules else 'MISSING',controls=';'.join(circuits.get(sect,[]))))
 out=ROOT/args.output;out.parent.mkdir(parents=True,exist_ok=True)
 with out.with_suffix('.csv').open('w',newline='') as f:
  writer=csv.DictWriter(f,fieldnames=['map','surface','index','sector','tile','name','rule','controls']);writer.writeheader();writer.writerows(rows)
 missing={names.get(t,str(t)):usage[t] for t in sorted(lamps) if usage[t] and t not in rules}
 summary=dict(maps=maps,lamp_placements=len(rows),controlled_lamp_placements=sum(bool(r['controls']) for r in rows),effectors=dict(controllers),missing_lamp_families=missing,active_lamp_families={names.get(t,str(t)):usage[t] for t in sorted(lamps) if usage[t]})
 out.with_suffix('.json').write_text(json.dumps(summary,indent=2));print(json.dumps(summary,indent=2))
if __name__=='__main__':main()
