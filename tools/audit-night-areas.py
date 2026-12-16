"""Read-only inventory of night exterior candidates in the local bundled maps."""
import csv
import json
import runpy
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
maps = runpy.run_path(str(ROOT / 'tools/audit-map-lights.py'))
settings = json.loads((ROOT / 'local.settings.json').read_text())
archive = maps['archive'](settings['gameData']['grpPath'])
short = maps['short']
rows = []
for name, data in sorted(archive.items()):
    if not name.endswith('.MAP') or not name.startswith(('E1L', 'E3L')):
        continue
    sectors, walls, _ = maps['map_records'](data)
    outside = {i: 1 for i, s in enumerate(sectors) if short(s, 12) & 1}
    changed = True
    while changed:
        changed = False
        for i in list(outside):
            own_ceiling = struct.unpack_from('<i', sectors[i], 4)[0]
            for wi in range(short(sectors[i], 0), short(sectors[i], 0) + short(sectors[i], 2)):
                target = short(walls[wi], 12)
                if target < 0 or target in outside or short(walls[wi], 14) & 32:
                    continue
                ceiling, floor = struct.unpack_from('<ii', sectors[target], 4)
                own_floor = struct.unpack_from('<i', sectors[i], 8)[0]
                if max(own_ceiling, ceiling) >= min(own_floor, floor):
                    continue
                if floor - ceiling >= 65536 and ceiling <= own_ceiling + 32768:
                    outside[target] = 2
                    changed = True
    rows.append(dict(map=name, sky_sectors=sum(v == 1 for v in outside.values()),
                     high_ceiling_exteriors=sum(v == 2 for v in outside.values()),
                     roofed_sectors=len(sectors)-len(outside),
                     candidate_sectors=';'.join(map(str, sorted(outside)))))
out = ROOT / 'build/verification/night-map-inventory.csv'
out.parent.mkdir(parents=True, exist_ok=True)
with out.open('w', newline='') as stream:
    writer = csv.DictWriter(stream, fieldnames=rows[0].keys())
    writer.writeheader()
    writer.writerows(rows)
print(f'Inventoried {len(rows)} Episode 1/3 maps; {sum(r["sky_sectors"] for r in rows)} sky sectors, '
      f'{sum(r["high_ceiling_exteriors"] for r in rows)} high-ceiling exterior candidates.')
