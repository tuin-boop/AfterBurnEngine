"""Check real first-person output, menu handling and bounded source-art caching."""
import json,struct
from pathlib import Path
root=Path(__file__).resolve().parents[1]/'build/verification'
def frame(name):
 b=(root/f'art-check-{name}-original-engine-frame.bmp').read_bytes()
 w,h=struct.unpack_from('<ii',b,18);offset=struct.unpack_from('<I',b,10)[0]
 assert struct.unpack_from('<H',b,28)[0]==8 and w==1280 and h==-720
 return b[offset:],w,-h
def stats(name):
 return dict(line.split('=',1) for line in (root/f'art-check-{name}-playable-smoke.txt').read_text().splitlines() if '=' in line)
off,w,h=frame('off');on,_,_=frame('on')
for name in ('nearest-world','nearest-ui','missing-cache'):
 assert frame(name)[0]==off, f'{name} changed authored pixel placement/fallback'
assert frame('small-cache')[0]==on,'Eviction/clock rollover changed the HQ4x result'
small=stats('small-cache');assert int(small['art_cache_peak'])<=2*1024*1024
assert int(small['art_cache_evictions'])>0 and int(small['art_clock_resets'])==1
assert int(stats('on')['art_filter_uses'])>0 and int(stats('missing-cache')['art_filter_uses'])==0
menu=(root/'art-check-on-video-options-check.txt').read_text()
for result in ('art_toggles_checked=2','video_rows_checked=9','voxel_toggles_checked=2','screen_choices_checked=5','errors=0'):assert result in menu,menu
changed=sum(a!=b for a,b in zip(off,on));assert changed>1000,'Source HQ4x has no visible first-person effect'
report={'art_changed_pixels':changed,'world_nearest_placement_errors':0,'ui_nearest_placement_errors':0,
        'cache_output_errors':0,'cache_peak_bytes':int(small['art_cache_peak']),
        'forced_evictions':int(small['art_cache_evictions']),'clock_rollovers_checked':1,
        'missing_cache_fallback_errors':0,'menu_errors':0}
text=json.dumps(report,indent=2);(root/'source-art-projection-check.json').write_text(text);print(text)
