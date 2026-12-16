"""Create bounded, spatially spread camera tours from the user's local GRP."""
import json, math, re, runpy, struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
reader = runpy.run_path(str(ROOT / 'tools/audit-map-lights.py'))
archive = reader['archive'](json.loads((ROOT / 'local.settings.json').read_text())['gameData']['grpPath'])
short = reader['short']
output = ROOT / 'build/map-tours'
output.mkdir(parents=True, exist_ok=True)
manifest = []
titles = {m.group(1).upper(): m.group(2).strip() for m in re.finditer(r'^definelevelname\s+\d+\s+\d+\s+(\S+\.map)\s+\S+\s+\S+\s+(.+)$', archive['USER.CON'].decode('latin1'), re.M|re.I)}

for name in sorted((n for n in archive if re.fullmatch(r'E[1-4]L\d+\.MAP', n)),
                   key=lambda n: tuple(map(int, re.findall(r'\d+', n)))):
    data = archive[name]
    sectors, walls, sprites = reader['map_records'](data)
    points = [struct.unpack_from('<ii', wall) for wall in walls]
    candidates = []
    def inside(x, y, indices):
        value = False
        for wi in indices:
            a, b = points[wi], points[short(walls[wi], 8)]
            if (a[1] > y) != (b[1] > y) and x < a[0] + (b[0]-a[0])*(y-a[1])/(b[1]-a[1]):
                value = not value
        return value
    for si, sector in enumerate(sectors):
        ceiling, floor = struct.unpack_from('<ii', sector, 4)
        if floor-ceiling < 10240:
            continue
        indices = list(range(short(sector, 0), short(sector, 0)+short(sector, 2)))
        if not indices:
            continue
        vertices = [points[wi] for wi in indices]
        cx = round(sum(p[0] for p in vertices)/len(vertices))
        cy = round(sum(p[1] for p in vertices)/len(vertices))
        area = abs(sum(points[wi][0]*points[short(walls[wi], 8)][1]-points[short(walls[wi], 8)][0]*points[wi][1] for wi in indices))/2
        seeds = [(cx, cy)]
        if area > 1024*1024:
            x0,x1 = min(p[0] for p in vertices),max(p[0] for p in vertices)
            y0,y1 = min(p[1] for p in vertices),max(p[1] for p in vertices)
            seeds += [(round(x0+(x1-x0)*a),round(y0+(y1-y0)*b)) for a,b in ((.25,.25),(.25,.75),(.75,.25),(.75,.75))]
        if not inside(cx,cy,indices):
            for wi in indices:
                a,b = points[wi],points[short(walls[wi],8)]
                dx,dy = b[0]-a[0],b[1]-a[1]
                length = math.hypot(dx,dy)
                if length:
                    seeds += [(round((a[0]+b[0])/2-dy/length*side),round((a[1]+b[1])/2+dx/length*side)) for side in (-32,32)]
        density = sum(short(s,24)==si for s in sprites)
        portals = [(math.hypot(points[short(walls[wi],8)][0]-points[wi][0],points[short(walls[wi],8)][1]-points[wi][1]),wi)
                   for wi in indices if short(walls[wi],12)>=0 and not short(walls[wi],14)&32]
        for x,y in dict.fromkeys(seeds):
            if not inside(x,y,indices):
                continue
            if portals:
                wi=max(portals)[1];a,b=points[wi],points[short(walls[wi],8)]
                dx,dy=(a[0]+b[0])/2-x,(a[1]+b[1])/2-y
            else:
                dx,dy=cx-x,cy-y
            angle=round(math.atan2(dy,dx)*1024/math.pi)&2047
            candidates.append(dict(sector=si,x=x,y=y,z=floor-9728,angle=angle,horizon=100,area=area,
                                   sky=bool(short(sector,12)&1),density=density+len(indices)/4))
    selected=[]
    def add(candidate):
        if candidate not in selected:
            selected.append(candidate)
    if candidates:
        spawn=struct.unpack_from('<iii',data,4)
        add(min(candidates,key=lambda p:(p['x']-spawn[0])**2+(p['y']-spawn[1])**2+((p['z']-spawn[2])/16)**2))
        add(max(candidates,key=lambda p:p['area']))
        if any(p['sky'] for p in candidates):
            add(max((p for p in candidates if p['sky']),key=lambda p:p['area']))
        add(max(candidates,key=lambda p:p['density']))
        while len(selected)<min(12,len(candidates)):
            def distance(p):
                return min((p['x']-q['x'])**2+(p['y']-q['y'])**2+((p['z']-q['z'])/16)**2 for q in selected)*(0.75+0.25*min(1,math.log1p(p['area'])/math.log(16777216)))
            candidate=max((p for p in candidates if p not in selected),key=distance)
            add(candidate)
    poses=[dict(p,angle=(p['angle']+turn)&2047) for p in selected for turn in (0,1024)]
    episode,level=map(int,re.findall(r'\d+',name))
    tour=output/(name[:-4]+'.tour')
    tour.write_text(f'{len(poses)} 10\n'+''.join(f'{p["sector"]} {p["x"]} {p["y"]} {p["angle"]} {p["horizon"]}\n' for p in poses))
    manifest.append(dict(map=name,title=titles.get(name,name),episode=episode,level=level,path=str(tour),frames=len(poses)*10,poses=poses))
(output/'manifest.json').write_text(json.dumps(manifest,indent=2))
print(f'Prepared {sum(len(m["poses"]) for m in manifest)} viewpoints across {len(manifest)} maps.')
