"""Generate a checked C ABI for the SSE2 lighting module; original game stays Watcom."""
import hashlib, pathlib, re
root=pathlib.Path(__file__).resolve().parent.parent
out=root/'build/modern-lighting'; headers=out/'src'; headers.mkdir(parents=True,exist_ok=True)
source=(root/'win32/lighting.c').read_text()
source=re.sub(r'typedef struct \{[^}]*\}',lambda m:re.sub(r'\b(sector|wall)\b',r'field_\1',m[0]),source)
source=re.sub(r'(->|\.)(sector|wall)\b',r'\1field_\2',source)
exports=re.findall(r'^(?:void|long|int) (td_\w+)\(',source,re.M)
fingerprint=hashlib.sha256((source+(root/'win32/level_bake.inc').read_text()+(root/'win32/platform.h').read_text()+(root/'win32/lighting_bridge.h').read_text()+(root/'win32/lighting_spans.inc').read_text()+(root/'win32/world_renderer.inc').read_text()+pathlib.Path(__file__).read_text()).encode()).hexdigest()
bridge=(root/'win32/lighting_bridge.c').read_text()
header=(root/'win32/lighting_bridge.h').read_text().split('#ifdef TD_LIGHTING_MODERN')[0]
callbacks=re.findall(r'\b(tdms_\w+)\([^;]*\);',header)
variables='td_verifying td_verification_ready td_light_intensity td_light_bleed td_color_bleed sector wall sprite viewingrange numsectors numwalls totalclock sintable palette numpalookups palookup tilesizx tilesizy picanm waloff ps camsprite hittype myx omyx myy omyy myz omyz myhoriz omyhoriz myhorizoff omyhorizoff myang omyang mycursectnum globalposx globalposy globalposz globalhoriz xdimenscale globalang halfxdimen globalshade tdms_stdout tdms_stderr'.split()
owned=[
 ('unsigned long','td_field_hits,td_field_misses'),('unsigned long','td_visibility_hits,td_visibility_misses'),
 ('unsigned long','td_color_cache_hits,td_color_cache_misses'),('int','td_reference_lighting'),
 ('int','td_lighting_enabled=1'),('int','td_color_lighting=1'),('int','td_room_contrast=8'),
 ('long','td_lighting_clock'),('long','td_render_wall=-1,td_render_sector=-1,td_render_ceiling')]
variables.extend(['td_flashlight_enabled','ydimen','td_night_lighting','td_night_darkness','pskyoff'])
declarations=[]
for kind,names in owned:
    pattern=re.escape(kind)+r'\s+'+re.escape(names).replace(',',r'\s*,\s*')+r'\s*;'
    source,n=re.subn(pattern,'',source)
    if n!=1: raise RuntimeError(f'Missing shared declaration {kind} {names}')
    plain=re.sub(r'=-?\d+','',names)
    variables.extend(plain.split(','));declarations.append(f'extern {kind} {plain};')
extra='extern long globalposx,globalposy,globalposz,globalhoriz,xdimenscale,globalshade;\nextern short globalang;\nextern long viewingrangerecip,halfxdimen,ydimen;\n'
source=source.replace('extern long globalposx,globalposy,globalposz,globalhoriz,xdimenscale;','').replace('extern short globalang;','').replace('extern long viewingrangerecip,halfxdimen;','')
source=source.replace('extern long globalshade;','')
source=source.replace('extern long ydimen;','')
start=source.index('static int use_fast_trunc;'); end=source.index('\n',source.index('static long td_floor_grid',start))+1
source=source[:start]+'''static int use_fast_trunc=1;
static int td_has_fisttp(void){return 1;}
#define td_trunc(v) ((long)_mm_cvttsd_si32(_mm_set_sd(v)))
static long td_floor_grid(double v){long i=td_trunc(v);return v<i?i-1:i;}
'''+source[end:]
source=source.replace('double bins[512],rgb[512][3],weight=0,amount,r,g,b,high,low,peak=0;','static double bins[512],rgb[512][3];double weight=0,amount,r,g,b,high,low,peak=0;')
source=re.sub(r'^(void|long|int) (td_\w+)\(',r'extern "C" __declspec(dllexport) \1 \2(',source,flags=re.M)
prefix='#define TD_LIGHTING_MODERN\n'+'\n'.join(f'#define {name} {name.replace("td_","tdm_")}' for name in exports)+'\n'
api='''#include <emmintrin.h>
#include <stddef.h>
#include "lighting_bridge.h"
#define min(a,b) (((a)<(b))?(a):(b))
#define max(a,b) (((a)>(b))?(a):(b))
static void **td_functions,**td_variables;
static int td_modern_draw_flat(const TDFlatSpan *);
static int td_modern_draw_wall(const TDWallColumn *);
static int td_modern_draw_walls(const TDWallColumn *,int);
static int td_modern_art_sprite(const TDArtSprite *);
'''+extra+'\n'.join(declarations)+'\n'
api+='\n'.join(f'#define {name} (*(decltype({name})*)td_variables[{i}])' for i,name in enumerate(variables))+'\n'
api+='\n'.join(f'#define {name} ((decltype(&{name}))td_functions[{i}])' for i,name in enumerate(callbacks))+'\n'
api+='''#undef malloc
struct TDAllocation {void *value;template<class T> operator T*()const{return static_cast<T*>(value);}};
static TDAllocation td_allocate(unsigned size){TDAllocation p={tdms_malloc(size)};return p;}
#define malloc td_allocate
'''
source=source.replace('#include "duke3d.h"','#include "duke3d.h"\n'+api)
source+='\n'+(root/'win32/world_renderer.inc').read_text()+'\n'+(root/'win32/lighting_spans.inc').read_text()+'\n'
source+='''
extern "C" __declspec(dllexport) void tdm_initialize(void **functions,void **variables){td_functions=functions;td_variables=variables;}
extern "C" __declspec(dllexport) int tdm_check_layout(const long *expected){
 long actual[]={sizeof(sectortype),sizeof(walltype),sizeof(spritetype),sizeof(ps[0]),sizeof(hittype[0]),offsetof(struct player_struct,posx),offsetof(struct player_struct,cursectnum),offsetof(struct player_struct,curr_weapon),offsetof(struct player_struct,ammo_amount),offsetof(struct player_struct,knuckle_incs),sizeof(TDFlatSpan),offsetof(TDFlatSpan,destination),sizeof(TDWallColumn),offsetof(TDWallColumn,texture),sizeof(TDArtSprite),offsetof(TDArtSprite,texture),sizeof(TDWorldBatch),offsetof(TDWorldBatch,texture_generation),sizeof(TDWorldSlope),offsetof(TDWorldSlope,stride)};
 for(unsigned i=0;i<sizeof(actual)/sizeof(actual[0]);i++)if(actual[i]!=expected[i]){fprintf(stderr,"Lighting ABI field %u: %ld / %ld\\n",i,actual[i],expected[i]);return 0;}return 1;
}
'''
source+='\nextern "C" __declspec(dllexport) const char *tdm_api_fingerprint(void){return "'+fingerprint+'";}\n'
(out/'lighting.cpp').write_text(prefix+source)
platform=(root/'win32/platform.h').read_text()
for name in exports: platform=re.sub(r'(?m)^((?:int|void|long) '+name+r'\()',r'__declspec(dllexport) \1',platform)
(headers/'platform.h').write_text('extern "C" {\n'+platform+'\n}\n')

