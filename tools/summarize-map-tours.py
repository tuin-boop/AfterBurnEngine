"""Join camera-tour log markers to native profiler frames; no game data changes."""
import argparse,csv,json,re,statistics
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser();parser.add_argument('--prefix',default='map-tour');args=parser.parse_args()
manifest=json.loads((ROOT/'build/map-tours/manifest.json').read_text());result=[];completed=[]
for m in manifest:
 base=ROOT/'build/verification'/f'{args.prefix}-{m["map"][:-4]}'
 perf=Path(str(base)+'-performance.csv');log=Path(str(base)+'-engine.log')
 if not perf.exists() or not log.exists():continue
 text=log.read_text();frames=[r for r in csv.DictReader(perf.open()) if r['frame'].isdigit() and r['render_ms']]
 poses=[]
 for line in text.splitlines():
  match=re.search(r'Camera tour: pose=(\d+) perf=(\d+) valid=(\d+) sector=(\d+)(?: camera=([-\d,]+))?',line)
  if match:poses.append(dict(index=int(match[1]),start=int(match[2]),valid=int(match[3]),sector=int(match[4]),camera=match[5] or '',fallbacks=0))
  elif poses and 'GPU world scene requires original CPU replay' in line:poses[-1]['fallbacks']+=1
 for i,p in enumerate(poses):
  end=poses[i+1]['start'] if i+1<len(poses) else p['start']+10
  warm=[r for r in frames if p['start']+3<=int(r['frame'])<end]
  if not p['valid'] or not warm:continue
  row=dict(map=m['map'],title=m['title'],pose=p['index'],sector=p['sector'],camera=p['camera'],frames=len(warm),cpu_replays=p['fallbacks'])
  for key in ('frame_ms','render_ms','world_record_ms','world_flush_ms','gpu_world_ms','gpu_wait_ms','voxels_ms','masks_ms','light_prepare_ms','actors_ms'):
   values=[float(r[key]) for r in warm if r.get(key)]
   row[key]=round(statistics.median(values),4) if values else ''
  row['worst_render_ms']=round(max(float(r['render_ms']) for r in warm),4)
  result.append(row)
 completed.append(dict(map=m['map'],logged_poses=len(poses),valid_poses=sum(p['valid'] for p in poses)))
result.sort(key=lambda r:r['render_ms'],reverse=True)
out=ROOT/'build'/f'{args.prefix}-summary.csv'
if result:
 with out.open('w',newline='') as f:w=csv.DictWriter(f,fieldnames=result[0].keys());w.writeheader();w.writerows(result)
(ROOT/'build'/f'{args.prefix}-coverage.json').write_text(json.dumps(completed,indent=2))
print(f'Completed {len(completed)}/{len(manifest)} maps, {len(result)} valid measured viewpoints; {sum(r["cpu_replays"] for r in result)} CPU replays.')
for row in result[:12]:print(f'{row["map"]} pose{row["pose"]} sector{row["sector"]}: {row["render_ms"]:.2f} ms render, {row["cpu_replays"]} replays, camera={row["camera"]}')