start=bridge.index('static void tdms_check(void){'); end=bridge.index('\n}\n',start)+3
check=bridge[start:end]
bridge=bridge[:start]+'static void tdms_check(void);\n'+bridge[end:]
prototypes=re.findall(r'^(void|long|int) __cdecl (tdm_\w+)\(([^;]*)\);',bridge,re.M)
bridge=re.sub(r'^(void|long|int) __cdecl (tdm_\w+)\(([^;]*)\);',r'static \1 (__cdecl *\2)(\3);',bridge,flags=re.M)
bridge=re.sub(r'^((?:void|long|int) td_\w+\([^\n]*?\)\{)',r'\1tdms_check();',bridge,flags=re.M)
bridge='#define WIN32_LEAN_AND_MEAN\n#include <windows.h>\n'+bridge
bridge+='\n'+extra+'\n'+'\n'.join(f'{kind} {names};' for kind,names in owned)+'\n'
initializer='''static HMODULE td_module;
static FARPROC tdms_entry(const char *name){FARPROC p=GetProcAddress(td_module,name);if(!p){fprintf(stderr,"Missing lighting entry: %s\\n",name);exit(3);}return p;}
'''
load='''
    {void (__cdecl *initialize)(void **,void **);const char *(__cdecl *fingerprint)(void);
     void *functions[]={'''+','.join(f'(void*){n}' for n in callbacks)+'''};
     void *variables[]={'''+','.join(f'(void*)&{n}' for n in variables)+'''};
     td_module=LoadLibrary("lighting-modern.dll");if(!td_module){fprintf(stderr,"Cannot load lighting-modern.dll (%lu)\\n",GetLastError());exit(3);}
'''
load+='     fingerprint=(const char *(__cdecl *)(void))tdms_entry("tdm_api_fingerprint");\n'
load+='     if(strcmp(fingerprint(),"'+fingerprint+'")){fputs("Lighting module version mismatch; rebuild/copy the EXE and DLL together\\n",stderr);exit(3);}\n'
for kind,name,args in prototypes:
    load+=f'     {name}=({kind} (__cdecl *)({args}))tdms_entry("{name}");\n'
load+='''     initialize=(void (__cdecl *)(void **,void **))tdms_entry("tdm_initialize");
     initialize(functions,variables);
    }
'''
# The plugin retains the table addresses, so their storage must survive initialization.
load=load.replace('void *functions[]={','static void *functions[]={').replace('void *variables[]={','static void *variables[]={')
check=check.replace('if(done)return;tdms_stdout=stdout;tdms_stderr=stderr;','if(done)return;tdms_stdout=stdout;tdms_stderr=stderr;'+load)
check=check.replace('done=1;','done=1;puts("Lighting backend: modern SSE2, checked original-engine ABI");')
bridge+=initializer+'\n'+check+'\n'
(out/'lighting_bridge.c').write_text(bridge)
print(f'Generated {len(exports)} lighting entries, {len(callbacks)} host calls and {len(variables)} shared values.')
