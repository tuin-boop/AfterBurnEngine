/* Texture-derived point lights on the original Build map and visibility code.
   New integration code: GPL-2.0-or-later. Palette-preserving colored spill. */
#include <math.h>
#include "duke3d.h"

/* SSE3's x87 integer truncation avoids changing the FPU control word for
   every conversion. CPUID guards older CPUs; arithmetic precision is unchanged. */
static int use_fast_trunc;
static int td_has_fisttp(void);
#pragma aux td_has_fisttp = "push ebx" "mov eax,1" "cpuid" "mov eax,ecx" "and eax,1" "pop ebx" value [eax] modify exact [eax ecx edx];
static long td_fisttp(double value);
#pragma aux td_fisttp = "push eax" 0xdb 0x0c 0x24 "pop eax" parm [8087] value [eax] modify exact [eax];
#define td_trunc(value) (use_fast_trunc?td_fisttp((double)(value)):(long)(value))
static long td_floor_grid(double value){long i=td_trunc(value);return value<i?i-1:i;}

#define TD_FIXTURES 512
#define TD_SOURCES 512
static int test_old_bleed,authored_light_enabled=1;
typedef struct {int ready;double color[3],strength;} TDSkyLight;
static TDSkyLight sky_lights[MAXTILES];
static int sky_source_count,sky_source_skipped;
static int sky_source_portal[TD_SOURCES];
static unsigned char night_outdoor[MAXSECTORS];
static unsigned char night_daylit[MAXSECTORS];
static unsigned char night_sky_tiles[MAXTILES];
static int night_ready,night_episode;
static void td_night_daylit_areas(void);
static void td_night_areas(void)
{
    int i,j,tile,wi,next,changed;
#ifdef TD_LIGHTING_MODERN
    night_episode=tdms_episode();
#else
    night_episode=ud.volume_number;
#endif
    if(night_ready)return;night_ready=1;memset(night_outdoor,0,sizeof(night_outdoor));memset(night_sky_tiles,0,sizeof(night_sky_tiles));
    for(i=0;i<numsectors;i++)if(sector[i].ceilingstat&1){night_outdoor[i]=1;
        for(j=0;j<MAXPSKYTILES;j++){tile=sector[i].ceilingpicnum+pskyoff[j];if(tile>=0&&tile<MAXTILES)night_sky_tiles[tile]=1;}
    }
    /* Some streets use a very high solid ceiling adjoining the sky. Include
       that exposed continuation, but never flood ordinary roofed rooms. */
    do {changed=0;for(i=0;i<numsectors;i++)if(night_outdoor[i])
        for(wi=sector[i].wallptr;wi<sector[i].wallptr+sector[i].wallnum;wi++){
            next=wall[wi].nextsector;if(next<0||night_outdoor[next]||(wall[wi].cstat&32))continue;
            if(max(sector[i].ceilingz,sector[next].ceilingz)>=min(sector[i].floorz,sector[next].floorz))continue;
            if(sector[next].floorz-sector[next].ceilingz<65536L||sector[next].ceilingz>sector[i].ceilingz+32768L)continue;
            night_outdoor[next]=2;changed=1;
        }
    }while(changed);
    td_night_daylit_areas();
}
static double td_night_amount(void)
{
    return td_lighting_enabled&&td_night_lighting&&(night_episode==0||night_episode==2)?td_night_darkness/100.0:0;
}
static int td_night_shade(int shade,int sect)
{
    if(sect<0||sect>=numsectors||(!night_outdoor[sect]&&!night_daylit[sect])||shade>=24||td_night_amount()<=0)return shade;
    /* Negative authored shades also clamp to full brightness in the palette.
       Ordinary facades are not emitters; fade from their visible shade zero. */
    shade=max(0,shade);
    return shade+(int)((24-shade)*td_night_amount()+0.5);
}
#define TD_SPILL_GAIN (test_old_bleed?1.0:1.35)
typedef struct {int tile;char name[40],kind[16];double radius,strength;int threshold;double coverage,color[3],center_x,center_y;} TDFixture;
typedef struct {double x,y,z,radius,strength,nx,ny,nz,color[3],weight,power;short sector;int directional,tile,sprite_index,lamp;unsigned long shape,radiance;} TDSource;
static TDFixture fixtures[TD_FIXTURES];
static TDFixture *fixture_by_tile[MAXTILES];
static TDSource sources[TD_SOURCES];
static TDSource previous_shapes[TD_SOURCES];
static unsigned long next_shape=1;
static unsigned long next_radiance=1;
#define TD_FIELD_CACHE 131072
typedef struct {long x,y,z;unsigned long shape,geometry;short sector,valid;float factor;} TDFieldNode;
static TDFieldNode field_nodes[TD_FIELD_CACHE];
static int verify_field,exact_field,disable_direct_cache,legacy_slope_rows;
static int world_running;
#ifdef TD_LIGHTING_MODERN
static int td_world_begin_impl(long,int,int,int);
static void td_world_capture_impl(long,int,int,int);
static void td_world_flush(void);
static void td_world_report(void);
static void td_world_nodes_impl(void *,int);
static void td_world_exact_impl(void *,int);
static void td_world_validate_impl(void *,int);
static int td_world_flat(const TDFlatSpan *);
static int td_world_wall(const TDWallColumn *);
static int td_world_slope(const TDWorldSlope *);
#endif
static int direct_view_stable,skip_ray_cache;
static int legacy_light_math,verify_light_math;
static unsigned long light_math_audits,unit_weight_hits;
static int global_screen_geometry,verify_screen_samples,sampled_bounded;
static unsigned long screen_audits,wall_local_hits,flat_local_hits;
static int wall_batch_mode=-1;
static unsigned long wall_batch_calls,wall_staged_columns,wall_scalar_columns,wall_gpu_columns;
unsigned long td_field_hits,td_field_misses;
#define TD_IRRADIANCE_CACHE 131072
typedef struct {long x,y,z,nx,ny,nz;unsigned long radiance,geometry;short sector,valid;float rgb[3];} TDIrradiance;
static TDIrradiance irradiance_nodes[TD_IRRADIANCE_CACHE];
#define TD_FLOOR_QUADS 65536
typedef struct {long x,y;short sector,ceiling;unsigned long geometry,radiance;int valid;float rgb[4][3];} TDFloorQuad;
static TDFloorQuad floor_quads[TD_FLOOR_QUADS];
typedef struct {long wall,u,z,nx,ny;short sector;unsigned long geometry,radiance;int valid;float rgb[4][3];} TDWallQuad;
static TDWallQuad wall_quads[TD_FLOOR_QUADS];
/* Thin sectors can have no interior interpolation nodes. Preserve the exact
   fallback rays, but reuse their radiance when the point and scene are equal. */
#define TD_DIRECT_CACHE 65536
typedef struct {double point[6],rgb[3];unsigned long geometry,radiance;short sector;} TDDirectSample;
static TDDirectSample direct_samples[TD_DIRECT_CACHE][4];
static unsigned char direct_victim[TD_DIRECT_CACHE];
int td_reference_lighting;
static unsigned long sector_radiance[MAXSECTORS],sector_previous_ids[MAXSECTORS][TD_SOURCES];
static int sector_previous_count[MAXSECTORS],sector_previous_intensity[MAXSECTORS];
typedef struct {long x,y,z,tick;short sector;float r,g,b;int active;} TDBurst;
static TDBurst bursts[32];
static long sector_bounds[MAXSECTORS][4];
static unsigned short sector_sources[MAXSECTORS][TD_SOURCES],sector_source_count[MAXSECTORS];
static unsigned char sector_has_fixture[MAXSECTORS];
static unsigned long sector_spill_shade[MAXSECTORS],sector_previous_spill_shade[MAXSECTORS],sector_portal_stamp[MAXSECTORS];
#define TD_PORTAL_LINKS (MAXWALLS*16)
static unsigned long sector_portal_first[MAXSECTORS];
static unsigned short sector_portal_count[MAXSECTORS];
static unsigned char sector_portal_planes[MAXSECTORS];
static unsigned long sector_portal_walls[TD_PORTAL_LINKS];
static unsigned long portal_link_overflow;
static int authored_spill_active;
static unsigned char sector_plane_flags[MAXSECTORS];
static unsigned long sector_generation[MAXSECTORS],light_generation;
#define TD_WALL_CACHE 131072
typedef struct {unsigned long generation,geometry,radiance;short wall,x,y,steps,sector,bounded;double rgb[3];} TDWallSample;
static TDWallSample wall_samples[TD_WALL_CACHE];
static unsigned long wall_generation;
void td_light_view(void){if(++wall_generation==0){memset(wall_samples,0,sizeof(wall_samples));wall_generation=1;}}
static int fixture_count,source_count,loaded;
static int trace_emitters;
typedef struct {int valid,tile;double coverage,color[3];} TDScreenEmission;
static TDScreenEmission screen_emission[MAXSPRITES];
static int screen_capture_index=-1;
static TDFixture *td_fixture(int tile);
void td_screen_light_reset(void){memset(screen_emission,0,sizeof(screen_emission));screen_capture_index=-1;}
void td_screen_light_begin(int index){screen_capture_index=index;}
void td_screen_light_end(void){screen_capture_index=-1;}
static int td_screen_source(TDSource *e,int index)
{
    TDScreenEmission *m;TDFixture *r;
    if(index<0||index>=MAXSPRITES)return 0;m=&screen_emission[index];
    if(!m->valid||e->tile!=m->tile)return 0;r=td_fixture(e->tile);if(!r)return 0;
    e->strength=e->weight*TD_SPILL_GAIN*r->strength*min(1.0,sqrt(m->coverage)*3.0);memcpy(e->color,m->color,sizeof(e->color));return 1;
}
static int suppress_sources;
static int test_ambient_only;
#define TD_VIS_CACHE 65536
typedef struct {long x,y,z,tx,ty,tz;short sector,target;unsigned long generation;int visible;} TDVisibility;
static TDVisibility visibility_cache[TD_VIS_CACHE][4];
static unsigned char visibility_victim[TD_VIS_CACHE];
static sectortype visibility_sectors[MAXSECTORS];
static walltype visibility_walls[MAXWALLS];
static int visibility_sector_count=-1,visibility_wall_count=-1,verify_visibility,disable_visibility_cache;
static unsigned long geometry_generation=1;
#define TD_GEOMETRY_HISTORY 256
typedef struct {unsigned long generation;int count;long bounds[16][4];} TDGeometryChange;
static TDGeometryChange geometry_changes[TD_GEOMETRY_HISTORY];
static unsigned long sector_geometry_stamp[MAXSECTORS],sector_geometry_checked[MAXSECTORS];
static int global_geometry_invalidation;
static unsigned long geometry_updates,geometry_retained,geometry_rejected;
static int geometry_changed_this_frame;
unsigned long td_visibility_hits,td_visibility_misses;
int td_lighting_enabled=1;
int td_color_lighting=1;
int td_room_contrast=8;
static long sprite_ambient;
static double sampled_rgb[3];
/* Defer indexed palette writes while the original world traversal runs once.
   Exact GPU fallback samples resolve before masked sprites, weapons and HUD. */
#define TD_GPU_REQUESTS 131072
typedef struct {double position[4],normal[4];} TDGPURequest;
static TDGPURequest gpu_requests[TD_GPU_REQUESTS];
static double gpu_results[TD_GPU_REQUESTS][4],gpu_sources[TD_SOURCES][16];
static long gpu_sectors[MAXSECTORS][16],gpu_walls[MAXWALLS][8],gpu_candidates[MAXSECTORS*(TD_SOURCES+2)+TD_SOURCES*8*35+MAXSECTORS+TD_PORTAL_LINKS+1];
static unsigned long gpu_geometry;
static int gpu_light_stage,gpu_request_count,gpu_disabled,gpu_audit;
static unsigned long gpu_batches,gpu_queries,gpu_uses,gpu_fallbacks,gpu_verified;
static double gpu_max_error;
static double gpu_phase_start,gpu_collect_ms,gpu_dispatch_ms,gpu_raster_ms;
typedef struct {long sector,width,height,camera[5];unsigned long points,geometry;double cpu_ms,gpu_ms;int valid,cooldown;} TDLightHistory;
static TDLightHistory light_history[64];
static int light_history_current=-1,light_history_gpu,light_history_dynamic;
static double light_world_start;
static unsigned long light_cpu_points,light_gpu_points;
static int gpu_sample_request=-1,gpu_sample_a=-1,gpu_sample_b=-1;
static double gpu_sample_mix,gpu_sample_rgb_a[3],gpu_sample_rgb_b[3];
#define TD_DEFER_RUNS 524288
#define TD_DEFER_PIXELS 16777216
typedef struct {unsigned char *destination;long stride,count,offset,expression;} TDDeferredRun;
typedef struct {int pal,ambient,shade,a,b;double mix,rgb_a[3],rgb_b[3];} TDDeferredExpression;
static TDDeferredRun defer_runs[TD_DEFER_RUNS];
static TDDeferredExpression defer_expressions[TD_DEFER_RUNS];
static unsigned short defer_pixels[TD_DEFER_PIXELS];
static int defer_run_count,defer_expression_count,defer_pixel_count;
static void td_defer_flush(void);
#define TD_COLOR_CACHE 4096
typedef struct {unsigned long key;unsigned char *palette_ptr;unsigned char row[256];} TDColorRow;
static TDColorRow color_rows[TD_COLOR_CACHE];
static unsigned char nearest_rgb[32768];
static int color_ready;
long td_lighting_clock;
unsigned long td_color_cache_hits,td_color_cache_misses;
static unsigned char *sprite_palette;
long td_render_wall=-1,td_render_sector=-1,td_render_ceiling;
extern long globalposx,globalposy,globalposz,globalhoriz,xdimenscale;
extern short globalang;
extern long viewingrangerecip,halfxdimen;
extern long ydimen;

/* Eye-mounted beam: the original visibility pass supplies the receivers.
   Keep this dynamic contribution out of every static irradiance/bake cache. */
static int td_flashlight_active(void)
{
    return td_flashlight_enabled&&screen_capture_index<0&&ps[0].newowner<0;
}
static double td_flashlight_axis_z(void)
{
    return xdimenscale?((ydimen>>1)-globalhoriz)*(viewingrange/65536.0)*512.0/xdimenscale:0;
}
static double td_beam_smooth(double t)
{
    t=max(0,min(1,t));return t*t*(3-2*t);
}
static int td_flashlight_column_possible(long x)
{
    double h=(min(((x>>2)<<2)+2,halfxdimen*2-1)-halfxdimen)/(double)halfxdimen*(viewingrange/65536.0),az=td_flashlight_axis_z();
    return (1/(1+h*h)+az*az)>(0.883*0.883)*(1+az*az);
}
static int td_flashlight_row_possible(long y)
{
    int i;double az=td_flashlight_axis_z(),dz,dot;
    for(i=0;i<2;i++){
        dz=((y&~3L)+i*4-globalhoriz)*(viewingrange/65536.0)*512.0/xdimenscale;dot=1+az*dz;
        if(dot>0&&dot*dot>(0.883*0.883)*(1+az*az)*(1+dz*dz))return 1;
    }
    return 0;
}
static double td_flashlight_energy(double dx,double dy,double dz,double nx,double ny,double nz)
{
    double d2=dx*dx+dy*dy+dz*dz,distance,ax,ay,az,cosine,core,spill,edge,facing=1;
    if(d2<1||d2>=67108864.0)return 0;
    distance=sqrt(d2);ax=sintable[(globalang+512)&2047]/16384.0;ay=sintable[globalang&2047]/16384.0;az=td_flashlight_axis_z();
    cosine=(dx*ax+dy*ay+dz*az)/(distance*sqrt(ax*ax+ay*ay+az*az));
    if(cosine<=0.883)return 0;
    core=td_beam_smooth((cosine-0.94)/0.045);spill=td_beam_smooth((cosine-0.883)/0.067);
    if(nx||ny||nz){facing=(-dx*nx-dy*ny-dz*nz)/distance;if(facing<=0)return 0;facing=0.45+0.55*facing;}
    edge=1-d2/67108864.0;
    return 36*(core+0.12*spill)*edge*edge*facing/(1+d2/8000000.0);
}
static void td_flashlight_sample(double x,double y,double z,short sect,double nx,double ny,double nz)
{
    double energy;
    if(!td_flashlight_active()||suppress_sources)return;
    energy=td_flashlight_energy(x-globalposx,y-globalposy,(z-globalposz)/16.0,nx,ny,nz);
    if(energy<=0)return;
    /* Actor centers need a visibility test; opaque world receivers have already
       passed the camera's native wall/portal clipping. */
    if(!(nx||ny||nz)&&!cansee(globalposx,globalposy,globalposz,ps[0].cursectnum,td_trunc(x),td_trunc(y),td_trunc(z),sect))return;
    sampled_rgb[0]+=energy;sampled_rgb[1]+=energy*0.96;sampled_rgb[2]+=energy*0.88;
}
static void td_flashlight_audit(void)
{
    static int done;short angle;long horizon;double center,rim,edge,far,up,az,behind;int errors=0;FILE *f;
    if(done||!td_verifying)return;done=1;if(!getenv("TUINDUKE_FLASHLIGHT_AUDIT"))return;
    angle=globalang;horizon=globalhoriz;globalang=0;globalhoriz=ydimen>>1;
    center=td_flashlight_energy(1024,0,0,-1,0,0);
    rim=td_flashlight_energy(1024,440,0,-1,0,0);
    edge=td_flashlight_energy(1024,1200,0,-1,0,0);
    far=td_flashlight_energy(4096,0,0,-1,0,0);
    behind=td_flashlight_energy(-1024,0,0,1,0,0);
    if(!(center>rim&&rim>0&&edge==0&&center>far&&far>0&&behind==0))errors++;
    if(td_flashlight_energy(8192,0,0,-1,0,0)!=0||td_flashlight_energy(1024,0,0,1,0,0)!=0)errors++;
    globalhoriz-=xdimenscale/2048;az=td_flashlight_axis_z();
    up=td_flashlight_energy(1024,0,az*1024,-1,0,0);if(up<=0||az<=0)errors++;
    globalhoriz=horizon;globalang=angle;
    f=fopen("flashlight-beam-check.txt","w");if(f){fprintf(f,"center=%.6f\nrim=%.6f\noutside=%.6f\nfar=%.6f\nbehind=%.6f\naim_check=%.6f\nerrors=%d\n",center,rim,edge,far,behind,up,errors);fclose(f);}if(errors)exit(3);
}

static TDFixture *td_fixture(int tile)
{
    return tile>=0&&tile<MAXTILES?fixture_by_tile[tile]:NULL;
}
static TDFixture *td_fixture_family(int tile)
{
    TDFixture *f=td_fixture(tile);if(f)return f;
    switch(tile){
        case TECHLIGHTBUST2:return td_fixture(TECHLIGHT2);
        case TECHLIGHTBUST4:return td_fixture(TECHLIGHT4);
        case WALLLIGHTBUST4:return td_fixture(WALLLIGHT4);
        case WALLLIGHTBUST3:return td_fixture(WALLLIGHT3);
        case WALLLIGHTBUST1:return td_fixture(WALLLIGHT1);
        case WALLLIGHTBUST2:return td_fixture(WALLLIGHT2);
        case VIEWSCREENBROKE:return td_fixture(VIEWSCREEN);
        case ATMBROKE:return td_fixture(ATM);
        case W_SCREENBREAK:case W_SCREENBREAK+1:case W_SCREENBREAK+2:return td_fixture(SCREENBREAK1);
        case W_HITTECHWALL1:return td_fixture(W_TECHWALL1);
        case W_HITTECHWALL2:return td_fixture(W_TECHWALL2);
        case W_HITTECHWALL3:return td_fixture(W_TECHWALL3);
        case W_HITTECHWALL4:return td_fixture(W_TECHWALL4);
        case W_HITTECHWALL10:return td_fixture(W_TECHWALL10);
        case W_HITTECHWALL15:return td_fixture(W_TECHWALL15);
        case W_HITTECHWALL16:return td_fixture(W_TECHWALL16);
        case W_TECHWALL5+1:return td_fixture(W_TECHWALL5);
        case W_TECHWALL6+1:return td_fixture(W_TECHWALL6);
        case W_TECHWALL7+1:return td_fixture(W_TECHWALL7);
        case W_TECHWALL8+1:return td_fixture(W_TECHWALL8);
        case W_TECHWALL9+1:return td_fixture(W_TECHWALL9);
    }
    return NULL;
}
static int td_control_frames(int tile,int *first,int *last)
{
    static int bases[]={130,136,138,140,146,162,164,166,168,170,860,862,864,1142,1155};int i,n;
    for(i=0;i<sizeof(bases)/sizeof(bases[0]);i++){n=bases[i]==MULTISWITCH?4:2;if(tile>=bases[i]&&tile<bases[i]+n){*first=bases[i];*last=bases[i]+n-1;return 1;}}
    return 0;
}
static void td_measure_emission_palette(TDFixture *rule,int pal)
{
    double bins[512],rgb[512][3],weight=0,amount,r,g,b,high,low,peak=0,other,pr,pg,pb,delta,mask_count=0,cx=0,cy=0;long p,count,q;int i,k,qr,qg,qb,best=0,control,first=0,last=0,frame,changed;unsigned char *tex,*peer;
    memset(bins,0,sizeof(bins));memset(rgb,0,sizeof(rgb));rule->coverage=0;rule->color[0]=rule->color[1]=rule->color[2]=0;
    if(!waloff[rule->tile])loadtile(rule->tile);count=(long)tilesizx[rule->tile]*tilesizy[rule->tile];if(!count||!waloff[rule->tile])return;tex=(unsigned char *)waloff[rule->tile];
    rule->center_x=rule->center_y=0.5;control=!strcmp(rule->kind,"control")&&td_control_frames(rule->tile,&first,&last);
    if(control)for(frame=first;frame<=last;frame++)if(!waloff[frame])loadtile(frame);
    for(p=0;p<count;p++){
        if(tex[p]==255)continue;
        q=tex[p];if(pal>0&&pal<256&&palookup[pal])q=((unsigned char *)palookup[pal])[q];
        r=(unsigned char)palette[q*3]*255.0/63.0;g=(unsigned char)palette[q*3+1]*255.0/63.0;b=(unsigned char)palette[q*3+2]*255.0/63.0;
        high=max(r,max(g,b));low=min(r,min(g,b));
        /* Card faces provide the glow, not white casing. */
        if(rule->tile==ACCESSCARD&&high-low<35)continue;
        if(control){
            if(high-low<46)continue;changed=0;
            for(frame=first;frame<=last;frame++)if(frame!=rule->tile&&tilesizx[frame]>0&&tilesizy[frame]>0&&waloff[frame]){
                peer=(unsigned char *)waloff[frame];q=((p/tilesizy[rule->tile])*tilesizx[frame]/tilesizx[rule->tile])*tilesizy[frame]+(p%tilesizy[rule->tile])*tilesizy[frame]/tilesizy[rule->tile];
                if(peer[q]==255)pr=pg=pb=0;else{int color=peer[q]*3;pr=(unsigned char)palette[color]*255.0/63.0;pg=(unsigned char)palette[color+1]*255.0/63.0;pb=(unsigned char)palette[color+2]*255.0/63.0;}
                other=max(pr,max(pg,pb));delta=max(fabs(r-pr),max(fabs(g-pg),fabs(b-pb)));
                if(high>other+12||(high>=other-8&&delta>48))changed=1;
            }
            if(!changed)continue;mask_count++;
        }
        if(high<=rule->threshold)continue;
        if((!strcmp(rule->kind,"panel")||!strcmp(rule->kind,"neon"))&&high-low<46)continue;
        if(!strcmp(rule->kind,"fire")&&(r<g+20||r<b+31))continue;
        amount=(high-rule->threshold)/(255-rule->threshold);weight+=amount;
        if(control){cx+=(p/tilesizy[rule->tile]+0.5)*amount;cy+=(p%tilesizy[rule->tile]+0.5)*amount;}
        qr=(int)(r*7/high+0.5);qg=(int)(g*7/high+0.5);qb=(int)(b*7/high+0.5);k=(qr<<6)|(qg<<3)|qb;
        bins[k]+=amount;rgb[k][0]+=r*amount;rgb[k][1]+=g*amount;rgb[k][2]+=b*amount;
    }
    for(i=0;i<512;i++)if(bins[i]>peak){peak=bins[i];best=i;}
    high=max(rgb[best][0],max(rgb[best][1],rgb[best][2]));
    if(high>0)for(i=0;i<3;i++)rule->color[i]=rgb[best][i]/high;
    rule->coverage=weight/(control?max(4.0,mask_count):count);
    if(control&&weight>0){rule->center_x=cx/(weight*tilesizx[rule->tile]);rule->center_y=cy/(weight*tilesizy[rule->tile]);}
}
static void td_measure_emission(TDFixture *rule){td_measure_emission_palette(rule,0);}
static void td_card_emission(TDSource *e,int pal)
{
    static TDFixture cards[256];static unsigned char ready[256];TDFixture *r;
    if(e->tile!=ACCESSCARD)return;pal=max(0,min(255,pal));r=&cards[pal];
    if(!ready[pal]){*r=*td_fixture(ACCESSCARD);td_measure_emission_palette(r,pal);ready[pal]=1;}
    /* A small colored face must still read as a pickup light. Counting the
       transparent background and white casing made blue cards almost dark. */
    e->strength=r->coverage>0?TD_SPILL_GAIN*r->strength*max(0.75,min(1.0,sqrt(r->coverage)*2.0)):0;
    memcpy(e->color,r->color,sizeof(e->color));
}
static int td_display_tile(int tile)
{
    long flags,t,k,n,offset=0;
    if(tile<0||tile>=MAXTILES)return tile;flags=picanm[tile];n=flags&63;if(!n||!(flags&192))return tile;
    t=td_lighting_clock>>((flags>>24)&15);
    switch(flags&192){case 64:k=t%(n*2);offset=k<n?k:n*2-k;break;case 128:offset=t%(n+1);break;case 192:offset=-(t%(n+1));break;}
    return tile+(int)offset;
}
static void td_verify_emission(void)
{
    TDFixture *r=td_fixture(VIEWSCREEN);unsigned char *pixels,*saved;long count,i;int red=0,blue=0,black=0,errors=0;double best_red=-1,best_blue=-1,dark=1e30,score;FILE *f;
    if(!r)return;count=(long)tilesizx[r->tile]*tilesizy[r->tile];pixels=(unsigned char *)waloff[r->tile];saved=malloc(count);if(!saved)exit(3);memcpy(saved,pixels,count);
    for(i=0;i<255;i++){
        score=(unsigned char)palette[i*3]-(unsigned char)palette[i*3+1]-(unsigned char)palette[i*3+2];if(score>best_red){best_red=score;red=(int)i;}
        score=(unsigned char)palette[i*3+2]-(unsigned char)palette[i*3]-(unsigned char)palette[i*3+1];if(score>best_blue){best_blue=score;blue=(int)i;}
        score=(unsigned char)palette[i*3]+(unsigned char)palette[i*3+1]+(unsigned char)palette[i*3+2];if(score<dark){dark=score;black=(int)i;}
    }
    memset(pixels,red,count);for(i=0;i<count/5;i++)pixels[i]=(unsigned char)blue;td_measure_emission(r);if(r->color[0]<=r->color[2]||r->coverage<=0)errors++;
    memset(pixels,blue,count);for(i=0;i<count/5;i++)pixels[i]=(unsigned char)red;td_measure_emission(r);if(r->color[2]<=r->color[0]||r->coverage<=0)errors++;
    memset(pixels,black,count);td_measure_emission(r);if(r->coverage!=0)errors++;
    memcpy(pixels,saved,count);free(saved);td_measure_emission(r);
    if(td_fixture(VIEWSCREENBROKE)||td_fixture(ATMBROKE)||td_fixture(W_SCREENBREAK)||td_fixture(BLANKSCREEN)||td_fixture(FEMPIC5)||td_fixture(FEMPIC6)||td_fixture(FEMPIC7))errors++;
    f=fopen("emitter-state-check.txt","w");if(f){fprintf(f,"dominant_red_blue_dark_broken_errors=%d\n",errors);fclose(f);}if(errors){fputs("Emitter state checks failed\n",stderr);exit(3);}
}
static void td_load_lights(void)
{
    FILE *f;char line[256];int i,j,base_count,tile,n,direction;
    TDFixture *rule;
    use_fast_trunc=td_has_fisttp();
    trace_emitters=td_verifying&&getenv("TUINDUKE_TRACE_EMITTERS")!=NULL;
    legacy_light_math=td_verifying&&getenv("TUINDUKE_TEST_LEGACY_LIGHT_MATH")!=NULL;
    verify_light_math=td_verifying&&getenv("TUINDUKE_VERIFY_LIGHT_MATH")!=NULL;
    test_old_bleed=td_verifying&&getenv("TUINDUKE_TEST_OLD_BLEED")!=NULL;
    td_reference_lighting=td_verifying&&getenv("TUINDUKE_TEST_REFERENCE_LIGHTING")!=NULL;
    if(td_reference_lighting)use_fast_trunc=0;
    if(td_verifying&&use_fast_trunc){
        int k;double value;for(k=-10000;k<=10000;k++){value=k*0.317+0.499999999;if(td_trunc(value)!=(long)value){fputs("Fast truncation verification failed\n",stderr);exit(3);}}
    }
    suppress_sources=td_verifying&&getenv("TUINDUKE_TEST_NO_SOURCES")!=NULL;
    test_ambient_only=td_verifying&&getenv("TUINDUKE_TEST_AMBIENT_ONLY")!=NULL;
    verify_visibility=td_verifying&&getenv("TUINDUKE_VERIFY_VISIBILITY_CACHE")!=NULL;
    disable_visibility_cache=td_verifying&&getenv("TUINDUKE_TEST_NO_VIS_CACHE")!=NULL;
    verify_field=td_verifying&&getenv("TUINDUKE_VERIFY_LIGHT_FIELD")!=NULL;
    exact_field=td_verifying&&getenv("TUINDUKE_TEST_EXACT_LIGHTING")!=NULL;
    legacy_slope_rows=td_verifying&&getenv("TUINDUKE_TEST_LEGACY_SLOPE_ROWS")!=NULL;
    global_screen_geometry=td_verifying&&getenv("TUINDUKE_TEST_GLOBAL_SCREEN_GEOMETRY")!=NULL;
    verify_screen_samples=td_verifying&&getenv("TUINDUKE_VERIFY_SCREEN_SAMPLES")!=NULL;
    global_geometry_invalidation=td_verifying&&getenv("TUINDUKE_TEST_GLOBAL_INVALIDATION")!=NULL;
    disable_direct_cache=td_verifying&&getenv("TUINDUKE_TEST_NO_DIRECT_CACHE")!=NULL;
    f=fopen("texture-lights.csv","r");if(!f){puts("Texture light definitions not found");loaded=1;return;}
    while(fgets(line,sizeof(line),f)&&fixture_count<TD_FIXTURES) {
        if(line[0]=='#')continue;
        for(i=0;line[i];i++)if(line[i]==',')line[i]=' ';
        rule=&fixtures[fixture_count];
        if(sscanf(line,"%d %39s %15s %lf %lf %d",&rule->tile,rule->name,rule->kind,&rule->radius,&rule->strength,&rule->threshold)!=6)continue;
        if(rule->tile<0||rule->tile>=MAXTILES||rule->radius<=0||rule->radius>65535||rule->strength<0||rule->strength>31||rule->threshold<0||rule->threshold>=255)continue;
        td_measure_emission(rule);fixture_by_tile[rule->tile]=rule;fixture_count++;
    }
    fclose(f);base_count=fixture_count;
    for(i=0;i<base_count;i++){
        n=picanm[fixtures[i].tile]&63;if(!(picanm[fixtures[i].tile]&192))continue;direction=(picanm[fixtures[i].tile]&192)==192?-1:1;
        for(j=1;j<=n&&fixture_count<TD_FIXTURES;j++){
            tile=fixtures[i].tile+j*direction;if(tile<0||tile>=MAXTILES||fixture_by_tile[tile])continue;
            rule=&fixtures[fixture_count];*rule=fixtures[i];rule->tile=tile;td_measure_emission(rule);fixture_by_tile[tile]=rule;fixture_count++;
        }
    }
    loaded=1;fprintf(stdout,"Texture lighting: %d fixture definitions loaded (%d families)\n",fixture_count,base_count);
    if(td_verifying&&getenv("TUINDUKE_EMITTER_AUDIT")){
        FILE *audit=fopen("emitter-frames.csv","w");long saved=td_lighting_clock;
        td_verify_emission();
        if(audit){fprintf(audit,"base,frame,tick,r,g,b,coverage\n");
            for(i=0;i<base_count;i++){
                tile=fixtures[i].tile;n=(picanm[tile]&192)?(picanm[tile]&63)+1:1;
                for(j=0;j<n;j++){td_lighting_clock=(long)j<<((picanm[tile]>>24)&15);rule=td_fixture(td_display_tile(tile));
                    if(rule)fprintf(audit,"%d,%d,%ld,%.6f,%.6f,%.6f,%.6f\n",tile,rule->tile,td_lighting_clock,rule->color[0],rule->color[1],rule->color[2],rule->coverage);
                }
            }fclose(audit);
        }td_lighting_clock=saved;
    }
}
static int td_geometry_unchanged(unsigned long since,double x1,double y1,double x2,double y2)
{
    unsigned long age=geometry_generation-since,epoch;int i;TDGeometryChange *change;
    if(!age)return 1;
    if(!since||age>=TD_GEOMETRY_HISTORY||global_geometry_invalidation){geometry_rejected++;return 0;}
    for(epoch=since+1;epoch!=geometry_generation+1;epoch++){
        change=&geometry_changes[epoch&(TD_GEOMETRY_HISTORY-1)];
        if(change->generation!=epoch){geometry_rejected++;return 0;}
        for(i=0;i<change->count;i++){
            long *b=change->bounds[i];
            if(x1<=b[2]&&x2>=b[0]&&y1<=b[3]&&y2>=b[1]){geometry_rejected++;return 0;}
        }
    }
    geometry_retained++;return 1;
}
static void td_geometry_add(TDGeometryChange *change,long x1,long y1,long x2,long y2)
{
    long *b;int i;
    if(change->count<16){b=change->bounds[change->count++];b[0]=x1;b[1]=y1;b[2]=x2;b[3]=y2;return;}
    b=change->bounds[0];b[0]=min(b[0],x1);b[1]=min(b[1],y1);b[2]=max(b[2],x2);b[3]=max(b[3],y2);
    for(i=1;i<change->count;i++){long *other=change->bounds[i];b[0]=min(b[0],other[0]);b[1]=min(b[1],other[1]);b[2]=max(b[2],other[2]);b[3]=max(b[3],other[3]);}
    change->count=1;
}
static void td_geometry_sector(TDGeometryChange *change,sectortype *s,walltype *walls)
{
    int i;long x1=0x7fffffff,y1=0x7fffffff,x2=(-2147483647L-1),y2=(-2147483647L-1);
    for(i=s->wallptr;i<s->wallptr+s->wallnum;i++){x1=min(x1,walls[i].x);y1=min(y1,walls[i].y);x2=max(x2,walls[i].x);y2=max(y2,walls[i].y);}
    if(s->wallnum>0)td_geometry_add(change,x1,y1,x2,y2);
}
static void td_update_visibility_geometry(void)
{
    int i,j,changed=visibility_sector_count!=numsectors||visibility_wall_count!=numwalls,full=changed;sectortype *a,*b;walltype *w,*v;
    TDGeometryChange pending;memset(&pending,0,sizeof(pending));
    for(i=0;i<numsectors;i++){
        a=&sector[i];b=&visibility_sectors[i];
        if(a->ceilingz!=b->ceilingz||a->floorz!=b->floorz||a->ceilingheinum!=b->ceilingheinum||a->floorheinum!=b->floorheinum||a->ceilingstat!=b->ceilingstat||a->floorstat!=b->floorstat||a->wallptr!=b->wallptr||a->wallnum!=b->wallnum){
            changed=1;if(!full){td_geometry_sector(&pending,a,wall);td_geometry_sector(&pending,b,visibility_walls);}
        }
    }
    for(i=0;i<numwalls;i++){
        w=&wall[i];v=&visibility_walls[i];
        if(w->x!=v->x||w->y!=v->y||w->point2!=v->point2||w->nextsector!=v->nextsector||((w->cstat^v->cstat)&32)){
            changed=1;
            if(!full)for(j=0;j<numsectors;j++){
                a=&sector[j];b=&visibility_sectors[j];
                if((i>=a->wallptr&&i<a->wallptr+a->wallnum)||(i>=b->wallptr&&i<b->wallptr+b->wallnum)){td_geometry_sector(&pending,a,wall);td_geometry_sector(&pending,b,visibility_walls);}
            }
        }
    }
    geometry_changed_this_frame=changed;
    if(changed){
        memcpy(visibility_sectors,sector,numsectors*sizeof(sectortype));memcpy(visibility_walls,wall,numwalls*sizeof(walltype));
        visibility_sector_count=numsectors;visibility_wall_count=numwalls;
        if(++geometry_generation==0){memset(visibility_cache,0,sizeof(visibility_cache));memset(geometry_changes,0,sizeof(geometry_changes));memset(sector_geometry_checked,0,sizeof(sector_geometry_checked));geometry_generation=1;full=1;}
        if(full){pending.count=0;td_geometry_add(&pending,(-2147483647L-1),(-2147483647L-1),0x7fffffff,0x7fffffff);}
        pending.generation=geometry_generation;geometry_changes[geometry_generation&(TD_GEOMETRY_HISTORY-1)]=pending;geometry_updates++;
    }
}
/* Original Build cansee traversal, compiled beside the lighting loops. Keep
   its fixed-point intersections and slope callback; avoid a host ABI crossing
   for every ray and repeated linear searches of the visited-sector list. */
#ifdef TD_LIGHTING_MODERN
typedef struct {long x,y,z;short sector,count,blocking_sector,path[32];unsigned long geometry;} TDBlocker;
static TDBlocker blockers[1024];
static TDBlocker gpu_witnesses[TD_SOURCES][8];
static unsigned char gpu_witness_counts[TD_SOURCES];
static TDBlocker *td_blocker_entry(long x,long y,long z,short sect)
{
    unsigned long hash=(unsigned long)x*73856093UL^(unsigned long)y*19349663UL^(unsigned long)z*83492791UL^(unsigned long)sect*2654435761UL;
    hash^=hash>>16;return &blockers[hash&1023];
}
static int td_ray_cross(long x1,long y1,long dx,long dy,long index,long *fraction)
{
    walltype *a=&wall[index],*b=&wall[a->point2];long x31=a->x-x1,x34=a->x-b->x,y31=a->y-y1,y34=a->y-b->y;
    long bot=(long)((unsigned long)dy*x34-(unsigned long)dx*y34),t;
    if(bot<=0)return 0;
    t=(long)((unsigned long)dy*x31-(unsigned long)dx*y31);if((unsigned long)t>=(unsigned long)bot)return 0;
    t=(long)((unsigned long)y31*x34-(unsigned long)x31*y34);if((unsigned long)t>=(unsigned long)bot)return 0;
    if(fraction)*fraction=(long)(((__int64)t*16777216)/bot);return 1;
}
static int td_ray_blocked(long x1,long y1,long z1,long dx,long dy,long dz,short current,long index,long t)
{
    walltype *a=&wall[index];short next=a->nextsector;long x,y,z,cz,fz;sectortype *sec,*other;
    if(next<0||(a->cstat&32))return 1;
    x=x1+(long)(((__int64)dx*t)>>24);y=y1+(long)(((__int64)dy*t)>>24);z=z1+(long)(((__int64)dz*t)>>24);
    sec=&sector[current];other=&sector[next];
    if((sec->ceilingstat|sec->floorstat)&2)getzsofslope(current,x,y,&cz,&fz);else{cz=sec->ceilingz;fz=sec->floorz;}
    if(z<=cz||z>=fz)return 1;
    if((other->ceilingstat|other->floorstat)&2)getzsofslope(next,x,y,&cz,&fz);else{cz=other->ceilingz;fz=other->floorz;}
    return z<=cz||z>=fz;
}
static int td_cached_blocker(long x1,long y1,long z1,short sect1,long x2,long y2,long z2)
{
    TDBlocker *cached=td_blocker_entry(x1,y1,z1,sect1);long t=0;int i,solid;
    if(cached->geometry!=geometry_generation||cached->x!=x1||cached->y!=y1||cached->z!=z1||cached->sector!=sect1||!cached->count)return 0;
    solid=wall[cached->path[cached->count-1]].nextsector<0||(wall[cached->path[cached->count-1]].cstat&32);
    for(i=0;i<cached->count;i++)if(!td_ray_cross(x1,y1,x2-x1,y2-y1,cached->path[i],i==cached->count-1&&!solid?&t:NULL))return 0;
    if(solid)return 1;
    return td_ray_blocked(x1,y1,z1,x2-x1,y2-y1,z2-z1,cached->blocking_sector,cached->path[cached->count-1],t);
}
#endif
/* Build excludes a ray intersection exactly at its endpoint. A light-grid
   node on an OPEN portal belongs to both sectors, not to an opaque boundary.
   Keep the exact integer edge and sloped-height tests; never alias solid walls. */
static int td_endpoint_portal(long x,long y,long z,int sect,int wi)
{
    walltype *a=&wall[wi],*b=&wall[a->point2];long cz,fz;int next=a->nextsector;
    if(next<0||(a->cstat&32))return -1;
    if(x<min(a->x,b->x)||x>max(a->x,b->x)||y<min(a->y,b->y)||y>max(a->y,b->y))return -1;
    if((__int64)(x-a->x)*(b->y-a->y)!=(__int64)(y-a->y)*(b->x-a->x))return -1;
    getzsofslope((short)sect,x,y,&cz,&fz);if(z<=cz||z>=fz)return -1;
    getzsofslope((short)next,x,y,&cz,&fz);if(z<=cz||z>=fz)return -1;
    return next;
}
static int td_reference_visible(long x,long y,long z,short sect,long tx,long ty,long tz,short target)
{
    int wi,next;if(cansee(x,y,z,sect,tx,ty,tz,target))return 1;
    if(target<0||target>=numsectors)return 0;
    for(wi=sector[target].wallptr;wi<sector[target].wallptr+sector[target].wallnum;wi++){
        next=td_endpoint_portal(tx,ty,tz,target,wi);
        if(next>=0&&cansee(x,y,z,sect,tx,ty,tz,(short)next))return 1;
    }return 0;
}
static int td_trace_visible(long x1,long y1,long z1,short sect1,long x2,long y2,long z2,short sect2)
{
#ifdef TD_LIGHTING_MODERN
    short queue[MAXSECTORS],parent[MAXSECTORS],parent_sector[MAXSECTORS];unsigned char seen[(MAXSECTORS+7)/8];
    long x21=x2-x1,y21=y2-y1,z21=z2-z1,dacnt,danum=1;
    if(x1==x2&&y1==y2)return td_reference_visible(x1,y1,z1,sect1,x2,y2,z2,sect2);
    if(sect1<0||sect1>=numsectors||sect2<0||sect2>=numsectors)return 0;
    TDBlocker *cached=td_blocker_entry(x1,y1,z1,sect1);
    memset(seen,0,sizeof(seen));queue[0]=sect1;seen[sect1>>3]|=1<<(sect1&7);
    for(dacnt=0;dacnt<danum;dacnt++){
        short current=queue[dacnt];sectortype *sec=&sector[current];
        for(long count=sec->wallnum,index=sec->wallptr;count>0;count--,index++){
            walltype *a=&wall[index],*b=&wall[a->point2];
            long x31=a->x-x1,x34=a->x-b->x,y31=a->y-y1,y34=a->y-b->y;
            long bot=(long)((unsigned long)y21*x34-(unsigned long)x21*y34),t;
            if(bot<=0)continue;
            t=(long)((unsigned long)y21*x31-(unsigned long)x21*y31);if((unsigned long)t>=(unsigned long)bot)continue;
            t=(long)((unsigned long)y31*x34-(unsigned long)x31*y34);if((unsigned long)t>=(unsigned long)bot)continue;
            short next=a->nextsector;t=(next<0||(a->cstat&32))?0:(long)(((__int64)t*16777216)/bot);
            if(td_ray_blocked(x1,y1,z1,x21,y21,z21,current,index,t)){
                short path[32],node=current;int count=0;
                while(node!=sect1&&count<31){path[count++]=parent[node];node=parent_sector[node];}
                cached->count=0;
                if(node==sect1){cached->x=x1;cached->y=y1;cached->z=z1;cached->sector=sect1;cached->geometry=geometry_generation;cached->blocking_sector=current;
                    for(int i=0;i<count;i++)cached->path[i]=path[count-1-i];cached->path[count]=(short)index;cached->count=(short)(count+1);}
                return 0;
            }
            if(!(seen[next>>3]&(1<<(next&7)))){seen[next>>3]|=1<<(next&7);parent[next]=(short)index;parent_sector[next]=current;queue[danum++]=next;}
        }
    }
    if(seen[sect2>>3]&(1<<(sect2&7)))return 1;
    for(long wi=sector[sect2].wallptr;wi<sector[sect2].wallptr+sector[sect2].wallnum;wi++){
        int next=td_endpoint_portal(x2,y2,z2,sect2,wi);if(next>=0&&(seen[next>>3]&(1<<(next&7))))return 1;
    }return 0;
#else
    return td_reference_visible(x1,y1,z1,sect1,x2,y2,z2,sect2);
#endif
}
static int td_light_visible(long x,long y,long z,short sect,long tx,long ty,long tz,short target)
{
    unsigned long hash;TDVisibility *c,*bucket,*slot=NULL;int value,i;
    if(disable_visibility_cache)return td_reference_visible(x,y,z,sect,tx,ty,tz,target);
#ifdef TD_LIGHTING_MODERN
    /* A checked blocker witness avoids touching the much larger exact-ray
       hash table for neighboring rays that remain in the same shadow. */
    if(td_cached_blocker(x,y,z,sect,tx,ty,tz)){
        if(verify_visibility&&td_reference_visible(x,y,z,sect,tx,ty,tz,target)){fputs("Cached shadow witness mismatch\n",stderr);exit(3);}return 0;
    }
#endif
    if(skip_ray_cache){
        value=td_trace_visible(x,y,z,sect,tx,ty,tz,target);
        if(verify_visibility&&value!=td_reference_visible(x,y,z,sect,tx,ty,tz,target)){fputs("Direct shadow traversal mismatch\n",stderr);exit(3);}return value;
    }
    hash=(unsigned long)x*73856093UL^(unsigned long)y*19349663UL^(unsigned long)z*83492791UL;
    hash^=(unsigned long)tx*2654435761UL^(unsigned long)ty*2246822519UL^(unsigned long)tz*3266489917UL;
    hash^=(unsigned long)sect<<16|(unsigned short)target;hash^=hash>>16;hash*=0x7feb352dUL;hash^=hash>>15;hash&=TD_VIS_CACHE-1;bucket=visibility_cache[hash];
    for(i=0;i<4;i++){c=&bucket[i];
    if(c->generation!=geometry_generation)slot=c;
    if(c->tx==tx&&c->ty==ty&&c->tz==tz&&c->x==x&&c->y==y&&c->z==z&&c->sector==sect&&c->target==target&&td_geometry_unchanged(c->generation,min(x,tx),min(y,ty),max(x,tx),max(y,ty))){
        c->generation=geometry_generation;
        td_visibility_hits++;
        if(verify_visibility&&c->visible!=td_reference_visible(x,y,z,sect,tx,ty,tz,target)){fputs("Visibility cache verification failed\n",stderr);exit(3);}
        return c->visible;
    }}
    c=slot?slot:&bucket[(visibility_victim[hash]++)&3];
    td_visibility_misses++;value=td_trace_visible(x,y,z,sect,tx,ty,tz,target);
    if(verify_visibility&&value!=td_reference_visible(x,y,z,sect,tx,ty,tz,target)){fputs("Modern visibility traversal mismatch\n",stderr);exit(3);}
    c->generation=geometry_generation;c->x=x;c->y=y;c->z=z;c->tx=tx;c->ty=ty;c->tz=tz;c->sector=sect;c->target=target;c->visible=value;return value;
}
/* Authored circuit identity survives controller deletion and save/load. Only
   physical lamps follow room power; monitors, pickups and fires are independent. */
static short lamp_circuits[MAXSECTORS][4],lamp_controller[MAXSECTORS];
static int lamp_circuits_ready;
static int lamp_visuals=1,sector_spill_enabled=1,portal_shade_enabled=1;
static unsigned long lamp_pairs,lamp_source_overflow;
typedef struct {long changed;double level,release;unsigned char ready,on;} TDLampTransition;
static TDLampTransition lamp_transitions[MAXSECTORS];
static long lamp_visual_clock;
static int lamp_clock_ready;
static double td_lamp_ignition(long age,int fluorescent)
{
    static int ticks[]={0,4,8,12,18,24,36};static double levels[]={0,0.65,0.15,0.85,0.40,0.96,1};int i;double f;
    if(age>=36)return 1;if(age<=0)return 0;
    if(!fluorescent){f=age/36.0;return f*f*(3-2*f);}
    for(i=1;i<7;i++)if(age<=ticks[i]){f=(age-ticks[i-1])/(double)(ticks[i]-ticks[i-1]);f=f*f*(3-2*f);return levels[i-1]+(levels[i]-levels[i-1])*f;}return 1;
}
static void td_lamp_controls(void)
{
    int i,sect,kind;short *c;
    if(lamp_clock_ready&&td_lighting_clock<lamp_visual_clock)for(sect=0;sect<numsectors;sect++)if(lamp_transitions[sect].ready)lamp_transitions[sect].changed+=td_lighting_clock-lamp_visual_clock;
    lamp_visual_clock=td_lighting_clock;lamp_clock_ready=1;
    if(!lamp_circuits_ready){
        memset(lamp_circuits,0,sizeof(lamp_circuits));
#ifdef TD_LIGHTING_MODERN
        tdms_light_circuits(&lamp_circuits[0][0],MAXSECTORS);
#endif
        lamp_circuits_ready=1;
    }
    memset(lamp_controller,255,sizeof(lamp_controller));
    for(i=0;i<MAXSPRITES;i++){
        spritetype *s=&sprite[i];sect=s->sectnum;kind=s->lotag;
        if(s->statnum!=3||s->picnum!=SECTOREFFECTOR||sect<0||sect>=numsectors||(kind!=3&&kind!=4&&kind!=8&&kind!=9&&kind!=12))continue;
        c=lamp_circuits[sect];if(c[0]==12&&kind!=12)continue;
        if(!c[0]){c[0]=(short)kind;c[1]=s->shade;c[2]=sector[sect].floorshade;c[3]=sector[sect].ceilingshade;}
        lamp_controller[sect]=(short)i;
    }
    for(sect=0;sect<numsectors;sect++)if(lamp_circuits[sect][0]==12){
        TDLampTransition *t=&lamp_transitions[sect];int on;i=lamp_controller[sect];
        on=i>=0&&!hittype[i].temp_data[3]&&(hittype[i].temp_data[0]==1||hittype[i].temp_data[0]==2);
        if(!t->ready){t->ready=1;t->on=(unsigned char)on;t->changed=td_lighting_clock-120;t->level=on?1:0;}
        else if(on!=t->on){t->release=t->level;t->on=(unsigned char)on;t->changed=td_lighting_clock;}
    }
}
static int td_night_lamp_tile(int tile)
{
    TDFixture *f=td_fixture_family(tile);return f&&!strcmp(f->kind,"lamp");
}
/* A framed, raised opening distinguishes a window from an ordinary doorway.
   A window may have one narrow sill sector between the room and the sky. */
static int td_night_window(int sect,int wi)
{
    walltype *a=&wall[wi],*b=&wall[a->point2];int next=a->nextsector,j,target;long x,y,cz,fz,ncz,nfz,top,bottom;
    if(next<0||(a->cstat&32)||sector[next].lotag)return 0;
    x=(a->x+b->x)/2;y=(a->y+b->y)/2;getzsofslope((short)sect,x,y,&cz,&fz);getzsofslope((short)next,x,y,&ncz,&nfz);
    top=max(cz,ncz);bottom=min(fz,nfz);if(bottom>=fz-1024||top>=bottom)return 0;
    if(night_outdoor[next])return 1;
    for(j=sector[next].wallptr;j<sector[next].wallptr+sector[next].wallnum;j++){
        a=&wall[j];b=&wall[a->point2];target=a->nextsector;if(target<0||!night_outdoor[target]||(a->cstat&32))continue;
        x=(a->x+b->x)/2;y=(a->y+b->y)/2;getzsofslope((short)next,x,y,&cz,&fz);getzsofslope((short)target,x,y,&ncz,&nfz);
        if(max(top,max(cz,ncz))<min(bottom,min(fz,nfz)))return 1;
    }return 0;
}
static void td_night_daylit_areas(void)
{
    unsigned char seen[MAXSECTORS],lamps[MAXSECTORS];short group[MAXSECTORS];int i,j,wi,next,head,count,has_window,has_lamp;
    memset(night_daylit,0,sizeof(night_daylit));memset(seen,0,sizeof(seen));memset(lamps,0,sizeof(lamps));
    for(i=0;i<numsectors;i++){
        lamps[i]=lamp_circuits[i][0]!=0||td_night_lamp_tile(sector[i].ceilingpicnum)||td_night_lamp_tile(sector[i].floorpicnum);
        for(wi=sector[i].wallptr;wi<sector[i].wallptr+sector[i].wallnum;wi++)if(td_night_lamp_tile(wall[wi].picnum)||((wall[wi].cstat&48)&&td_night_lamp_tile(wall[wi].overpicnum)))lamps[i]=1;
    }
    for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum<MAXSTATUS&&sprite[i].sectnum>=0&&sprite[i].sectnum<numsectors&&td_night_lamp_tile(sprite[i].picnum))lamps[sprite[i].sectnum]=1;
    for(i=0;i<numsectors;i++)if(!seen[i]&&!night_outdoor[i]&&!sector[i].lotag){
        group[0]=(short)i;seen[i]=1;count=1;has_window=has_lamp=0;
        for(head=0;head<count;head++){
            int current=group[head];if(lamps[current])has_lamp=1;
            for(wi=sector[current].wallptr;wi<sector[current].wallptr+sector[current].wallnum;wi++){
                if(td_night_window(current,wi))has_window=1;
                next=wall[wi].nextsector;if(next<0||seen[next]||night_outdoor[next]||sector[next].lotag||(wall[wi].cstat&32))continue;
                if(sector[next].ceilingz!=sector[i].ceilingz||sector[next].floorz!=sector[i].floorz||sector[next].ceilingheinum!=sector[i].ceilingheinum||sector[next].floorheinum!=sector[i].floorheinum)continue;
                seen[next]=1;group[count++]=(short)next;
            }
        }
        if(has_window&&!has_lamp)for(j=0;j<count;j++)night_daylit[group[j]]=1;
    }
}
/* Keep native authored shades alongside controller-induced differences.
   These are rendering hints; the map and gameplay shade arrays stay intact. */
static unsigned long td_spill_shade(int sect)
{
    short *c=lamp_circuits[sect];int ceiling,floor;
    unsigned long authored=((unsigned long)max(0,min(31,td_night_shade(sector[sect].ceilingshade,sect)))<<17)|((unsigned long)max(0,min(31,td_night_shade(sector[sect].floorshade,sect)))<<22);
    /* Carry exterior ambient attenuation through indirect window candidates.
       Zero keeps the original path; outdoor-to-outdoor edges stay unchanged. */
    if(night_outdoor[sect])authored|=(unsigned long)(14.0*td_night_amount()+0.5)<<28;
    if(c[0]!=3&&c[0]!=4&&c[0]!=12)return authored_light_enabled?authored|134217728UL|65536UL:0;
    ceiling=c[3];floor=c[2];
    ceiling=min(ceiling,c[1]);floor=min(floor,c[1]);
    ceiling=max(0,min(127,sector[sect].ceilingshade-ceiling));
    floor=max(0,min(127,sector[sect].floorshade-floor));
    return authored|(unsigned long)(ceiling|(floor<<8))|(portal_shade_enabled?65536UL:0);
}
static int td_spill_plane(unsigned long shade,double nz)
{
    int ceiling=shade&255,floor=(shade>>8)&255;
    return nz>0?ceiling:(nz<0?floor:max(ceiling,floor));
}
static int td_authored_plane(unsigned long shade,double nz)
{
    int ceiling=(shade>>17)&31,floor=(shade>>22)&31;
    return nz>0?ceiling:(nz<0?floor:max(ceiling,floor));
}
/* Controller deltas have different authored origins in different rooms.
   They may smooth a real shade step, but cannot create one from equal shades
   or turn a currently darker neighbour into an invented light source. */
static int td_controlled_difference(unsigned long own,unsigned long other,double nz)
{
    int change=td_spill_plane(own,nz)-td_spill_plane(other,nz);
    int actual=td_authored_plane(own,nz)-td_authored_plane(other,nz);
    if(!change||!actual||((change<0)!=(actual<0)))return 0;
    return actual>0?min(change,actual):max(change,actual);
}
static void td_portal_shades(void)
{
    int sect,wi,next,pool=0,authored,wj,target,j,duplicate,plane,difference;unsigned long entry;unsigned long stamp;walltype *a;
    portal_link_overflow=0;authored_spill_active=0;
    for(sect=0;sect<numsectors;sect++){
        sector_portal_first[sect]=(unsigned long)pool;sector_portal_count[sect]=0;stamp=sector_spill_shade[sect];
        if(portal_shade_enabled&&(stamp&65536))for(wi=sector[sect].wallptr;wi<sector[sect].wallptr+sector[sect].wallnum;wi++){
            a=&wall[wi];next=a->nextsector;if(next<0||(a->cstat&32)||!(sector_spill_shade[next]&65536))continue;
            stamp=(stamp^sector_spill_shade[next]^(unsigned long)wi)*16777619UL;
            authored=authored_light_enabled&&((sector_spill_shade[sect]|sector_spill_shade[next])&134217728UL);
            if(authored){if(((sector_spill_shade[sect]>>17)&1023)==((sector_spill_shade[next]>>17)&1023))continue;}
            else if((sector_spill_shade[sect]&65535)==(sector_spill_shade[next]&65535))continue;
            if(pool>=TD_PORTAL_LINKS){portal_link_overflow++;continue;}
            sector_portal_walls[pool++]=(unsigned long)wi|(authored?65536UL:0);sector_portal_count[sect]++;
        }
        /* Carry authored ambient through one intervening open sector. The
           receiver still traces to the bright aperture itself, so door frames,
           closed doors and walls retain their real geometric shadows. */
        if(authored_light_enabled&&portal_shade_enabled)for(wi=sector[sect].wallptr;wi<sector[sect].wallptr+sector[sect].wallnum;wi++){
            next=wall[wi].nextsector;if(next<0||(wall[wi].cstat&32))continue;
            for(wj=sector[next].wallptr;wj<sector[next].wallptr+sector[next].wallnum;wj++){
                target=wall[wj].nextsector;if(target<0||target==sect||(wall[wj].cstat&32)||!((sector_spill_shade[sect]|sector_spill_shade[target])&134217728UL))continue;
                if(td_authored_plane(sector_spill_shade[sect],1)<=td_authored_plane(sector_spill_shade[target],1)&&td_authored_plane(sector_spill_shade[sect],-1)<=td_authored_plane(sector_spill_shade[target],-1))continue;
                stamp=(stamp^sector_spill_shade[target]^(unsigned long)wj)*16777619UL;duplicate=0;
                for(j=0;j<sector_portal_count[sect];j++)if(sector_portal_walls[sector_portal_first[sect]+j]==((unsigned long)wj|65536UL)){duplicate=1;break;}
                if(duplicate)continue;if(pool>=TD_PORTAL_LINKS){portal_link_overflow++;continue;}
                sector_portal_walls[pool++]=(unsigned long)wj|65536UL;sector_portal_count[sect]++;
            }
        }
        sector_portal_planes[sect]=0;
        for(j=0;j<sector_portal_count[sect];j++){
            entry=sector_portal_walls[sector_portal_first[sect]+j];target=wall[entry&65535].nextsector;authored=(entry&65536)!=0;
            for(plane=-1;plane<=1;plane++){
                difference=authored?td_authored_plane(sector_spill_shade[sect],plane)-td_authored_plane(sector_spill_shade[target],plane):td_controlled_difference(sector_spill_shade[sect],sector_spill_shade[target],plane);
                if(authored?difference>0:difference!=0)sector_portal_planes[sect]|=plane>0?1:(plane<0?2:4);
            }
        }
        if(authored_light_enabled&&sector_portal_planes[sect])authored_spill_active=1;
        sector_portal_stamp[sect]=stamp;
    }
}
/* Controlled edges meet at a shared midpoint. Authored dark areas instead
   receive a one-sided ambient contribution from a visible brighter aperture,
   including through an intervening open sector. Geometry still blocks it. */
static double td_portal_shade(double x,double y,double z,int sect,double nz)
{
    int i,next,difference,authored;unsigned long entry;walltype *a,*b;
    double dx,dy,length,t,px,py,d2,best=1536.0*1536.0,result=0,weight,radius;long tx,ty,cz,fz;
    if(!(sector_portal_planes[sect]&(nz>0?1:(nz<0?2:4))))return 0;
    for(i=0;i<sector_portal_count[sect];i++){
        entry=sector_portal_walls[sector_portal_first[sect]+i];authored=(entry&65536)!=0;
        a=&wall[entry&65535];b=&wall[a->point2];next=a->nextsector;
        difference=authored?td_authored_plane(sector_spill_shade[sect],nz)-td_authored_plane(sector_spill_shade[next],nz):td_controlled_difference(sector_spill_shade[sect],sector_spill_shade[next],nz);
        if(!difference||(authored&&difference<0))continue;radius=authored?1536.0:512.0;
        dx=b->x-a->x;dy=b->y-a->y;length=dx*dx+dy*dy;if(length<1)continue;
        t=max(0.0,min(1.0,((x-a->x)*dx+(y-a->y)*dy)/length));px=a->x+t*dx;py=a->y+t*dy;
        d2=(x-px)*(x-px)+(y-py)*(y-py);if(d2>=best||d2>=radius*radius)continue;
        tx=td_trunc(px);ty=td_trunc(py);if(fabs(dx)>=fabs(dy))ty+=dx>0?-2:2;else tx+=dy>0?2:-2;
        if(!inside(tx,ty,(short)next))continue;
        getzsofslope((short)next,tx,ty,&cz,&fz);if(z<=cz||z>=fz)continue;
        if(!td_light_visible(td_trunc(x),td_trunc(y),td_trunc(z),(short)sect,tx,ty,td_trunc(z),(short)next))continue;
        weight=1.0-sqrt(d2)/radius;weight=(authored?1.0:0.5)*weight*weight*(3.0-2.0*weight);
        result=difference*weight;
        if(authored&&!(sector_spill_shade[sect]>>28))result*=1.0-(sector_spill_shade[next]>>28)/15.0;
        best=d2;
    }
    return result;
}
static void td_spill_recover(double *rgb,double *incoming,int sect,double nz,double x,double y,double z)
{
    unsigned long packed=sector_spill_shade[sect];double peak,lift,scale;int i;
    if(test_old_bleed)return;
    if(portal_shade_enabled){scale=td_portal_shade(x,y,z,sect,nz);for(i=0;i<3;i++)rgb[i]+=scale;return;}
    if(!packed)return;
    peak=max(incoming[0],max(incoming[1],incoming[2]));if(peak<=0)return;
    lift=td_spill_plane(packed,nz);scale=lift/max(4.0,peak);
    for(i=0;i<3;i++)rgb[i]+=incoming[i]*scale;
}
static double td_lamp_power(int tile,int sect,long shade,int independent)
{
    TDFixture *f=td_fixture_family(tile);short *c;int index,kind;long dark,bright,state;
    if(independent||!f||strcmp(f->kind,"lamp")||sect<0||sect>=numsectors)return 1;
    c=lamp_circuits[sect];kind=c[0];if(!kind)return 1;index=lamp_controller[sect];bright=c[1];dark=c[3];
    if(kind==12){
        if(index<0||hittype[index].temp_data[3])return 0;
        TDLampTransition *t=&lamp_transitions[sect];long age=max(0,td_lighting_clock-t->changed);double base;
        state=hittype[index].temp_data[0];
        if(state==0||state==3){base=lamp_visuals&&age<8?t->release*(1-age/8.0)*(1-age/8.0):0;t->level=base;return base;}
        shade=sector[sect].ceilingshade;dark=hittype[index].temp_data[2];bright=sprite[index].shade;
        base=state==2||dark<=bright?1:max(0.0,min(1.0,(dark-shade)/(double)(dark-bright)));
        if(lamp_visuals)base*=td_lamp_ignition(age,tile==TECHLIGHT2||tile==TECHLIGHT4||tile==WALLLIGHT1||tile==WALLLIGHT2||tile==WALLLIGHT3||tile==WALLLIGHT4);
        t->level=base;return base;
    }else{
        if(kind==3&&index>=0&&!hittype[index].temp_data[4])return 1;
        if(kind==3||kind==4)dark=c[2];
    }
    if(dark<=bright)return 1;
    return max(0.0,min(1.0,(dark-shade)/(double)(dark-bright)));
}
static void td_add_source(int tile,short sect,double x,double y,double z,double nx,double ny,double nz,int directional,double power)
{
    TDFixture *r;TDSource *e;long ceiling,floor;
    if(sect<0||sect>=numsectors)return;
    if(td_fixture(tile))tile=td_display_tile(tile);
    r=td_fixture_family(tile);if(!r)return;
    if(inside((long)x,(long)y,sect)!=1)return;
    getzsofslope(sect,(long)x,(long)y,&ceiling,&floor);if(floor-ceiling<64)return;
    if(source_count>=TD_SOURCES){lamp_source_overflow++;return;}
    e=&sources[source_count++];e->x=x;e->y=y;e->z=max(ceiling+16,min(z,floor-16));
    e->sector=sect;e->radius=r->radius*td_light_bleed/100.0;
    e->sprite_index=-1;e->weight=1;e->strength=TD_SPILL_GAIN*r->strength*min(1.0,sqrt(r->coverage)*(!strcmp(r->kind,"neon")||!strcmp(r->kind,"security")?3.0:2.0));
    e->power=power;e->strength*=power;
    e->lamp=lamp_visuals&&!strcmp(r->kind,"lamp");
    if(!td_fixture(tile))e->strength=0; /* Broken fixtures retain a dark room, without emission. */
    e->nx=nx;e->ny=ny;e->nz=nz;e->directional=directional;e->tile=tile;
    e->color[0]=r->color[0];e->color[1]=r->color[1];e->color[2]=r->color[2];
}
void td_reset_transient_lights(void){night_ready=0;memset(bursts,0,sizeof(bursts));lamp_circuits_ready=0;lamp_clock_ready=0;memset(lamp_circuits,0,sizeof(lamp_circuits));memset(lamp_transitions,0,sizeof(lamp_transitions));lamp_visuals=!(td_verifying&&getenv("TUINDUKE_TEST_LEGACY_LAMP_VISUALS"));sector_spill_enabled=!(td_verifying&&getenv("TUINDUKE_TEST_LEGACY_SECTOR_SPILL"));portal_shade_enabled=!(td_verifying&&getenv("TUINDUKE_TEST_LEGACY_PORTAL_SHADE"));authored_light_enabled=!(td_verifying&&getenv("TUINDUKE_TEST_LEGACY_AUTHORED_LIGHT"));memset(sky_lights,0,sizeof(sky_lights));}
int td_transient_count(void){int i,n=0;for(i=0;i<32;i++)if(bursts[i].active)n++;return n;}
void td_explosion_spawn(int index)
{
    spritetype *s;TDBurst *e;int i,slot=0;long oldest=0x7fffffff;
    if(index<0||index>=MAXSPRITES)return;s=&sprite[index];
    if(s->picnum!=EXPLOSION2&&s->picnum!=EXPLOSION2BOT&&s->picnum!=SHRINKEREXPLOSION&&s->picnum!=COOLEXPLOSION1)return;
    /* Floor and main sprites can represent the same blast. Merge that pair. */
    for(i=0;i<32;i++){
        e=&bursts[i];
        if(e->active&&e->tick==totalclock&&e->sector==s->sectnum&&labs(e->x-s->x)<128&&labs(e->y-s->y)<128)return;
        if(!e->active){slot=i;oldest=-1;}
        else if(oldest>=0&&e->tick<oldest){oldest=e->tick;slot=i;}
    }
    e=&bursts[slot];e->x=s->x;e->y=s->y;e->z=s->z;e->sector=s->sectnum;e->tick=totalclock;e->active=1;
    e->r=1.0f;e->g=0.36f;e->b=0.08f;
    if(s->picnum==SHRINKEREXPLOSION){e->r=0.25f;e->g=1.0f;e->b=0.25f;}
    if(s->picnum==COOLEXPLOSION1){e->r=0.25f;e->g=0.55f;e->b=1.0f;}
}
static void td_add_bursts(void)
{
    int i;long age,cz,fz;double fade;TDBurst *b;TDSource *e;
    for(i=0;i<32&&source_count<TD_SOURCES;i++) {
        b=&bursts[i];if(!b->active)continue;age=max(0,totalclock-b->tick);
        if(td_verifying&&getenv("TUINDUKE_TEST_EXPLOSION_AGE"))age+=atoi(getenv("TUINDUKE_TEST_EXPLOSION_AGE"));
        if(age>=72||b->sector<0||b->sector>=numsectors){b->active=0;continue;}
        getzsofslope(b->sector,b->x,b->y,&cz,&fz);fade=1.0-age/72.0;
        e=&sources[source_count++];memset(e,0,sizeof(*e));e->sprite_index=-1;
        e->x=b->x;e->y=b->y;e->z=max(cz+32,min(b->z,fz-32));e->sector=b->sector;
        e->radius=(3072.0+1024.0*fade)*td_light_bleed/100.0;e->strength=TD_SPILL_GAIN*30.0*fade*fade;
        e->color[0]=b->r;e->color[1]=b->g;e->color[2]=b->b;
    }
}
int td_sector_lights(int sect)
{
    int i,n=0;double dx,dy;TDSource *e;long *bounds;
    if(!td_lighting_enabled||!td_lights_active()||sect<0||sect>=numsectors)return 0;
    if(sector_generation[sect]==light_generation)return sector_source_count[sect];
    bounds=sector_bounds[sect];
    for(i=0;i<source_count;i++){
        e=&sources[i];dx=max(0,max(bounds[0]-e->x,e->x-bounds[2]));dy=max(0,max(bounds[1]-e->y,e->y-bounds[3]));
        if(dx*dx+dy*dy<=e->radius*e->radius)sector_sources[sect][n++]=(unsigned short)i;
    }
    if(sector_geometry_checked[sect]!=geometry_generation){
        double x1=bounds[0],y1=bounds[1],x2=bounds[2],y2=bounds[3];
        for(i=0;i<n;i++){e=&sources[sector_sources[sect][i]];x1=min(x1,e->x);y1=min(y1,e->y);x2=max(x2,e->x);y2=max(y2,e->y);}
        for(i=0;i<sector_portal_count[sect];i++){walltype *a=&wall[sector_portal_walls[sector_portal_first[sect]+i]&65535],*b=&wall[a->point2];x1=min(x1,min(a->x,b->x));y1=min(y1,min(a->y,b->y));x2=max(x2,max(a->x,b->x));y2=max(y2,max(a->y,b->y));}
        if(!sector_geometry_stamp[sect]||!td_geometry_unchanged(sector_geometry_checked[sect],x1,y1,x2,y2))sector_geometry_stamp[sect]=geometry_generation;
        sector_geometry_checked[sect]=geometry_generation;
    }
    {int changed=sector_previous_count[sect]!=n||sector_previous_intensity[sect]!=td_light_intensity||sector_previous_spill_shade[sect]!=sector_portal_stamp[sect];sector_previous_spill_shade[sect]=sector_portal_stamp[sect];
        for(i=0;i<n;i++){unsigned long id=sources[sector_sources[sect][i]].radiance;if(sector_previous_ids[sect][i]!=id)changed=1;sector_previous_ids[sect][i]=id;}
        sector_previous_count[sect]=n;sector_previous_intensity[sect]=td_light_intensity;
        if(changed&&!++sector_radiance[sect]){memset(irradiance_nodes,0,sizeof(irradiance_nodes));memset(floor_quads,0,sizeof(floor_quads));sector_radiance[sect]=1;}
    }
    sector_has_fixture[sect]=0;for(i=0;i<n;i++){
        TDFixture *f=td_fixture_family(sources[sector_sources[sect][i]].tile);
        if(f&&strcmp(f->kind,"pickup")&&strcmp(f->kind,"control")){sector_has_fixture[sect]=1;break;}
    }
    sector_plane_flags[sect]=0;
    for(i=0;i<n;i++){e=&sources[sector_sources[sect][i]];if(e->strength<=0)continue;
        if(!e->directional||e->nz!=1||(!test_old_bleed&&sector_spill_enabled&&e->lamp))sector_plane_flags[sect]|=1;
        if(!e->directional||e->nz!=-1)sector_plane_flags[sect]|=2;
    }
    sector_source_count[sect]=(unsigned short)n;sector_generation[sect]=light_generation;return n;
}
static int td_static_surface_lights(int sect,int ceiling)
{
    if(sect<0||sect>=numsectors)return 0;td_sector_lights(sect);if(!td_lights_active())return 0;return (sector_portal_planes[sect]&(ceiling?1:2))||(sector_plane_flags[sect]&(ceiling?1:2))!=0;
}
int td_surface_lights(int sect,int ceiling)
{
    if(td_static_surface_lights(sect,ceiling))return 1;
    return td_flashlight_active()&&sect>=0&&sect<numsectors?2:0;
}
static int td_static_wall_lights_raw(int wi,int sect)
{
    int i,n=td_sector_lights(sect);walltype *a,*b;TDSource *e;double wx,wy,dx,dy,side,t,d2,length2,sign;
    if(td_lights_active()&&sect>=0&&sect<numsectors&&(sector_portal_planes[sect]&4))return 1;
    if(!n||wi<0||wi>=numwalls)return 0;a=&wall[wi];b=&wall[a->point2];wx=b->x-a->x;wy=b->y-a->y;length2=wx*wx+wy*wy;if(length2<1)return 0;
    sign=((globalposx-a->x)*(-wy)+(globalposy-a->y)*wx)<0?-1:1;
    for(i=0;i<n;i++){
        e=&sources[sector_sources[sect][i]];if(e->strength<=0)continue;
        dx=e->x-a->x;dy=e->y-a->y;side=(dx*(-wy)+dy*wx)*sign;
        if(side<-4*sqrt(length2))continue;
        t=max(0,min(1,(dx*wx+dy*wy)/length2));dx-=t*wx;dy-=t*wy;d2=dx*dx+dy*dy;
        if(d2<e->radius*e->radius)return 1;
    }
    return 0;
}
static int td_static_wall_lights(int wi,int sect)
{
    static int previous_wall=-2,previous_sector=-2,result;
    static unsigned long previous_view,previous_generation;
    if(!td_flashlight_active())return td_static_wall_lights_raw(wi,sect);
    if(previous_wall!=wi||previous_sector!=sect||previous_view!=wall_generation||previous_generation!=light_generation){
        result=td_static_wall_lights_raw(wi,sect);previous_wall=wi;previous_sector=sect;previous_view=wall_generation;previous_generation=light_generation;
    }
    return result;
}
int td_wall_lights(int wi,int sect)
{
    if(wi<0||wi>=numwalls)return 0;
    if(td_static_wall_lights(wi,sect))return 1;
    return td_flashlight_active()&&wi>=0&&wi<numwalls&&sect>=0&&sect<numsectors?2:0;
}
long td_ambient_shade(long shade,int tile,int sect)
{
    if(sect<0||sect>=numsectors||(!td_lights_active()&&td_night_amount()<=0))return shade;
    if((night_outdoor[sect]||night_daylit[sect])&&td_night_amount()>0&&!td_fixture(tile)&&!((sector[sect].ceilingstat&1)&&tile>=0&&tile<MAXTILES&&night_sky_tiles[tile]))return td_night_shade(shade,sect);
    if(shade<0)return shade;
    if(sector[sect].ceilingstat&1)return shade;
    if(td_fixture(tile)){
        TDFixture *f=td_fixture(tile);double power=td_lamp_power(tile,sect,shade,0);
        if(!strcmp(f->kind,"control"))return shade;
        if(!strcmp(f->kind,"lamp")&&power<1)return lamp_visuals?td_trunc(shade*(1-power)):shade;
        return min(shade,0);
    }
    if(td_room_contrast<=0)return shade;
    if(!td_sector_lights(sect)||!sector_has_fixture[sect])return shade;
    return min(numpalookups-1,shade+td_room_contrast);
}
static void td_add_flat_strip(int tile,int sect,int ceiling,double lx,double ly,double hx,double hy)
{
    int i,n,start,paired;double span=max(hx-lx,hy-ly),x,y,weight;long cz,fz;TDFixture *f;
    if(!td_fixture_family(tile))return;
    n=max(1,min(6,(int)ceil(span/1024.0)));f=td_fixture_family(tile);paired=lamp_visuals&&ceiling&&n==1&&span>=384&&!strcmp(f->kind,"lamp");
    if(paired){n=2;lamp_pairs++;}weight=paired?0.5:1.0/sqrt((double)n);
    for(i=0;i<n;i++){
        x=(lx+hx)*0.5;y=(ly+hy)*0.5;
        if(hx-lx>=hy-ly)x=paired?x+(i?64:-64):lx+(i+0.5)*(hx-lx)/n;else y=paired?y+(i?64:-64):ly+(i+0.5)*(hy-ly)/n;
        getzsofslope(sect,(long)x,(long)y,&cz,&fz);start=source_count;
        td_add_source(tile,(short)sect,x,y,ceiling?cz+32:fz-32,0,0,ceiling?1:-1,1,td_lamp_power(tile,sect,ceiling?sector[sect].ceilingshade:sector[sect].floorshade,0));
        if(source_count>start){sources[start].strength*=weight;sources[start].weight=weight;}
    }
}
static void td_add_wall_band(int tile,short sect,walltype *a,walltype *b,double nx,double ny,long top,long bottom)
{
    int i,n,start;double length,weight,t;
    if(bottom-top<32||!td_fixture_family(tile))return;
    length=sqrt((double)(b->x-a->x)*(b->x-a->x)+(double)(b->y-a->y)*(b->y-a->y));
    n=max(1,min(6,(int)ceil(length/1024.0)));weight=1.0/sqrt((double)n);
    for(i=0;i<n;i++){
        t=(i+0.5)/n;start=source_count;
        td_add_source(tile,sect,a->x+t*(b->x-a->x)+nx*8,a->y+t*(b->y-a->y)+ny*8,top+(bottom-top)*0.5,nx,ny,0,1,td_lamp_power(tile,sect,a->shade,a->hitag==1));
        if(source_count>start){sources[start].strength*=weight;sources[start].weight=weight;}
    }
}
/* The sky supplies soft ambient light at real outdoor/indoor apertures.
   Sources stay on the outdoor side and use the same portal/wall visibility as
   all other lights. Night skies remain dim and coloured by their own artwork. */
static TDSkyLight *td_sky_light(int tile)
{
    TDSkyLight *r;unsigned char *art;int x,y,index,ch,count=0,w,h;double sum[3]={0,0,0},peak;
    if(tile<0||tile>=MAXTILES)return NULL;r=&sky_lights[tile];if(r->ready)return r;
    r->ready=1;w=tilesizx[tile];h=tilesizy[tile];if(w<=0||h<=0)return r;
    if(!waloff[tile])loadtile((short)tile);art=(unsigned char *)waloff[tile];if(!art)return r;
    for(x=0;x<16;x++)for(y=0;y<16;y++){
        index=art[(x*w/16)*h+y*h/16];if(index==255)continue;
        for(ch=0;ch<3;ch++)sum[ch]+=(unsigned char)palette[index*3+ch];count++;
    }
    if(!count)return r;for(ch=0;ch<3;ch++)sum[ch]/=count;peak=max(sum[0],max(sum[1],sum[2]));
    if(peak<0.5)return r;
    for(ch=0;ch<3;ch++)r->color[ch]=0.25+0.75*sum[ch]/peak;
    r->strength=2.0+10.0*min(1.0,peak/40.0);return r;
}
static void td_add_sky_lights(void)
{
    int sect,wi,next,i,n;walltype *a,*b;TDSkyLight *sky;TDSource *e;
    double dx,dy,length,x,y,t,nx,ny,power;long cz,fz,ncz,nfz,top,bottom;
    sky_source_count=sky_source_skipped=0;if(!authored_light_enabled||test_old_bleed)return;
    for(sect=0;sect<numsectors;sect++)if(sector[sect].ceilingstat&1){
        sky=td_sky_light(sector[sect].ceilingpicnum);if(!sky||sky->strength<=0)continue;
        for(wi=sector[sect].wallptr;wi<sector[sect].wallptr+sector[sect].wallnum;wi++){
            a=&wall[wi];next=a->nextsector;if(next<0||(a->cstat&32)||(sector[next].ceilingstat&1))continue;
            b=&wall[a->point2];dx=b->x-a->x;dy=b->y-a->y;length=sqrt(dx*dx+dy*dy);if(length<128)continue;
            nx=-dy/length;ny=dx/length;n=max(1,min(2,(int)ceil(length/2048.0)));
            for(i=0;i<n;i++){
                t=(i+0.5)/n;x=a->x+dx*t+nx*16;y=a->y+dy*t+ny*16;if(!inside((long)x,(long)y,(short)sect))continue;
                getzsofslope((short)sect,(long)x,(long)y,&cz,&fz);getzsofslope((short)next,(long)(a->x+dx*t),(long)(a->y+dy*t),&ncz,&nfz);
                top=max(cz,ncz);bottom=min(fz,nfz);if(bottom-top<256)continue;
                if(source_count>=TD_SOURCES-32||sky_source_count>=64){sky_source_skipped++;continue;}
                power=1.0-0.9*td_night_amount();power*=power;
                power*=max(0.1,min(1.0,(32.0-max(0,td_night_shade(sector[sect].floorshade,sect)))/32.0));
                e=&sources[source_count++];memset(e,0,sizeof(*e));e->x=x;e->y=y;e->z=top+(bottom-top)*0.35;
                e->sector=(short)sect;e->sprite_index=-1;e->tile=-3;e->radius=4096.0*td_light_bleed/100.0;
                e->strength=sky->strength*power/n;e->power=power;e->weight=1.0/n;e->directional=1;e->nx=-nx;e->ny=-ny;
                memcpy(e->color,sky->color,sizeof(e->color));sky_source_portal[source_count-1]=wi;sky_source_count++;
            }
        }
    }
}
void td_frame_lights(void)
{
    int si,wi,i,tile;long cz,fz,ncz,nfz;walltype *a,*b;sectortype *s;spritetype *sp;
    double length,nx,ny,x,y,lx,ly,hx,hy;
    td_monsters_tick();
    td_lighting_clock=totalclock;
    td_update_visibility_geometry();
    if(!loaded)td_load_lights();td_lamp_controls();td_night_areas();for(si=0;si<numsectors;si++)sector_spill_shade[si]=sector_spill_enabled?td_spill_shade(si):0;td_portal_shades();source_count=0;lamp_pairs=lamp_source_overflow=0;td_render_wall=-1;td_render_sector=-1;
    if(++light_generation==0){memset(sector_generation,0,sizeof(sector_generation));light_generation=1;}
    for(si=0;si<numsectors;si++) {
        s=&sector[si];lx=ly=1e30;hx=hy=-1e30;
        for(wi=s->wallptr;wi<s->wallptr+s->wallnum;wi++) {
            a=&wall[wi];b=&wall[a->point2];lx=min(lx,a->x);hx=max(hx,a->x);ly=min(ly,a->y);hy=max(hy,a->y);
            if(!td_fixture_family(a->picnum)&&!((a->cstat&48)&&td_fixture_family(a->overpicnum))&&!(a->cstat&2))continue;
            length=sqrt((double)(b->x-a->x)*(b->x-a->x)+(double)(b->y-a->y)*(b->y-a->y));if(length<1)continue;
            nx=-(b->y-a->y)/length;ny=(b->x-a->x)/length;x=(a->x+b->x)*0.5;y=(a->y+b->y)*0.5;
            if(inside((long)(x+nx*8),(long)(y+ny*8),si)!=1){nx=-nx;ny=-ny;}
            getzsofslope(si,(long)x,(long)y,&cz,&fz);
            if(a->nextsector<0||a->nextsector>=numsectors){
                td_add_wall_band(a->picnum,(short)si,a,b,nx,ny,cz,fz);
            }else{
                getzsofslope(a->nextsector,(long)x,(long)y,&ncz,&nfz);
                if(!((s->ceilingstat&1)&&(sector[a->nextsector].ceilingstat&1)))
                    td_add_wall_band(a->picnum,(short)si,a,b,nx,ny,cz,min(fz,ncz));
                tile=a->picnum;if((a->cstat&2)&&a->nextwall>=0)tile=wall[a->nextwall].picnum;
                td_add_wall_band(tile,(short)si,a,b,nx,ny,max(cz,nfz),fz);
                if(a->cstat&48)td_add_wall_band(a->overpicnum,(short)si,a,b,nx,ny,max(cz,ncz),min(fz,nfz));
            }
        }
        sector_bounds[si][0]=(long)lx;sector_bounds[si][1]=(long)ly;sector_bounds[si][2]=(long)hx;sector_bounds[si][3]=(long)hy;
        x=(lx+hx)*0.5;y=(ly+hy)*0.5;
        getzsofslope(si,(long)x,(long)y,&cz,&fz);
        if(!(s->ceilingstat&1))td_add_flat_strip(s->ceilingpicnum,si,1,lx,ly,hx,hy);
        if(!(s->floorstat&1))td_add_flat_strip(s->floorpicnum,si,0,lx,ly,hx,hy);
    }
    for(i=0;i<MAXSPRITES;i++) {
        sp=&sprite[i];if(sp->statnum>=MAXSTATUS||(sp->cstat&32768)||!sp->xrepeat||!sp->yrepeat||!td_fixture_family(sp->picnum))continue;
        x=sp->z;if(!(sp->cstat&128)&&!(sp->cstat&32))x-=(long)tilesizy[sp->picnum]*sp->yrepeat*2;
        lx=sp->x;ly=sp->y;
        if(sp->cstat&16){
            nx=sintable[(sp->ang+512)&2047]/16384.0;ny=sintable[sp->ang&2047]/16384.0;
            if(inside((long)(lx+nx*16),(long)(ly+ny*16),sp->sectnum)!=1){nx=-nx;ny=-ny;}
            lx+=nx*16;ly+=ny*16;
        }
        tile=sp->picnum;
        if((tile==VIEWSCREEN||tile==VIEWSCREEN2)&&!screen_emission[i].valid&&camsprite>=0&&sp->owner>=0&&sp->owner<MAXSPRITES&&hittype[sp->owner].temp_data[0]==1)tile=STATIC;
        {TDFixture *f=td_fixture(td_display_tile(tile));int before=source_count;
            if(f&&!strcmp(f->kind,"control")){
                double horizontal=(f->center_x-0.5)*tilesizx[tile]*sp->xrepeat/4.0;
                if(sp->cstat&4)horizontal=-horizontal;
                if(sp->cstat&16){lx+=sintable[sp->ang&2047]/16384.0*horizontal;ly-=sintable[(sp->ang+512)&2047]/16384.0*horizontal;}
                x+=(f->center_y-0.5)*tilesizy[tile]*sp->yrepeat*4.0;
            }
            td_add_source(tile,sp->sectnum,lx,ly,x,0,0,0,0,td_lamp_power(tile,sp->sectnum,sp->shade,0));
            if(source_count>before){sources[before].sprite_index=i;td_card_emission(&sources[before],sp->pal);if(tile==VIEWSCREEN||tile==VIEWSCREEN2)td_screen_source(&sources[before],i);}
        }
    }
    td_add_sky_lights();
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_TEST_TRANSIENT_ONLY"))source_count=0;
    td_add_bursts();
    for(i=0;i<source_count;i++){
        TDSource *e=&sources[i],*old=&previous_shapes[i];
        if(!old->shape||e->x!=old->x||e->y!=old->y||e->z!=old->z||e->radius!=old->radius||e->nx!=old->nx||e->ny!=old->ny||e->nz!=old->nz||e->sector!=old->sector||e->directional!=old->directional||e->lamp!=old->lamp){
            if(++next_shape==0){memset(field_nodes,0,sizeof(field_nodes));next_shape=1;}e->shape=next_shape;
        }else e->shape=old->shape;
        if(e->shape!=old->shape||e->strength!=old->strength||e->color[0]!=old->color[0]||e->color[1]!=old->color[1]||e->color[2]!=old->color[2]||!old->radiance){
            if(++next_radiance==0){memset(irradiance_nodes,0,sizeof(irradiance_nodes));memset(floor_quads,0,sizeof(floor_quads));next_radiance=1;}e->radiance=next_radiance;
        }else e->radiance=old->radiance;
        if(trace_emitters&&(old->tile!=e->tile||old->strength!=e->strength||memcmp(old->color,e->color,sizeof(e->color))))fprintf(stdout,"Emitter tick=%ld tile=%d sector=%d pos=%.0f,%.0f,%.0f rgb=%.4f,%.4f,%.4f strength=%.4f\n",td_lighting_clock,e->tile,e->sector,e->x,e->y,e->z,e->color[0],e->color[1],e->color[2],e->strength);
        *old=*e;
    }
}
int td_lights_active(void) {return ((td_lighting_enabled&&(source_count>0||authored_spill_active))||td_flashlight_active())&&!suppress_sources;}
void td_refresh_screen(int tile)
{
    int i;TDFixture *r;
    if(!loaded||(tile!=VIEWSCREEN&&tile!=VIEWSCREEN2))return;r=td_fixture(tile);if(!r)return;
    if(screen_capture_index>=0&&screen_capture_index<MAXSPRITES){
        TDFixture frame=*r;TDScreenEmission *m=&screen_emission[screen_capture_index];td_measure_emission(&frame);
        m->valid=1;m->tile=tile;m->coverage=frame.coverage;memcpy(m->color,frame.color,sizeof(m->color));
        if(trace_emitters)fprintf(stdout,"Cached monitor=%d tick=%ld rgb=%.4f,%.4f,%.4f\n",screen_capture_index,td_lighting_clock,m->color[0],m->color[1],m->color[2]);
        return;
    }
    td_measure_emission(r);
    if(trace_emitters)fprintf(stdout,"Live screen tick=%ld tile=%d rgb=%.4f,%.4f,%.4f coverage=%.4f\n",td_lighting_clock,tile,r->color[0],r->color[1],r->color[2],r->coverage);
    if(trace_emitters)for(i=0;i<source_count;i++)if(sources[i].tile==tile&&sources[i].sprite_index>=0){int index=sources[i].sprite_index,owner=sprite[index].owner;fprintf(stdout,"Live owner: monitor=%d owner=%d owner_tile=%d hitag=%d\n",index,owner,owner>=0&&owner<MAXSPRITES?sprite[owner].picnum:-1,sprite[index].hitag);}
    for(i=0;i<source_count;i++)if(sources[i].tile==tile){
        if(td_screen_source(&sources[i],sources[i].sprite_index))continue;
        sources[i].strength=sources[i].weight*TD_SPILL_GAIN*r->strength*min(1.0,sqrt(r->coverage)*(!strcmp(r->kind,"security")?3.0:2.0));
        memcpy(sources[i].color,r->color,sizeof(r->color));
        if(++next_radiance==0){memset(irradiance_nodes,0,sizeof(irradiance_nodes));memset(floor_quads,0,sizeof(floor_quads));next_radiance=1;}
        sources[i].radiance=next_radiance;previous_shapes[i]=sources[i];
    }
    if(++light_generation==0){memset(sector_generation,0,sizeof(sector_generation));light_generation=1;}
}
static double td_exact_factor(TDSource *e,double x,double y,double z,short sect)
{
    double dx=x-e->x,dy=y-e->y,dz=(z-e->z)/16.0,d2=dx*dx+dy*dy+dz*dz,r2=e->radius*e->radius,facing=1,t;
    if(d2>=r2)return 0;
    if(e->directional){t=dx*e->nx+dy*e->ny+dz*e->nz;if(t<((test_old_bleed||e->nz)?0:-16)){if(!test_old_bleed&&sector_spill_enabled&&e->lamp&&e->nz==1)facing=0.35;else return 0;}else facing=test_old_bleed?0.25+0.75*t/max(1.0,sqrt(d2)):0.60+0.40*max(0,t)/max(1.0,sqrt(d2));}
    if(!td_light_visible(td_trunc(e->x),td_trunc(e->y),td_trunc(e->z),e->sector,td_trunc(x),td_trunc(y),td_trunc(z),sect))return 0;
    t=1.0-d2/r2;if(!test_old_bleed&&e->lamp){double core=t*t;facing*=1.0+0.4*core*core;}return (test_old_bleed?t*t:t*(0.6+0.4*t))*facing;
}
static double td_field_node(TDSource *e,long x,long y,long z,short sect,int *valid)
{
    unsigned long hash;TDFieldNode *node;long cz,fz,zsample;double factor;
    hash=(unsigned long)x*73856093UL^(unsigned long)y*19349663UL^(unsigned long)z*83492791UL^e->shape*2654435761UL^(unsigned long)sect*2246822519UL;
    hash^=hash>>16;hash*=0x7feb352dUL;hash^=hash>>15;node=&field_nodes[hash&(TD_FIELD_CACHE-1)];
    if(node->shape==e->shape&&node->x==x&&node->y==y&&node->z==z&&node->sector==sect&&td_geometry_unchanged(node->geometry,min(x,e->x),min(y,e->y),max(x,e->x),max(y,e->y))){
        node->geometry=geometry_generation;
        td_field_hits++;*valid=node->valid;
        if(verify_field&&*valid){getzsofslope(sect,x,y,&cz,&fz);zsample=max(cz+16,min(z,fz-16));factor=td_exact_factor(e,x,y,zsample,sect);if(fabs(node->factor-factor)>0.000001){fputs("Light-field cache verification failed\n",stderr);exit(3);}}
        return node->factor;
    }
    td_field_misses++;*valid=inside(x,y,sect)==1;factor=0;
    if(*valid){getzsofslope(sect,x,y,&cz,&fz);if(fz-cz<32)*valid=0;else{zsample=max(cz+16,min(z,fz-16));factor=td_exact_factor(e,x,y,zsample,sect);}}
    node->x=x;node->y=y;node->z=z;node->shape=e->shape;node->geometry=geometry_generation;node->sector=sect;node->valid=(short)*valid;node->factor=(float)factor;return node->factor;
}
static void td_direct_rgb(double x,double y,double z,short sect,double nx,double ny,double nz,double *rgb,int node)
{
    int i,n=td_sector_lights(sect),valid;double dx,dy,dz,d2,r2,facing,t,distance,emitter,incoming[3]={0,0,0};TDSource *e;
    skip_ray_cache=!node;
    rgb[0]=rgb[1]=rgb[2]=0;
    for(i=0;i<n;i++) {
        e=&sources[sector_sources[sect][i]];if(e->strength<=0)continue;dx=x-e->x;dy=y-e->y;dz=(z-e->z)/16.0;
        d2=dx*dx+dy*dy+dz*dz;r2=e->radius*e->radius;if(d2>=r2)continue;
        facing=1.0;
        if(nx||ny||nz){t=(-dx*nx-dy*ny-dz*nz)/max(1.0,sqrt(d2));if(t<=0)continue;facing=test_old_bleed?t:0.40+0.60*t;}
        if(node)t=td_field_node(e,td_trunc(x),td_trunc(y),td_trunc(z),sect,&valid);
        else{
            /* The exact fallback already computed the distance above. Keep
               the same arithmetic, sharing its square root with facing. */
            emitter=1;
            if(e->directional){
                t=dx*e->nx+dy*e->ny+dz*e->nz;
                if(t<((test_old_bleed||e->nz)?0:-16)){if(!test_old_bleed&&sector_spill_enabled&&e->lamp&&e->nz==1)emitter=0.35;else continue;}
                else{distance=max(1.0,sqrt(d2));emitter=test_old_bleed?0.25+0.75*t/distance:0.60+0.40*max(0,t)/distance;}
            }
            if(!td_light_visible(td_trunc(e->x),td_trunc(e->y),td_trunc(e->z),e->sector,td_trunc(x),td_trunc(y),td_trunc(z),sect))continue;
            t=1.0-d2/r2;if(!test_old_bleed&&e->lamp){double core=t*t;emitter*=1.0+0.4*core*core;}t=(test_old_bleed?t*t:t*(0.6+0.4*t))*emitter;
        }
        if(t<=0)continue;
        t*=e->strength*facing*td_light_intensity/100.0;
        rgb[0]+=t*e->color[0];rgb[1]+=t*e->color[1];rgb[2]+=t*e->color[2];
        if(!portal_shade_enabled&&sector_spill_shade[sect]&&e->lamp&&e->sector!=sect){incoming[0]+=t*e->color[0];incoming[1]+=t*e->color[1];incoming[2]+=t*e->color[2];}
    }
    td_spill_recover(rgb,incoming,sect,nz,x,y,z);
    skip_ray_cache=0;
}
static int td_gpu_request(double x,double y,double z,short sect,double nx,double ny,double nz)
{
    int id;TDGPURequest *r;
    /* The screen sample caches already own and share these handles. Append
       once per cache miss instead of hashing six doubles a second time. */
    if(gpu_request_count==TD_GPU_REQUESTS)return -1;
    id=gpu_request_count++;r=&gpu_requests[id];
    r->position[0]=x;r->position[1]=y;r->position[2]=z;r->position[3]=0;
    r->normal[0]=nx;r->normal[1]=ny;r->normal[2]=nz;r->normal[3]=sect;
    return id;
}
static void td_direct_cached(double x,double y,double z,short sect,double nx,double ny,double nz,double *rgb)
{
    double point[6],value[3];unsigned long hash=2166136261UL;int i,j;TDDirectSample *bucket,*entry=NULL;
    union {double d;unsigned long bits[2];} word;
    if(light_history_current>=0&&gpu_light_stage==0)light_cpu_points++;
    if(gpu_light_stage==1){
        gpu_sample_request=td_gpu_request(x,y,z,sect,nx,ny,nz);
        if(gpu_sample_request>=0){rgb[0]=rgb[1]=rgb[2]=0;return;}
    }
    if(disable_direct_cache||!direct_view_stable){td_direct_rgb(x,y,z,sect,nx,ny,nz,rgb,0);return;}
    point[0]=x;point[1]=y;point[2]=z;point[3]=nx;point[4]=ny;point[5]=nz;
    for(i=0;i<6;i++){word.d=point[i];hash=(hash^word.bits[0])*16777619UL;hash=(hash^word.bits[1])*16777619UL;}
    hash^=(unsigned long)sect*2654435761UL;hash^=hash>>16;hash&=TD_DIRECT_CACHE-1;bucket=direct_samples[hash];
    for(i=0;i<4;i++){
        TDDirectSample *p=&bucket[i];
        if(p->geometry!=geometry_generation)entry=p;
        if(p->geometry==geometry_generation&&p->radiance==sector_radiance[sect]&&p->sector==sect&&!memcmp(p->point,point,sizeof(point))){
            if(verify_field){td_direct_rgb(x,y,z,sect,nx,ny,nz,value,0);for(j=0;j<3;j++)if(p->rgb[j]!=value[j]){fputs("Direct radiance cache mismatch\n",stderr);exit(3);}}
            memcpy(rgb,p->rgb,sizeof(p->rgb));return;
        }
    }
    if(!entry)entry=&bucket[(direct_victim[hash]++)&3];
    td_direct_rgb(x,y,z,sect,nx,ny,nz,rgb,0);
    memcpy(entry->point,point,sizeof(point));memcpy(entry->rgb,rgb,sizeof(entry->rgb));
    entry->geometry=geometry_generation;entry->radiance=sector_radiance[sect];entry->sector=sect;
}
#ifdef TD_LIGHTING_MODERN
#include "level_bake.inc"
#endif
static int td_irradiance_node(long x,long y,long z,short sect,double nx,double ny,double nz,double *rgb)
{
    long ix=td_trunc(nx*65536),iy=td_trunc(ny*65536),iz=td_trunc(nz*65536),cz,fz;unsigned long hash;TDIrradiance *p;double value[3];int i;
#ifdef TD_LIGHTING_MODERN
    TDIrradiance *baked=td_bake_slot(x,y,z,sect,ix,iy,iz,0);
    if(baked&&baked->geometry==sector_geometry_stamp[sect]&&baked->radiance==sector_radiance[sect]){
        int valid=baked->valid;double saved[3];for(i=0;i<3;i++)saved[i]=baked->rgb[i];
        if(level_bake_verify){
            level_bake_bypass=1;i=td_irradiance_node(x,y,z,sect,nx,ny,nz,rgb);level_bake_bypass=0;level_bake_audits++;
            if(i!=valid||memcmp(saved,rgb,sizeof(saved))){fputs("Level baked RGB mismatch\n",stderr);exit(3);}
        }
        for(i=0;i<3;i++)rgb[i]=saved[i];level_bake_hits++;return valid;
    }
#endif
    hash=(unsigned long)x*73856093UL^(unsigned long)y*19349663UL^(unsigned long)z*83492791UL^(unsigned long)sect*2654435761UL;
    hash^=(unsigned long)ix*2246822519UL^(unsigned long)iy*3266489917UL^(unsigned long)iz;hash^=hash>>16;hash*=0x7feb352dUL;hash^=hash>>15;p=&irradiance_nodes[hash&(TD_IRRADIANCE_CACHE-1)];
    if(p->geometry==sector_geometry_stamp[sect]&&p->radiance==sector_radiance[sect]&&p->sector==sect&&p->x==x&&p->y==y&&p->z==z&&p->nx==ix&&p->ny==iy&&p->nz==iz){
        if(verify_field&&p->valid){
            getzsofslope(sect,x,y,&cz,&fz);
            if(nz)z=nz<0?fz-16:cz+16;else z=max(cz+16,min(z,fz-16));
            td_direct_rgb(x,y,z,sect,nx,ny,nz,value,0);
            for(i=0;i<3;i++)if(fabs(p->rgb[i]-value[i])>0.0001){fputs("Irradiance cache verification failed\n",stderr);exit(3);}
        }
        for(i=0;i<3;i++)rgb[i]=p->rgb[i];
#ifdef TD_LIGHTING_MODERN
        td_bake_record(p);
#endif
        return p->valid;
    }
    p->geometry=sector_geometry_stamp[sect];p->radiance=sector_radiance[sect];p->sector=sect;p->x=x;p->y=y;p->z=z;p->nx=ix;p->ny=iy;p->nz=iz;
    p->valid=inside(x,y,sect)==1;value[0]=value[1]=value[2]=0;
    if(p->valid){getzsofslope(sect,x,y,&cz,&fz);if(fz-cz<32)p->valid=0;else{
        if(nz)z=nz<0?fz-16:cz+16;else z=max(cz+16,min(z,fz-16));
        td_direct_rgb(x,y,z,sect,nx,ny,nz,value,1);
    }}
    for(i=0;i<3;i++)rgb[i]=p->rgb[i]=(float)value[i];
#ifdef TD_LIGHTING_MODERN
    td_bake_record(p);
#endif
    return p->valid;
}
static int td_sample_light(double x,double y,double z,short sect,double nx,double ny,double nz)
{
    long gx,gy,gz,xx,yy,zz;int i,j,count=8,wall_axis=0;double fx,fy,fz,w,weights=0,rgb[3],wx=0,wy=0,u,u0=0,ratio;walltype *a=NULL,*b;
#ifdef TD_LIGHTING_MODERN
    __m128d quad_xy=_mm_setzero_pd();int packed_quad=0;double reference_rgb[3]={0,0,0};
#endif
    td_flashlight_audit();
    /* The sector stamp covers its bounds plus every candidate emitter.
       Screen-space samples can project outside that rectangle at clipped edges;
       retain global invalidation for those points. */
    sampled_bounded=sect>=0&&sect<numsectors&&x>=sector_bounds[sect][0]&&x<=sector_bounds[sect][2]&&y>=sector_bounds[sect][1]&&y<=sector_bounds[sect][3];
    gpu_sample_request=-1;
    sampled_rgb[0]=sampled_rgb[1]=sampled_rgb[2]=0;if(test_ambient_only||sect<0||sect>=numsectors)return 0;
    if(td_flashlight_active()){
        if(nz&&!td_static_surface_lights(sect,nz>0))goto done;
        if(!nz&&(nx||ny)&&!td_static_wall_lights(td_render_wall,sect))goto done;
    }
    if(!td_sector_lights(sect)&&!sector_portal_count[sect])goto done;
    if(exact_field){td_direct_rgb(x,y,z,sect,nx,ny,nz,sampled_rgb,0);goto done;}
    gx=gy=gz=0;fx=fy=fz=0;
    if(nz||!((nx||ny)&&td_render_wall>=0&&td_render_wall<numwalls)){
        gx=td_floor_grid(x/128.0)*128;gy=td_floor_grid(y/128.0)*128;
        fx=(x-gx)/128.0;fy=(y-gy)/128.0;
    }
    if(!nz){gz=td_floor_grid(z/2048.0)*2048;fz=(z-gz)/2048.0;}
    if(nz&&!td_reference_lighting){
        unsigned long hash=(unsigned long)gx*73856093UL^(unsigned long)gy*19349663UL^(unsigned long)sect*83492791UL^(nz>0);
        TDFloorQuad *q;hash^=hash>>16;q=&floor_quads[hash&(TD_FLOOR_QUADS-1)];
        if(q->geometry!=sector_geometry_stamp[sect]||q->radiance!=sector_radiance[sect]||q->x!=gx||q->y!=gy||q->sector!=sect||q->ceiling!=(nz>0)){
            q->geometry=sector_geometry_stamp[sect];q->radiance=sector_radiance[sect];q->x=gx;q->y=gy;q->sector=sect;q->ceiling=nz>0;q->valid=0;
            for(i=0;i<4;i++)if(td_irradiance_node(gx+((i&1)?128:0),gy+((i&2)?128:0),0,sect,nx,ny,nz,rgb)){
                q->valid|=1<<i;for(j=0;j<3;j++)q->rgb[i][j]=(float)rgb[j];
            }
        }else if(verify_field){
            for(i=0;i<4;i++){
                int valid=td_irradiance_node(gx+((i&1)?128:0),gy+((i&2)?128:0),0,sect,nx,ny,nz,rgb);
                if(valid!=((q->valid>>i)&1)){fputs("Floor quad validity mismatch\n",stderr);exit(3);}
                if(valid)for(j=0;j<3;j++)if(fabs(q->rgb[i][j]-rgb[j])>0.0001){fputs("Floor quad radiance mismatch\n",stderr);exit(3);}
            }
        }
        for(i=0;i<4;i++){
            w=((i&1)?fx:1-fx)*((i&2)?fy:1-fy);if(w<0.00001||!(q->valid&(1<<i)))continue;
            weights+=w;
#ifdef TD_LIGHTING_MODERN
            if(!legacy_light_math){
                __m128d xy=_mm_cvtps_pd(_mm_loadl_pi(_mm_setzero_ps(),(const __m64 *)q->rgb[i]));
                quad_xy=_mm_add_pd(quad_xy,_mm_mul_pd(xy,_mm_set1_pd(w)));sampled_rgb[2]+=q->rgb[i][2]*w;packed_quad=1;
                if(verify_light_math)for(j=0;j<3;j++)reference_rgb[j]+=q->rgb[i][j]*w;
            }else
#endif
            for(j=0;j<3;j++)sampled_rgb[j]+=q->rgb[i][j]*w;
        }
#ifdef TD_LIGHTING_MODERN
        if(packed_quad)_mm_storeu_pd(sampled_rgb,quad_xy);
#endif
        goto interpolated;
    }
    if(nz)count=4;
    else if((nx||ny)&&td_render_wall>=0&&td_render_wall<numwalls){
        count=4;a=&wall[td_render_wall];b=&wall[a->point2];wx=b->x-a->x;wy=b->y-a->y;wall_axis=fabs(wx)>=fabs(wy)?1:2;
        u=wall_axis==1?x:y;u0=td_floor_grid(u/128.0)*128;fx=(u-u0)/128.0;
    }
    if(wall_axis&&!td_reference_lighting){
        long ix=td_trunc(nx*65536),iy=td_trunc(ny*65536);
        unsigned long hash=(unsigned long)td_render_wall*2654435761UL^(unsigned long)u0*73856093UL^(unsigned long)gz*19349663UL^(unsigned long)sect*83492791UL;
        TDWallQuad *q;hash^=hash>>16;q=&wall_quads[hash&(TD_FLOOR_QUADS-1)];
        if(q->geometry!=sector_geometry_stamp[sect]||q->radiance!=sector_radiance[sect]||q->wall!=td_render_wall||q->u!=u0||q->z!=gz||q->sector!=sect||q->nx!=ix||q->ny!=iy){
            q->geometry=sector_geometry_stamp[sect];q->radiance=sector_radiance[sect];q->wall=td_render_wall;q->u=u0;q->z=gz;q->sector=sect;q->nx=ix;q->ny=iy;q->valid=0;
            for(i=0;i<4;i++){
                u=u0+((i&1)?128:0);ratio=wall_axis==1?(u-a->x)/wx:(u-a->y)/wy;ratio=max(0,min(1,ratio));
                xx=td_trunc(a->x+ratio*wx+nx*2);yy=td_trunc(a->y+ratio*wy+ny*2);zz=gz+((i&2)?2048:0);
                if(td_irradiance_node(xx,yy,zz,sect,nx,ny,0,rgb)){q->valid|=1<<i;for(j=0;j<3;j++)q->rgb[i][j]=(float)rgb[j];}
            }
        }else if(verify_field){
            for(i=0;i<4;i++){
                int valid;
                u=u0+((i&1)?128:0);ratio=wall_axis==1?(u-a->x)/wx:(u-a->y)/wy;ratio=max(0,min(1,ratio));
                xx=td_trunc(a->x+ratio*wx+nx*2);yy=td_trunc(a->y+ratio*wy+ny*2);zz=gz+((i&2)?2048:0);
                valid=td_irradiance_node(xx,yy,zz,sect,nx,ny,0,rgb);
                if(valid!=((q->valid>>i)&1)){fputs("Wall quad validity mismatch\n",stderr);exit(3);}
                if(valid)for(j=0;j<3;j++)if(fabs(q->rgb[i][j]-rgb[j])>0.0001){fputs("Wall quad radiance mismatch\n",stderr);exit(3);}
            }
        }
        for(i=0;i<4;i++){
            w=((i&1)?fx:1-fx)*((i&2)?fz:1-fz);if(w<0.00001||!(q->valid&(1<<i)))continue;
            weights+=w;
#ifdef TD_LIGHTING_MODERN
            if(!legacy_light_math){
                __m128d xy=_mm_cvtps_pd(_mm_loadl_pi(_mm_setzero_ps(),(const __m64 *)q->rgb[i]));
                quad_xy=_mm_add_pd(quad_xy,_mm_mul_pd(xy,_mm_set1_pd(w)));sampled_rgb[2]+=q->rgb[i][2]*w;packed_quad=1;
                if(verify_light_math)for(j=0;j<3;j++)reference_rgb[j]+=q->rgb[i][j]*w;
            }else
#endif
            for(j=0;j<3;j++)sampled_rgb[j]+=q->rgb[i][j]*w;
        }
#ifdef TD_LIGHTING_MODERN
        if(packed_quad)_mm_storeu_pd(sampled_rgb,quad_xy);
#endif
        goto interpolated;
    }
    for(i=0;i<count;i++){
        if(wall_axis){
            u=u0+((i&1)?128:0);ratio=wall_axis==1?(u-a->x)/wx:(u-a->y)/wy;ratio=max(0,min(1,ratio));
            xx=td_trunc(a->x+ratio*wx+nx*2);yy=td_trunc(a->y+ratio*wy+ny*2);zz=gz+((i&2)?2048:0);
            w=((i&1)?fx:1-fx)*((i&2)?fz:1-fz);
        }else{
            xx=gx+((i&1)?128:0);yy=gy+((i&2)?128:0);zz=nz?0:gz+((i&4)?2048:0);
            w=((i&1)?fx:1-fx)*((i&2)?fy:1-fy);if(!nz)w*=((i&4)?fz:1-fz);
        }
        if(w<0.00001)continue;
        if(td_irradiance_node(xx,yy,zz,sect,nx,ny,nz,rgb)){weights+=w;for(j=0;j<3;j++)sampled_rgb[j]+=rgb[j]*w;}
    }
interpolated:
    if(weights>0.00001){
#ifdef TD_LIGHTING_MODERN
        if(verify_light_math){if(!packed_quad)memcpy(reference_rgb,sampled_rgb,sizeof(reference_rgb));for(j=0;j<3;j++)reference_rgb[j]/=weights;}
        if(!legacy_light_math&&weights==1.0){if(td_verifying)unit_weight_hits++;}
        else if(!legacy_light_math){_mm_storeu_pd(sampled_rgb,_mm_div_pd(_mm_loadu_pd(sampled_rgb),_mm_set1_pd(weights)));sampled_rgb[2]/=weights;}
        else for(j=0;j<3;j++)sampled_rgb[j]/=weights;
        if(verify_light_math){light_math_audits++;if(memcmp(reference_rgb,sampled_rgb,sizeof(reference_rgb))){fputs("Exact light interpolation math mismatch\n",stderr);exit(3);}}
#else
        for(j=0;j<3;j++)sampled_rgb[j]/=weights;
#endif
    }else td_direct_cached(x,y,z,sect,nx,ny,nz,sampled_rgb);
done:
    td_flashlight_sample(x,y,z,sect,nx,ny,nz);
    return min(31,td_floor_grid(max(sampled_rgb[0],max(sampled_rgb[1],sampled_rgb[2]))+0.5));
}
int td_light_steps(double x,double y,double z,short sect){return td_sample_light(x,y,z,sect,0,0,0);}
/* A palette row blends unlit and lit material colors channel by channel.
   Keeping the result in Duke's own palette retains its stepped, painted look. */
long td_color_lookup(long pal,long ambient,long lit)
{
    static TDColorRow *last_row;
    int i,r,g,b,qr,qg,qb,base,bright,value[3],ch,index,excess,wash,material;
    double peak;unsigned long key,hash;TDColorRow *cache;unsigned char *lookup;
    ambient=max(0,min(numpalookups-1,ambient));lit=max(0,min(numpalookups-1,lit));
    lookup=(unsigned char *)palookup[pal];if(!lookup)lookup=(unsigned char *)palookup[0];
    peak=max(sampled_rgb[0],max(sampled_rgb[1],sampled_rgb[2]));
    if(!td_lights_active()||peak<(test_old_bleed?0.5:0.05))return (long)(lookup+(lit<<8));
    /* Visible illumination is added to dark material, rather than multiplied
       by an editor-painted shadow. Zero/occluded light keeps its original row. */
    if(authored_light_enabled&&!test_old_bleed)lit=min(lit,max(0,31-td_trunc(peak*2.0+0.5)));
    if(!td_color_lighting||(!td_reference_lighting&&sampled_rgb[0]>=peak*0.93&&sampled_rgb[1]>=peak*0.93&&sampled_rgb[2]>=peak*0.93))qr=qg=qb=7;
    else {
        qr=!legacy_light_math&&sampled_rgb[0]==peak?7:max(0,td_trunc(sampled_rgb[0]*7.0/peak+0.5));
        qg=!legacy_light_math&&sampled_rgb[1]==peak?7:max(0,td_trunc(sampled_rgb[1]*7.0/peak+0.5));
        qb=!legacy_light_math&&sampled_rgb[2]==peak?7:max(0,td_trunc(sampled_rgb[2]*7.0/peak+0.5));
        if(verify_light_math&&(qr!=max(0,td_trunc(sampled_rgb[0]*7.0/peak+0.5))||qg!=max(0,td_trunc(sampled_rgb[1]*7.0/peak+0.5))||qb!=max(0,td_trunc(sampled_rgb[2]*7.0/peak+0.5)))){fputs("Exact light color math mismatch\n",stderr);exit(3);}
    }
    excess=max(0,min(31,td_trunc(peak+0.5)-ambient));
    /* Preserve the original material-color wash and quantization. */
    wash=0;
    if(!test_old_bleed&&td_color_lighting&&td_color_bleed>0)
        wash=(min(15,td_trunc(peak*td_color_bleed/40.0+0.5))*(7-min(qr,min(qg,qb)))+3)/7;
    if(!wash&&!excess&&lit==ambient)return (long)(lookup+(lit<<8));
    if(qr==7&&qg==7&&qb==7&&!excess)return (long)(lookup+(lit<<8));
    if(!color_ready) {
        for(r=0;r<32;r++)for(g=0;g<32;g++)for(b=0;b<32;b++)
            nearest_rgb[(r<<10)|(g<<5)|b]=(unsigned char)getclosestcol((r*63+15)/31,(g*63+15)/31,(b*63+15)/31);
        color_ready=1;puts("Colored lighting palette lookup ready");
    }
    key=(unsigned long)ambient|((unsigned long)lit<<6)|((unsigned long)qr<<12)|((unsigned long)qg<<15)|((unsigned long)qb<<18)|((unsigned long)excess<<21)|1UL<<27|((unsigned long)wash<<28);
    if(last_row&&last_row->key==key&&last_row->palette_ptr==lookup){td_color_cache_hits++;return (long)last_row->row;}
    /* Fold high color/intensity bits down before indexing. A low-bit-only hash
       made different colors continually overwrite the same shade pair. */
    hash=key^((unsigned long)lookup>>4);hash^=hash>>16;hash*=0x7feb352dUL;hash^=hash>>15;hash*=0x846ca68bUL;hash^=hash>>16;
    cache=&color_rows[hash&(TD_COLOR_CACHE-1)];
    if(cache->key==key&&cache->palette_ptr==lookup){last_row=cache;td_color_cache_hits++;return (long)cache->row;}
    td_color_cache_misses++;
    for(i=0;i<256;i++) {
        base=lookup[(ambient<<8)+i]*3;bright=lookup[(lit<<8)+i]*3;
        for(ch=0;ch<3;ch++) {
            index=ch==0?qr:(ch==1?qg:qb);
            value[ch]=(unsigned char)palette[base+ch]+(((unsigned char)palette[bright+ch]-(unsigned char)palette[base+ch])*index+3)/7;
            value[ch]+=(unsigned char)palette[bright+ch]*excess*index/(32*7);
            if(!test_old_bleed&&(qr!=7||qg!=7||qb!=7))value[ch]-=(unsigned char)palette[base+ch]*(7-index)*min(excess*2,20)/(96*7);
        }
        if(wash){
            material=min(63,max(value[0],max(value[1],value[2])));
            for(ch=0;ch<3;ch++){
                index=ch==0?qr:(ch==1?qg:qb);
                value[ch]=(value[ch]*(15-wash)+(material*index*wash+3)/7+7)/15;
            }
        }
        for(ch=0;ch<3;ch++)value[ch]=max(0,min(31,(value[ch]*31+31)/63));
        cache->row[i]=nearest_rgb[(value[0]<<10)|(value[1]<<5)|value[2]];
    }
    cache->key=key;cache->palette_ptr=lookup;last_row=cache;return (long)cache->row;
}
long td_sprite_color_palette(long pal,long ambient,long lit)
{
    long row,difference=ambient-lit;double peak;
    peak=max(sampled_rgb[0],max(sampled_rgb[1],sampled_rgb[2]));
    if(!td_lights_active()||ambient<0||difference<=0||peak<0.01||pal==255)return pal;
    if(!sprite_palette&&palookup[255])return pal;
    if(!sprite_palette){sprite_palette=(unsigned char *)malloc(numpalookups<<8);if(!sprite_palette)return pal;palookup[255]=(char *)sprite_palette;}
    for(row=0;row<numpalookups;row++)memcpy(sprite_palette+(row<<8),(void *)td_color_lookup(pal,row,max(0,row-difference)),256);
    {extern long globalshade;globalshade=ambient;}
    return 255;
}
static int td_ray(long sx,double *rx,double *ry)
{
    static unsigned long generation[MAXXDIM];static double rays[MAXXDIM][2];
    double c,s,horizontal;
    if(!td_reference_lighting&&sx>=0&&sx<MAXXDIM&&generation[sx]==wall_generation){*rx=rays[sx][0];*ry=rays[sx][1];return 0;}
    c=sintable[(globalang+512)&2047]/16384.0;s=sintable[globalang&2047]/16384.0;
    horizontal=(sx-halfxdimen)/(double)halfxdimen*viewingrange/65536.0;
    *rx=c-s*horizontal;*ry=s+c*horizontal;
    if(!td_reference_lighting&&sx>=0&&sx<MAXXDIM){generation[sx]=wall_generation;rays[sx][0]=*rx;rays[sx][1]=*ry;}
    return 0;
}
static int td_wall_light_sample(long sx,long sy)
{
    typedef struct {unsigned long generation;long wall,x;double t,wx,wy,nx,ny;} TDProjection;
    static TDProjection projections[4096];TDProjection *p;unsigned long hash;
    walltype *a,*b;double rx,ry,wx,wy,den,t,x,y,z,nx,ny,length;
    if(!td_lights_active()||td_render_wall<0||td_render_wall>=numwalls)return 0;
    hash=((unsigned long)td_render_wall*2654435761UL+(unsigned long)sx*32771UL)&4095;p=&projections[hash];
    if(!td_reference_lighting&&p->generation==wall_generation&&p->wall==td_render_wall&&p->x==sx){
        t=p->t;x=p->wx;y=p->wy;nx=p->nx;ny=p->ny;goto projected;
    }
    a=&wall[td_render_wall];b=&wall[a->point2];td_ray(sx,&rx,&ry);wx=b->x-a->x;wy=b->y-a->y;
    den=rx*wy-ry*wx;if(fabs(den)<0.00001)return 0;
    t=((a->x-globalposx)*wy-(a->y-globalposy)*wx)/den;if(t<=0)return 0;
    x=globalposx+rx*(t-0.25);y=globalposy+ry*(t-0.25);
    length=sqrt(wx*wx+wy*wy);if(length<1)return 0;nx=-wy/length;ny=wx/length;
    if((globalposx-x)*nx+(globalposy-y)*ny<0){nx=-nx;ny=-ny;}
    if(!td_reference_lighting){p->generation=wall_generation;p->wall=td_render_wall;p->x=sx;p->t=t;p->wx=x;p->wy=y;p->nx=nx;p->ny=ny;}
projected:
    z=globalposz+(sy-globalhoriz)*t*(viewingrange/65536.0)*8192.0/xdimenscale;
    return td_sample_light(x,y,z,(short)td_render_sector,nx,ny,0);
}
static unsigned long td_sample_view(void)
{
    static unsigned long checked_view,view=1;static long previous[9];long camera[9];
    if(checked_view!=wall_generation){
        camera[0]=globalposx;camera[1]=globalposy;camera[2]=globalposz;camera[3]=globalang;camera[4]=globalhoriz;
        camera[5]=xdimenscale;camera[6]=halfxdimen;camera[7]=viewingrange;camera[8]=test_old_bleed+gpu_light_stage*2+td_flashlight_active()*16;
        direct_view_stable=!memcmp(camera,previous,sizeof(camera));
        if(gpu_light_stage==1||verify_field||disable_direct_cache||td_reference_lighting||memcmp(camera,previous,sizeof(camera))){
            memcpy(previous,camera,sizeof(camera));if(!++view){memset(wall_samples,0,sizeof(wall_samples));view=1;}
        }
        checked_view=wall_generation;
    }
    return view;
}
/* Four adjacent opaque columns request the exact same receiver coordinates.
   Keep their recent rows in a small front cache. The original sampler remains
   authoritative for misses, other views, GPU collection and audit mode. */
typedef struct {unsigned long generation;short steps;double rgb[3];} TDWallFront;
static TDWallFront wall_front[MAXYDIM];
static long wall_front_key[6];
static unsigned long wall_front_generation=1,wall_front_hits,wall_front_misses,wall_front_audits;
static int wall_front_disabled=-1,verify_wall_front,wall_front_active;
static unsigned long wall_front_palette_hits;
static void td_wall_front_begin(long sx)
{
    long key[6];
    if(wall_front_disabled<0){wall_front_disabled=td_verifying&&getenv("TUINDUKE_TEST_NO_WALL_FRONT")!=NULL;verify_wall_front=td_verifying&&getenv("TUINDUKE_VERIFY_WALL_FRONT")!=NULL;}
    wall_front_active=!wall_front_disabled&&!gpu_light_stage;
    if(!wall_front_active)return;
    td_sample_view();td_sector_lights(td_render_sector);
    key[0]=wall_generation;key[1]=td_render_wall;key[2]=td_render_sector;key[3]=sx>>2;key[4]=geometry_generation;key[5]=light_generation;
    if(memcmp(key,wall_front_key,sizeof(key))){memcpy(wall_front_key,key,sizeof(key));if(!++wall_front_generation){memset(wall_front,0,sizeof(wall_front));wall_front_generation=1;}}
}
int td_wall_light(long sx,long sy)
{
    static TDWallSample column_samples[MAXYDIM];static int column_requests[MAXYDIM];static unsigned long column_generation=1;static long column_key[6];
    unsigned long view,hash,sample_generation;TDWallSample *cache;int x=(int)(sx>>2),steps,fast,front_hit=0;
    TDWallFront *front=NULL;
    if(!wall_front_disabled&&!gpu_light_stage&&sy>=0&&sy<MAXYDIM&&wall_front_key[0]==wall_generation&&wall_front_key[1]==td_render_wall&&wall_front_key[2]==td_render_sector&&wall_front_key[3]==x&&wall_front_key[4]==geometry_generation&&wall_front_key[5]==light_generation){
        front=&wall_front[sy];front_hit=front->generation==wall_front_generation;
        if(front_hit&&!verify_wall_front&&!verify_screen_samples&&!verify_field){memcpy(sampled_rgb,front->rgb,sizeof(sampled_rgb));gpu_sample_request=-1;wall_front_hits++;return front->steps;}
    }
    view=td_sample_view();
    td_sector_lights(td_render_sector);
    fast=gpu_light_stage==1&&sy>=0&&sy<MAXYDIM;
    if(fast){
        long key[6];key[0]=view;key[1]=td_render_wall;key[2]=td_render_sector;key[3]=x;key[4]=geometry_generation;key[5]=sector_radiance[td_render_sector];
        if(memcmp(key,column_key,sizeof(key))){memcpy(column_key,key,sizeof(key));if(!++column_generation){memset(column_samples,0,sizeof(column_samples));column_generation=1;}}
        cache=&column_samples[sy];sample_generation=column_generation;
        if(cache->generation==sample_generation)goto cached;
    }else{
        hash=((unsigned long)td_render_wall*2654435761UL+(unsigned long)x*32771UL+(unsigned long)sy*83UL)&(TD_WALL_CACHE-1);
        cache=&wall_samples[hash];sample_generation=view;
        if(cache->generation==view&&cache->geometry==((cache->bounded&&!global_screen_geometry)?sector_geometry_stamp[td_render_sector]:geometry_generation)&&cache->radiance==sector_radiance[td_render_sector]&&cache->sector==td_render_sector&&cache->wall==td_render_wall&&cache->x==x&&cache->y==sy)goto cached;
    }
    sampled_rgb[0]=sampled_rgb[1]=sampled_rgb[2]=0;gpu_sample_request=-1;sampled_bounded=0;
    steps=td_wall_light_sample(min((x<<2)+2,halfxdimen*2-1),sy);
    cache->generation=sample_generation;cache->bounded=sampled_bounded&&!fast;cache->geometry=(cache->bounded&&!global_screen_geometry)?sector_geometry_stamp[td_render_sector]:geometry_generation;cache->radiance=sector_radiance[td_render_sector];cache->sector=(short)td_render_sector;cache->wall=(short)td_render_wall;cache->x=(short)x;cache->y=(short)sy;cache->steps=(short)steps;
    cache->rgb[0]=sampled_rgb[0];cache->rgb[1]=sampled_rgb[1];cache->rgb[2]=sampled_rgb[2];if(fast&&gpu_light_stage==1)column_requests[sy]=gpu_sample_request;
    goto expression;
cached:
    if(td_verifying&&!fast&&cache->bounded&&!global_screen_geometry&&cache->geometry!=geometry_generation)wall_local_hits++;
    if(verify_screen_samples&&!fast){
        int ch;sampled_rgb[0]=sampled_rgb[1]=sampled_rgb[2]=0;gpu_sample_request=-1;sampled_bounded=0;
        steps=td_wall_light_sample(min((x<<2)+2,halfxdimen*2-1),sy);screen_audits++;
        if(steps!=cache->steps){fputs("Screen wall shade cache mismatch\n",stderr);exit(3);}
        for(ch=0;ch<3;ch++)if(fabs(sampled_rgb[ch]-cache->rgb[ch])>0.00000001){fprintf(stderr,"Screen wall RGB cache mismatch sector=%ld wall=%ld pixel=%ld,%ld\n",td_render_sector,td_render_wall,sx,sy);exit(3);}
    }
    sampled_rgb[0]=cache->rgb[0];sampled_rgb[1]=cache->rgb[1];sampled_rgb[2]=cache->rgb[2];gpu_sample_request=gpu_light_stage==1&&fast?column_requests[sy]:-1;
expression:
    if(gpu_light_stage==1){
        gpu_sample_a=gpu_sample_request;gpu_sample_b=-1;gpu_sample_mix=0;
        if(gpu_sample_request>=0){memcpy(gpu_sample_rgb_a,sampled_rgb,sizeof(sampled_rgb));memset(gpu_sample_rgb_b,0,sizeof(gpu_sample_rgb_b));}
    }
    if(front){
        if(front_hit&&verify_wall_front){wall_front_audits++;if(front->steps!=cache->steps||memcmp(front->rgb,sampled_rgb,sizeof(sampled_rgb))){fputs("Wall front cache mismatch\n",stderr);exit(3);}}
        front->generation=wall_front_generation;front->steps=cache->steps;memcpy(front->rgb,sampled_rgb,sizeof(sampled_rgb));if(front_hit)wall_front_hits++;else wall_front_misses++;
    }
    return cache->steps;
}
/* Neighboring columns share the original four-column lighting sample. Cache
   resolved rows for those exact coordinates; verify palette-cache ownership. */
typedef struct {unsigned long generation,key;TDColorRow *owner;unsigned char *row,*palette_ptr;long shade;double rgb[3];} TDWallPalette;
static TDWallPalette wall_palette_rows[MAXYDIM];
static unsigned long wall_palette_generation=1;
static long wall_palette_context[8];
static int legacy_wall_palette=-1,verify_wall_palette;
static void td_wall_palette_begin(long sx,long pal,long ambient,long base_shade)
{
    long context[8];td_wall_front_begin(sx);
    if(legacy_wall_palette<0){legacy_wall_palette=td_verifying&&getenv("TUINDUKE_TEST_LEGACY_WALL_PALETTE")!=NULL;verify_wall_palette=td_verifying&&getenv("TUINDUKE_VERIFY_WALL_PALETTE")!=NULL;}
    context[0]=wall_generation;context[1]=td_render_wall;context[2]=td_render_sector;context[3]=sx>>2;
    context[4]=pal;context[5]=ambient;context[6]=base_shade;context[7]=(long)palookup[pal];
    if(memcmp(context,wall_palette_context,sizeof(context))){
        memcpy(wall_palette_context,context,sizeof(context));
        if(!++wall_palette_generation){memset(wall_palette_rows,0,sizeof(wall_palette_rows));wall_palette_generation=1;}
    }
}
static unsigned char *td_wall_palette(long sx,long sy)
{
    TDWallPalette *entry=(unsigned long)sy<MAXYDIM?&wall_palette_rows[sy]:NULL;
    unsigned char *row;long light,shade;
    if(wall_front_active&&!gpu_light_stage&&!legacy_wall_palette&&!verify_screen_samples&&!verify_field&&entry&&entry->generation==wall_palette_generation&&
       (!entry->owner||(entry->owner->key==entry->key&&entry->owner->palette_ptr==entry->palette_ptr))){
        /* Begin() fixes receiver, palette and view for the entire column.
           Restore the sampler outputs as well as the cached palette row. */
        memcpy(sampled_rgb,entry->rgb,sizeof(sampled_rgb));gpu_sample_request=-1;
        if(verify_wall_front){
            int disabled=wall_front_disabled;wall_front_disabled=1;light=td_wall_light(sx,sy);wall_front_disabled=disabled;wall_front_audits++;
            shade=min(max(wall_palette_context[6]-light,0),numpalookups-1);
            if(shade!=entry->shade||memcmp(sampled_rgb,entry->rgb,sizeof(sampled_rgb))){fputs("Wall front palette RGB mismatch\n",stderr);exit(3);}
        }
        if(verify_wall_palette||verify_wall_front){
            unsigned char before[256];memcpy(before,entry->row,256);row=(unsigned char *)td_color_lookup(wall_palette_context[4],wall_palette_context[5],entry->shade);
            if(memcmp(before,row,256)){fputs("Wall front palette row mismatch\n",stderr);exit(3);}
        }
        wall_front_palette_hits++;return entry->row;
    }
    light=td_wall_light(sx,sy);shade=min(max(wall_palette_context[6]-light,0),numpalookups-1);
    /* Keep the original sampler call and all its state transitions. Only the
       deterministic palette conversion is reused. */
    if(!legacy_wall_palette&&entry&&entry->generation==wall_palette_generation&&entry->shade==shade&&
       entry->rgb[0]==sampled_rgb[0]&&entry->rgb[1]==sampled_rgb[1]&&entry->rgb[2]==sampled_rgb[2]&&
       (!entry->owner||(entry->owner->key==entry->key&&entry->owner->palette_ptr==entry->palette_ptr))){
        if(verify_wall_palette){
            unsigned char before[256];memcpy(before,entry->row,256);
            row=(unsigned char *)td_color_lookup(wall_palette_context[4],wall_palette_context[5],shade);
            if(memcmp(before,row,256)){fprintf(stderr,"Wall palette mismatch wall=%ld sector=%ld pixel=%ld,%ld\n",td_render_wall,td_render_sector,sx,sy);exit(3);}
        }
        return entry->row;
    }
    row=(unsigned char *)td_color_lookup(wall_palette_context[4],wall_palette_context[5],shade);
    if(entry){
        entry->generation=wall_palette_generation;entry->row=row;entry->owner=NULL;entry->shade=shade;memcpy(entry->rgb,sampled_rgb,sizeof(sampled_rgb));
        if(row>=(unsigned char *)color_rows&&row<(unsigned char *)(color_rows+TD_COLOR_CACHE)){
            entry->owner=&color_rows[(row-(unsigned char *)color_rows)/sizeof(TDColorRow)];
            entry->key=entry->owner->key;entry->palette_ptr=entry->owner->palette_ptr;
        }
    }
    return row;
}
static int td_flat_light_sample(long sx,long sy)
{
    double rx,ry,dz,t,z;
    if(!td_lights_active()||td_render_sector<0||td_render_sector>=numsectors)return 0;
    if(sy==globalhoriz&&!((td_render_ceiling?sector[td_render_sector].ceilingstat:sector[td_render_sector].floorstat)&2))return 0;
    z=td_render_ceiling?sector[td_render_sector].ceilingz:sector[td_render_sector].floorz;
    dz=(sy-globalhoriz)*(viewingrange/65536.0)*8192.0/xdimenscale;
    td_ray(sx,&rx,&ry);
    if((td_render_ceiling?sector[td_render_sector].ceilingstat:sector[td_render_sector].floorstat)&2){
        sectortype *s=&sector[td_render_sector];walltype *a=&wall[s->wallptr],*b=&wall[a->point2];
        double wx=b->x-a->x,wy=b->y-a->y,length=sqrt(wx*wx+wy*wy),h=td_render_ceiling?s->ceilingheinum:s->floorheinum;
        double gx,gy,normal,nx,ny,nz=td_render_ceiling?1.0:-1.0,den;long cz,fz;
        if(length<1)return 0;gx=-wy*h/(length*256.0);gy=wx*h/(length*256.0);
        den=dz-gx*rx-gy*ry;if(fabs(den)<0.000001)return 0;
        t=(z+gx*(globalposx-a->x)+gy*(globalposy-a->y)-globalposz)/den;if(t<=0)return 0;
        nx=-nz*gx/16.0;ny=-nz*gy/16.0;normal=sqrt(nx*nx+ny*ny+1.0);nx/=normal;ny/=normal;nz/=normal;
        getzsofslope((short)td_render_sector,td_trunc(globalposx+rx*t),td_trunc(globalposy+ry*t),&cz,&fz);
        z=td_render_ceiling?cz+16:fz-16;
        return td_sample_light(globalposx+rx*t,globalposy+ry*t,z,(short)td_render_sector,nx,ny,nz);
    }
    t=(z-globalposz)/dz;if(t<=0)return 0;
    return td_sample_light(globalposx+rx*t,globalposy+ry*t,z+(td_render_ceiling?16:-16),(short)td_render_sector,0,0,td_render_ceiling?1:-1);
}
#define TD_FLAT_COLUMNS (MAXXDIM/8+2)
#define TD_FLAT_ROWS (MAXYDIM/4+3)
#define TD_FLAT_CACHE (2*TD_FLAT_COLUMNS*TD_FLAT_ROWS)
typedef struct {unsigned long generation,geometry,radiance;short sector,ceiling,bounded;double rgb[3];} TDFlatSample;
static TDFlatSample flat_samples[TD_FLAT_CACHE];
static int flat_gpu_requests[TD_FLAT_CACHE];
/* A span fixes the cache-validation context. Tags identify entries already
   validated under that context; scalar/GPU accesses invalidate their tag. */
static unsigned long flat_front_tags[TD_FLAT_CACHE],flat_front_generation=1,flat_front_hits,flat_front_misses,flat_front_audits;
static long flat_front_context[5];
static int flat_front_disabled=-1,verify_flat_front,flat_front_active;
static void td_flat_front_begin(unsigned long view)
{
    long context[5];
    if(flat_front_disabled<0){flat_front_disabled=td_verifying&&getenv("TUINDUKE_TEST_NO_FLAT_FRONT")!=NULL;verify_flat_front=td_verifying&&getenv("TUINDUKE_VERIFY_FLAT_FRONT")!=NULL;}
    flat_front_active=!flat_front_disabled&&!gpu_light_stage&&!td_reference_lighting;
    if(!flat_front_active)return;
    context[0]=view;context[1]=geometry_generation;context[2]=sector_radiance[td_render_sector];context[3]=td_render_sector;context[4]=td_render_ceiling;
    if(memcmp(context,flat_front_context,sizeof(context))){memcpy(flat_front_context,context,sizeof(context));if(!++flat_front_generation){memset(flat_front_tags,0,sizeof(flat_front_tags));flat_front_generation=1;}}
}
static TDFlatSample *td_flat_sample_cached(long sx,long sy,unsigned long view,int prepared)
{
    unsigned long hash;TDFlatSample *p;int i,regular;long sample_y=sy;
    regular=sx>=0&&sy>=0&&sx<MAXXDIM+8&&sy<MAXYDIM+8;
    hash=((td_render_ceiling?TD_FLAT_ROWS:0)+(sy>>2))*TD_FLAT_COLUMNS+(sx>>3);
    if(!regular)hash=TD_FLAT_CACHE-2+((sy>>2)&1);
    p=&flat_samples[hash];
    if(prepared&&regular&&flat_front_active&&flat_front_tags[hash]==flat_front_generation){
        if(verify_flat_front){
            flat_front_audits++;
            if(p->generation!=view||p->geometry!=((p->bounded&&!global_screen_geometry)?sector_geometry_stamp[td_render_sector]:geometry_generation)||p->radiance!=sector_radiance[td_render_sector]||p->sector!=td_render_sector||p->ceiling!=td_render_ceiling){fputs("Flat front validation mismatch\n",stderr);exit(3);}
        }
        if(!verify_screen_samples&&!verify_field){flat_front_hits++;return p;}
    }
    if(!prepared&&flat_front_active)flat_front_tags[hash]=0;
    if(!prepared){view=td_sample_view();td_sector_lights(td_render_sector);}
    if(!((td_render_ceiling?sector[td_render_sector].ceilingstat:sector[td_render_sector].floorstat)&2)){if(td_render_ceiling)sample_y=min(sample_y,globalhoriz-1);else sample_y=max(sample_y,globalhoriz+1);}
    if(regular&&p->generation==view&&p->geometry==((p->bounded&&!global_screen_geometry)?sector_geometry_stamp[td_render_sector]:geometry_generation)&&p->radiance==sector_radiance[td_render_sector]&&p->sector==td_render_sector&&p->ceiling==td_render_ceiling){
        if(td_verifying&&p->bounded&&!global_screen_geometry&&p->geometry!=geometry_generation)flat_local_hits++;
        if(verify_screen_samples&&gpu_light_stage!=1){
            gpu_sample_request=-1;sampled_rgb[0]=sampled_rgb[1]=sampled_rgb[2]=0;sampled_bounded=0;td_flat_light_sample(sx,sample_y);screen_audits++;
            for(i=0;i<3;i++)if(fabs(sampled_rgb[i]-p->rgb[i])>0.00000001){fprintf(stderr,"Screen plane RGB cache mismatch sector=%ld ceiling=%ld pixel=%ld,%ld\n",td_render_sector,td_render_ceiling,sx,sy);exit(3);}
        }
        if(prepared&&regular&&flat_front_active){flat_front_tags[hash]=flat_front_generation;flat_front_misses++;}
        return p;
    }
    gpu_sample_request=-1;sampled_rgb[0]=sampled_rgb[1]=sampled_rgb[2]=0;sampled_bounded=0;td_flat_light_sample(sx,sample_y);
    p->generation=view;p->bounded=sampled_bounded;p->geometry=(p->bounded&&!global_screen_geometry)?sector_geometry_stamp[td_render_sector]:geometry_generation;p->radiance=sector_radiance[td_render_sector];p->sector=(short)td_render_sector;p->ceiling=(short)td_render_ceiling;
    if(gpu_light_stage==1)flat_gpu_requests[hash]=gpu_sample_request;for(i=0;i<3;i++)p->rgb[i]=sampled_rgb[i];
    if(prepared&&regular&&flat_front_active){flat_front_tags[hash]=flat_front_generation;flat_front_misses++;}return p;
}
static int td_flat_light_prepared(long sx,long sy,unsigned long view,int prepared)
{
    TDFlatSample *a,*b;double f;int i;long y=sy&~3L,x=(sx&~7L)+4;
    if(!td_lights_active()){sampled_rgb[0]=sampled_rgb[1]=sampled_rgb[2]=0;return 0;}
    a=td_flat_sample_cached(x,y,view,prepared);b=td_flat_sample_cached(x,y+4,view,prepared);f=(sy-y)*0.25;
    if(gpu_light_stage==1){gpu_sample_a=flat_gpu_requests[a-flat_samples];gpu_sample_b=flat_gpu_requests[b-flat_samples];gpu_sample_mix=f;
        if(gpu_sample_a>=0||gpu_sample_b>=0){memcpy(gpu_sample_rgb_a,a->rgb,sizeof(a->rgb));memcpy(gpu_sample_rgb_b,b->rgb,sizeof(b->rgb));}}
    for(i=0;i<3;i++)sampled_rgb[i]=a->rgb[i]+(b->rgb[i]-a->rgb[i])*f;
    return min(31,td_floor_grid(max(sampled_rgb[0],max(sampled_rgb[1],sampled_rgb[2]))+0.5));
}
int td_flat_light(long sx,long sy){return td_flat_light_prepared(sx,sy,0,0);}
long td_sprite_shade(long shade,long x,long y,long z,short sect,int tile) {
    /* Reserved cosmetic blood tiles use the source's matte floor colormap.
       They are shaded once here, without additive glow or point-light gathers. */
    if(tile>=6040&&tile<=6102){sampled_rgb[0]=sampled_rgb[1]=sampled_rgb[2]=0;sprite_ambient=sect>=0&&sect<numsectors?max(0,min(31,sector[sect].floorshade)):0;return sprite_ambient;}
    /* The game marks flashes and other self-lit sprite effects with negative
       shades. Keep that sprite convention separate from authored surfaces. */
    sprite_ambient=shade<0?shade:td_ambient_shade(shade,tile,sect);return sprite_ambient-td_light_steps(x,y,z,sect);
}
long td_sprite_ambient(void){return sprite_ambient;}
long td_slope_palettes(long sx,long top,long bottom,long original,long pal)
{
    static long rows[MAXYDIM];static unsigned char colors[MAXYDIM][256];long *base=(long *)original,y,end,ambient,light,last,row;unsigned char *palette_base=(unsigned char *)palookup[pal];
    int deferred=gpu_light_stage==1;

    if(deferred){td_defer_flush();gpu_light_stage=0;td_light_view();}
    if(!td_surface_lights(td_render_sector,td_render_ceiling)||top<0||bottom>=MAXYDIM)return original+(bottom-top)*sizeof(long);
    for(y=top;y<=bottom;){
        end=min(bottom,y+7);light=td_flat_light(sx,(y+end)/2);last=-1;
        for(;y<=end;y++){
            ambient=(base[y-top]-(long)palette_base)>>8;
            if(legacy_slope_rows||ambient!=last){row=td_color_lookup(pal,ambient,max(0,ambient-light));memcpy(colors[y],(void *)row,256);row=(long)colors[y];last=ambient;}
            rows[y]=row;
        }
    }
    return (long)&rows[bottom];
}
int td_draw_slope(const TDWorldSlope *slope)
{
#ifdef TD_LIGHTING_MODERN
    if(world_running)return td_world_slope(slope);
#endif
    return 0;
}
void td_world_validate(void *nodes,int count)
{
#ifdef TD_LIGHTING_MODERN
    td_world_validate_impl(nodes,count);
#endif
}
void td_world_exact(void *records,int count)
{
#ifdef TD_LIGHTING_MODERN
    td_world_exact_impl(records,count);
#endif
}
void td_world_nodes(void *nodes,int count)
{
#ifdef TD_LIGHTING_MODERN
    td_world_nodes_impl(nodes,count);
#endif
}
int td_world_begin(long frame,int pitch,int width,int height)
{
#ifdef TD_LIGHTING_MODERN
    return td_world_begin_impl(frame,pitch,width,height);
#else
    return 0;
#endif
}
int td_world_active(void){return world_running;}
void td_world_end(void)
{
#ifdef TD_LIGHTING_MODERN
    td_world_flush();world_running=0;
#endif
}
void td_world_capture(long dest,int stride,int count,int sampled)
{
#ifdef TD_LIGHTING_MODERN
    td_world_capture_impl(dest,stride,count,sampled);
#endif
}
int td_light_batch_begin(long x,long y,long z,long angle,long horizon,long sect,long width,long height)
{
#ifdef TD_LIGHTING_MODERN
    static int configured;int enabled=tdms_gpu_light_mode(),moving;long camera[5];TDLightHistory *history;
    if(world_running)return 0;
    if(!configured){gpu_audit=td_verifying&&getenv("TUINDUKE_VERIFY_GPU_LIGHTS")!=NULL;configured=1;}
    light_history_current=((unsigned long)sect)&63;history=&light_history[light_history_current];
    if(history->sector!=sect||history->width!=width||history->height!=height){memset(history,0,sizeof(*history));history->sector=sect;history->width=width;history->height=height;}
    camera[0]=x;camera[1]=y;camera[2]=z;camera[3]=angle;camera[4]=horizon;
    moving=history->valid&&(history->geometry!=geometry_generation||memcmp(camera,history->camera,sizeof(camera)));history->geometry=geometry_generation;memcpy(history->camera,camera,sizeof(camera));history->valid=1;
    light_history_dynamic=moving;
    light_world_start=tdms_time_ms();light_cpu_points=light_gpu_points=0;light_history_gpu=0;
    if(history->cooldown>0)history->cooldown--;
    if(!enabled||gpu_disabled||gpu_light_stage||!td_lights_active()||td_flashlight_active()||exact_field||disable_visibility_cache||width<320||height<200)return 0;
    if(enabled==2&&(!moving||history->points<4096||(history->gpu_ms>0&&history->gpu_ms>=history->cpu_ms*0.95&&history->cooldown>0)))return 0;
    if(!tdms_gpu_light_available()){gpu_disabled=1;return 0;}
    /* One-time program setup is not the steady rendering cost used by Auto. */
    light_world_start=tdms_time_ms();
    light_history_gpu=1;gpu_phase_start=tdms_time_ms();defer_run_count=defer_expression_count=defer_pixel_count=0;gpu_request_count=0;gpu_light_stage=1;return 1;
#else
    return 0;
#endif
}
#ifdef TD_LIGHTING_MODERN
static int td_gpu_scene(int witnesses)
{
    int i,j,sect,n,count=numsectors;long *p;TDSource *e;
    if(gpu_geometry!=geometry_generation){
        memset(gpu_sectors,0,sizeof(gpu_sectors));memset(gpu_walls,0,sizeof(gpu_walls));
        for(i=0;i<numsectors;i++){
            sectortype *s=&sector[i];walltype *a=&wall[s->wallptr],*b=&wall[a->point2];p=gpu_sectors[i];
            p[0]=s->ceilingz;p[1]=s->floorz;p[2]=s->ceilingheinum;p[3]=s->floorheinum;
            p[4]=s->wallptr;p[5]=s->wallnum;p[6]=s->ceilingstat;p[7]=s->floorstat;
            p[8]=a->x;p[9]=a->y;p[10]=b->x-a->x;p[11]=b->y-a->y;
            if((s->ceilingstat|s->floorstat)&2)p[12]=tdms_slope_denominator((short)i);
        }
        for(i=0;i<numwalls;i++){walltype *w=&wall[i];p=gpu_walls[i];p[0]=w->x;p[1]=w->y;p[2]=w->point2;p[3]=w->nextsector;p[4]=w->cstat;}
        gpu_geometry=geometry_generation;
    }
    memset(gpu_sources,0,sizeof(gpu_sources));
    for(i=0;i<source_count;i++){
        double *p=gpu_sources[i];e=&sources[i];p[0]=e->x;p[1]=e->y;p[2]=e->z;p[3]=e->radius;
        p[4]=e->nx;p[5]=e->ny;p[6]=e->nz;p[7]=e->strength;
        p[8]=e->color[0];p[9]=e->color[1];p[10]=e->color[2];p[11]=e->lamp*(sector_spill_enabled?2:1);p[12]=e->sector;p[13]=e->directional;p[15]=e->shape;
    }
    for(i=0;i<numsectors;i++){gpu_candidates[i]=-1;gpu_sectors[i][15]=sector_spill_shade[i];}
    for(i=0;i<gpu_request_count;i++){
        sect=(int)gpu_requests[i].normal[3];if(gpu_candidates[sect]>=0)continue;
        gpu_candidates[sect]=count;n=td_sector_lights(sect);gpu_sectors[sect][13]=sector_geometry_stamp[sect];gpu_sectors[sect][14]=sector_radiance[sect];gpu_candidates[count++]=n;
        for(j=0;j<n;j++)gpu_candidates[count++]=sector_sources[sect][j];
        gpu_candidates[count++]=sector_portal_count[sect];for(j=0;j<sector_portal_count[sect];j++)gpu_candidates[count++]=sector_portal_walls[sector_portal_first[sect]+j];
    }
    /* A few representative exact rays supply reusable occlusion witnesses.
       The GPU rechecks every portal and blocking height for each actual ray. */
    memset(gpu_witness_counts,0,sizeof(gpu_witness_counts));
    for(i=0;witnesses&&i<64&&i<gpu_request_count;i++){
        TDGPURequest *r=&gpu_requests[(long long)i*gpu_request_count/64];long x=td_trunc(r->position[0]),y=td_trunc(r->position[1]),z=td_trunc(r->position[2]);
        sect=(int)r->normal[3];n=td_sector_lights(sect);
        for(j=0;j<n;j++){
            int source=sector_sources[sect][j],k;TDBlocker *w;long sx,sy,sz;double dx,dy,dz;e=&sources[source];
            if(gpu_witness_counts[source]==8)continue;
            dx=r->position[0]-e->x;dy=r->position[1]-e->y;dz=(r->position[2]-e->z)/16.0;if(dx*dx+dy*dy+dz*dz>=e->radius*e->radius)continue;
            sx=td_trunc(e->x);sy=td_trunc(e->y);sz=td_trunc(e->z);
            if(td_trace_visible(sx,sy,sz,e->sector,x,y,z,(short)sect))continue;
            w=td_blocker_entry(sx,sy,sz,e->sector);if(!w->count||w->geometry!=geometry_generation||w->x!=sx||w->y!=sy||w->z!=sz||w->sector!=e->sector)continue;
            for(k=0;k<gpu_witness_counts[source];k++)if(gpu_witnesses[source][k].blocking_sector==w->blocking_sector&&gpu_witnesses[source][k].count==w->count&&!memcmp(gpu_witnesses[source][k].path,w->path,w->count*sizeof(short)))break;
            if(k==gpu_witness_counts[source])gpu_witnesses[source][gpu_witness_counts[source]++]=*w;
        }
    }
    for(i=0;i<source_count;i++){
        gpu_sources[i][14]=count;gpu_candidates[count++]=gpu_witness_counts[i];
        for(j=0;j<gpu_witness_counts[i];j++){
            TDBlocker *w=&gpu_witnesses[i][j];int k;gpu_candidates[count++]=w->count;gpu_candidates[count++]=w->blocking_sector;
            for(k=0;k<w->count;k++)gpu_candidates[count++]=w->path[k];
        }
    }
    return count;
}
#endif
static void td_defer_flush(void)
{
#ifdef TD_LIGHTING_MODERN
    int i,j,sect,n,count=numsectors;long *p;TDSource *e;
    if(gpu_light_stage!=1||!defer_run_count)return;
    gpu_collect_ms+=tdms_time_ms()-gpu_phase_start;gpu_phase_start=tdms_time_ms();
    count=td_gpu_scene(1);
    gpu_batches++;gpu_queries+=gpu_request_count;light_gpu_points+=gpu_request_count;
    if(!tdms_gpu_light_dispatch(gpu_requests,gpu_request_count,gpu_sources,source_count,gpu_sectors,numsectors,gpu_walls,numwalls,gpu_candidates,count,gpu_results,td_light_intensity,test_old_bleed,geometry_generation))gpu_disabled=1;
    for(i=0;i<gpu_request_count;i++)if(gpu_disabled||gpu_results[i][3]<0||gpu_audit){
        TDGPURequest *r=&gpu_requests[i];double value[3];
        td_direct_rgb(r->position[0],r->position[1],r->position[2],(short)r->normal[3],r->normal[0],r->normal[1],r->normal[2],value,0);
        if(gpu_disabled||gpu_results[i][3]<0){memcpy(gpu_results[i],value,sizeof(value));gpu_fallbacks++;}
        else {gpu_verified++;for(j=0;j<3;j++){double error=fabs(value[j]-gpu_results[i][j]);gpu_max_error=max(gpu_max_error,error);if(error>0.00000001){fprintf(stderr,"GPU deferred sample mismatch sector=%d channel=%d CPU=%.15f GPU=%.15f\n",(int)r->normal[3],j,value[j],gpu_results[i][j]);exit(3);}}}
    }
    gpu_light_stage=2;
    gpu_dispatch_ms+=tdms_time_ms()-gpu_phase_start;gpu_phase_start=tdms_time_ms();
    for(i=0;i<defer_run_count;i++){
        TDDeferredRun *r=&defer_runs[i];unsigned char *destination=r->destination,*row=NULL;unsigned short *pixels=&defer_pixels[r->offset];
        if(r->expression>=0){
            TDDeferredExpression *e=&defer_expressions[r->expression];double *a=e->a>=0?gpu_results[e->a]:e->rgb_a,*b=e->b>=0?gpu_results[e->b]:e->rgb_b;long light,shade;
            for(j=0;j<3;j++)sampled_rgb[j]=a[j]+(b[j]-a[j])*e->mix;
            light=min(31,td_floor_grid(max(sampled_rgb[0],max(sampled_rgb[1],sampled_rgb[2]))+0.5));shade=min(max(e->shade-light,0),numpalookups-1);
            row=(unsigned char *)td_color_lookup(e->pal,e->ambient,shade);gpu_uses++;
        }
        for(j=0;j<r->count;j++,destination+=r->stride)*destination=row?row[pixels[j]]:(unsigned char)pixels[j];
    }
    gpu_raster_ms+=tdms_time_ms()-gpu_phase_start;gpu_phase_start=tdms_time_ms();
    gpu_light_stage=1;defer_run_count=defer_expression_count=defer_pixel_count=gpu_request_count=0;td_light_view();
#endif
}
void td_light_batch_end(void){td_defer_flush();}
#ifdef TD_LIGHTING_MODERN
static void td_defer_reserve(long count)
{
    if(defer_run_count==TD_DEFER_RUNS||defer_pixel_count+count>TD_DEFER_PIXELS||gpu_request_count>TD_GPU_REQUESTS-1024)td_defer_flush();
}
static unsigned short *td_defer_start(unsigned char *destination,long stride,long count,int pal,long ambient,long shade,long light,int lit,unsigned char **row)
{
    TDDeferredRun *r=&defer_runs[defer_run_count++];
    r->destination=destination;r->stride=stride;r->count=count;r->offset=defer_pixel_count;r->expression=-1;defer_pixel_count+=count;
    if(lit&&(gpu_sample_a>=0||gpu_sample_b>=0)){
        TDDeferredExpression *e=&defer_expressions[defer_expression_count];r->expression=defer_expression_count++;
        e->pal=pal;e->ambient=ambient;e->shade=shade;e->a=gpu_sample_a;e->b=gpu_sample_b;e->mix=gpu_sample_mix;
        memcpy(e->rgb_a,gpu_sample_rgb_a,sizeof(e->rgb_a));memcpy(e->rgb_b,gpu_sample_rgb_b,sizeof(e->rgb_b));*row=NULL;
    }else{
        shade=min(max(shade-light,0),numpalookups-1);
        *row=lit?(unsigned char *)td_color_lookup(pal,ambient,shade):(unsigned char *)palookup[pal]+(shade<<8);
    }
    return &defer_pixels[r->offset];
}
#endif
void td_light_batch_done(void){
#ifdef TD_LIGHTING_MODERN
    if(light_history_current>=0){
        TDLightHistory *history=&light_history[light_history_current];double elapsed=tdms_time_ms()-light_world_start;
        if(light_history_gpu){if(light_history_dynamic||history->gpu_ms==0)history->gpu_ms=history->gpu_ms>0?history->gpu_ms*0.75+elapsed*0.25:elapsed;history->cooldown=120;history->points=light_gpu_points+light_cpu_points;}
        else {if(light_history_dynamic||history->cpu_ms==0)history->cpu_ms=history->cpu_ms>0?history->cpu_ms*0.75+elapsed*0.25:elapsed;history->points=light_cpu_points;}
        light_history_current=-1;
    }
#endif
    gpu_light_stage=0;
}
int td_light_deferred(void){return gpu_light_stage==1;}
void td_bake_level_lights(void)
{
#ifdef TD_LIGHTING_MODERN
    td_bake_level_impl();
#endif
}
/* Verification-only source attribution for a floor pixel in the current view.
   No sources or map geometry are altered; normal gameplay does not call it. */
static void td_trace_light_pixel(void)
{
    const char *scan=getenv("TUINDUKE_TRACE_LIGHT_PIXEL");FILE *f;int sx,sy,used,sect,picked,i,next,authored;long cz,fz,tx,ty;unsigned long entry;
    double rx,ry,dz,t,best,x=0,y=0,z=0,dx,dy,d2,distance,facing,energy,rgb[3],weight,length,px,py,u,lift,best_portal;walltype *a,*b;TDSource *e;
    if(!td_verifying||!scan)return;f=fopen("light-probe.csv","w");if(!f)return;
    fprintf(f,"kind,pixel_x,pixel_y,sector,id,tile,target,x,y,z,r,g,b,value\n");
    fprintf(f,"camera,0,0,%d,-1,-1,-1,%ld,%ld,%ld,0,0,0,%ld\n",ps[0].cursectnum,globalposx,globalposy,globalposz,globalang);
    while(sscanf(scan,"%d,%d%n",&sx,&sy,&used)==2){
        scan+=used;if(*scan==';')scan++;td_ray(sx,&rx,&ry);dz=(sy-globalhoriz)*(viewingrange/65536.0)*8192.0/xdimenscale;picked=-1;best=1e30;
        if(dz>0)for(sect=0;sect<numsectors;sect++){
            if(sector[sect].floorstat&3)continue;t=(sector[sect].floorz-globalposz)/dz;if(t<=0||t>=best)continue;
            px=globalposx+rx*t;py=globalposy+ry*t;if(!inside(td_trunc(px),td_trunc(py),(short)sect))continue;
            if(!td_light_visible(globalposx,globalposy,globalposz,ps[0].cursectnum,td_trunc(px),td_trunc(py),sector[sect].floorz-16,(short)sect))continue;
            picked=sect;best=t;x=px;y=py;z=sector[sect].floorz-16;
        }
        if(picked<0)continue;sect=picked;td_direct_rgb(x,y,z,(short)sect,0,0,-1,rgb,0);
        fprintf(f,"exact,%d,%d,%d,-1,%d,-1,%.3f,%.3f,%.3f,%.8f,%.8f,%.8f,%d\n",sx,sy,sect,sector[sect].floorpicnum,x,y,z,rgb[0],rgb[1],rgb[2],sector[sect].floorshade);
        td_sample_light(x,y,z,(short)sect,0,0,-1);fprintf(f,"field,%d,%d,%d,-1,-1,-1,%.3f,%.3f,%.3f,%.8f,%.8f,%.8f,0\n",sx,sy,sect,x,y,z,sampled_rgb[0],sampled_rgb[1],sampled_rgb[2]);
        for(i=0;i<source_count;i++){
            e=&sources[i];if(e->strength<=0)continue;dx=x-e->x;dy=y-e->y;dz=(z-e->z)/16.0;d2=dx*dx+dy*dy+dz*dz;distance=max(1.0,sqrt(d2));if(dz<=0)continue;
            facing=test_old_bleed?dz/distance:0.40+0.60*dz/distance;energy=td_exact_factor(e,x,y,z,(short)sect)*e->strength*facing*td_light_intensity/100.0;
            if(energy<0.00001)continue;fprintf(f,"source,%d,%d,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.8f,%.8f,%.8f,%.8f\n",sx,sy,sect,i,e->tile,e->sector,e->x,e->y,e->z,energy*e->color[0],energy*e->color[1],energy*e->color[2],energy);
        }
        best_portal=1536.0*1536.0;
        for(i=0;i<sector_portal_count[sect];i++){
            entry=sector_portal_walls[sector_portal_first[sect]+i];authored=(entry&65536)!=0;a=&wall[entry&65535];b=&wall[a->point2];next=a->nextsector;
            lift=authored?td_authored_plane(sector_spill_shade[sect],-1)-td_authored_plane(sector_spill_shade[next],-1):td_controlled_difference(sector_spill_shade[sect],sector_spill_shade[next],-1);
            if(!lift||(authored&&lift<0))continue;dx=b->x-a->x;dy=b->y-a->y;length=dx*dx+dy*dy;if(length<1)continue;
            u=max(0.0,min(1.0,((x-a->x)*dx+(y-a->y)*dy)/length));px=a->x+u*dx;py=a->y+u*dy;d2=(x-px)*(x-px)+(y-py)*(y-py);
            distance=authored?1536.0:512.0;if(d2>=distance*distance||d2>=best_portal)continue;tx=td_trunc(px);ty=td_trunc(py);if(fabs(dx)>=fabs(dy))ty+=dx>0?-2:2;else tx+=dy>0?2:-2;
            if(!inside(tx,ty,(short)next))continue;getzsofslope((short)next,tx,ty,&cz,&fz);if(z<=cz||z>=fz)continue;
            if(!td_light_visible(td_trunc(x),td_trunc(y),td_trunc(z),(short)sect,tx,ty,td_trunc(z),(short)next))continue;
            weight=1.0-sqrt(d2)/distance;weight=(authored?1.0:0.5)*weight*weight*(3.0-2.0*weight);best_portal=d2;
            fprintf(f,"portal_selected,%d,%d,%d,%lu,-1,%d,%ld,%ld,%.3f,%d,%d,%.8f,%.8f\n",sx,sy,sect,entry&65535,next,tx,ty,z,sector[sect].floorshade,sector[next].floorshade,lift,lift*weight);
        }
        if(!*scan)break;
    }fclose(f);
}
void td_light_batch_report(void)
{
    if(td_verifying&&getenv("TUINDUKE_NIGHT_WINDOW_AUDIT")){
        int i,sect,k,next,wi,cases=0,errors=0,saved_on=td_night_lighting,probe_sector=-1;long probe_x=0,probe_y=0,probe_z=0,probe_angle=0;unsigned long entry,packed,first;unsigned short count;
        double sky_on=0,sky_off=0,physical_on=0,physical_off=0,amount=td_night_amount(),px,py,dx,dy,length,on=0,unscaled=0;FILE *f;
        for(i=0;i<source_count;i++)if(sources[i].tile==-3)sky_on+=sources[i].strength;else physical_on+=sources[i].strength;
        for(sect=0;sect<numsectors;sect++)if(!(sector_spill_shade[sect]>>28))
        for(k=0;k<sector_portal_count[sect];k++){
            entry=sector_portal_walls[sector_portal_first[sect]+k];wi=entry&65535;next=wall[wi].nextsector;
            if(!(entry&65536)||next<0||!(sector_spill_shade[next]>>28))continue;
            dx=wall[wall[wi].point2].x-wall[wi].x;dy=wall[wall[wi].point2].y-wall[wi].y;length=sqrt(dx*dx+dy*dy);if(length<1)continue;
            px=(wall[wi].x+wall[wall[wi].point2].x)*0.5-dy/length*16;py=(wall[wi].y+wall[wall[wi].point2].y)*0.5+dx/length*16;
            if(!inside((long)px,(long)py,(short)sect))continue;
            count=sector_portal_count[sect];first=sector_portal_walls[sector_portal_first[sect]];
            sector_portal_count[sect]=1;sector_portal_walls[sector_portal_first[sect]]=entry;
            on=td_portal_shade(px,py,sector[sect].floorz-16,sect,-1);packed=sector_spill_shade[next];sector_spill_shade[next]&=0x0fffffffUL;
            unscaled=td_portal_shade(px,py,sector[sect].floorz-16,sect,-1);sector_spill_shade[next]=packed;
            sector_portal_count[sect]=count;sector_portal_walls[sector_portal_first[sect]]=first;
            if(unscaled>0){cases++;probe_sector=sect;probe_x=(long)px;probe_y=(long)py;probe_z=max(sector[sect].ceilingz+1024,sector[sect].floorz-(38L<<8));probe_angle=getangle((long)-dy,(long)dx);if(on>=unscaled||fabs(on/unscaled-(1.0-(packed>>28)/15.0))>0.00000001)errors++;}
        }
        td_night_lighting=0;td_frame_lights();
        for(i=0;i<source_count;i++)if(sources[i].tile==-3)sky_off+=sources[i].strength;else physical_off+=sources[i].strength;
        td_night_lighting=saved_on;td_frame_lights();
        if(fabs(physical_on-physical_off)>0.00000001||(amount>0?sky_on>=sky_off:fabs(sky_on-sky_off)>0.00000001))errors++;
        f=fopen("night-window-check.txt","w");if(f){fprintf(f,"night_sky_strength=%.8f\noriginal_sky_strength=%.8f\nphysical_strength_before=%.8f\nphysical_strength_after=%.8f\nambient_window_cases=%d\nprobe_sector=%d\nprobe_camera=%ld,%ld,%ld,%ld,100\nerrors=%d\n",sky_on,sky_off,physical_on,physical_off,cases,probe_sector,probe_x,probe_y,probe_z,probe_angle,errors);fclose(f);}if(errors)exit(3);
    }
    if(td_verifying&&getenv("TUINDUKE_NIGHT_AUDIT")){
        int i,s,sky=0,extended=0,inside_count=0,daylit=0,changed=0,errors=0,saved_dark=td_night_darkness,saved_on=td_night_lighting;FILE *f;
        for(i=0;i<numsectors;i++){
            if(night_outdoor[i]==1)sky++;else if(night_outdoor[i]==2)extended++;else inside_count++;
            if(night_daylit[i]){daylit++;if(lamp_circuits[i][0]||td_night_lamp_tile(sector[i].ceilingpicnum)||td_night_lamp_tile(sector[i].floorpicnum))errors++;}
            if(td_night_shade(sector[i].floorshade,i)!=sector[i].floorshade)changed++;
            for(s=-128;s<32;s++){
                int last=s,k;td_night_lighting=1;
                for(k=0;k<=100;k+=5){int value;td_night_darkness=k;value=td_night_shade(s,i);
                    if(value<last||value>max(s,24)||(((!night_outdoor[i]&&!night_daylit[i])||(night_episode!=0&&night_episode!=2)||!k)&&value!=s))errors++;last=value;
                }
                td_night_lighting=0;if(td_night_shade(s,i)!=s)errors++;
            }
            td_night_darkness=saved_dark;td_night_lighting=saved_on;
        }
        for(i=0;i<source_count;i++)if(sources[i].lamp&&night_daylit[sources[i].sector])errors++;
        f=fopen("night-lighting-check.txt","w");if(f){fprintf(f,"episode=%d\nenabled=%d\ndarkness=%d\nsky_sectors=%d\nhigh_ceiling_exteriors=%d\nroofed_sectors=%d\nwindow_lit_sectors=%d\nchanged_floors=%d\nerrors=%d\n",night_episode+1,saved_on,saved_dark,sky,extended,inside_count,daylit,changed,errors);fclose(f);}if(errors)exit(3);
    }
    td_trace_light_pixel();
    printf("Outdoor aperture light: sources=%d skipped=%d portal_overflow=%lu\n",sky_source_count,sky_source_skipped,portal_link_overflow);
    printf("Lamp visuals: enabled=%d sources=%d paired_panels=%lu source_overflow=%lu\n",lamp_visuals,source_count,lamp_pairs,lamp_source_overflow);
#ifdef TD_LIGHTING_MODERN
    printf("Level bake runtime: entries=%lu hits=%lu audits=%lu overflow=%lu\n",level_bake_count,level_bake_hits,level_bake_audits,level_bake_overflow);
#endif
    td_world_report();
    fprintf(stdout,"GPU lighting summary: batches=%lu samples=%lu uses=%lu CPU_fallbacks=%lu verified=%lu max_rgb_error=%.12g disabled=%d\n",gpu_batches,gpu_queries,gpu_uses,gpu_fallbacks,gpu_verified,gpu_max_error,gpu_disabled);
    fprintf(stdout,"Light math: audits=%lu unit_weight_hits=%lu legacy=%d\n",light_math_audits,unit_weight_hits,legacy_light_math);
    fprintf(stdout,"Wall front cache: hits=%lu misses=%lu palette_hits=%lu audits=%lu disabled=%d\n",wall_front_hits,wall_front_misses,wall_front_palette_hits,wall_front_audits,wall_front_disabled);
    fprintf(stdout,"Wall batching: mode=%d calls=%lu staged_columns=%lu scalar_columns=%lu GPU_columns=%lu\n",wall_batch_mode,wall_batch_calls,wall_staged_columns,wall_scalar_columns,wall_gpu_columns);
    fprintf(stdout,"Flat front tags: hits=%lu misses=%lu audits=%lu disabled=%d\n",flat_front_hits,flat_front_misses,flat_front_audits,flat_front_disabled);
    fprintf(stdout,"Screen sample geometry: global_reference=%d audits=%lu wall_local_hits=%lu flat_local_hits=%lu\n",global_screen_geometry,screen_audits,wall_local_hits,flat_local_hits);
    fprintf(stdout,"Geometry cache: updates=%lu retained=%lu rejected=%lu global_reference=%d\n",geometry_updates,geometry_retained,geometry_rejected,global_geometry_invalidation);
    if(gpu_batches)fprintf(stdout,"GPU lighting phases: collect=%.4f dispatch=%.4f raster=%.4f ms/view\n",gpu_collect_ms/gpu_batches,gpu_dispatch_ms/gpu_batches,gpu_raster_ms/gpu_batches);
}
int td_light_geometry_moving(void){return geometry_changed_this_frame;}
int td_draw_flat_span(const TDFlatSpan *span)
{
#ifdef TD_LIGHTING_MODERN
    if(world_running&&td_world_flat(span))return 1;
    return td_modern_draw_flat(span);
#else
    return 0;
#endif
}
int td_draw_wall_column(const TDWallColumn *column)
{
#ifdef TD_LIGHTING_MODERN
    if(world_running&&td_world_wall(column))return 1;
    return td_modern_draw_wall(column);
#else
    return 0;
#endif
}
int td_wall_batch_size(void)
{
    if(wall_batch_mode<0){
        wall_batch_mode=3;
        if(td_verifying&&getenv("TUINDUKE_TEST_WALL_BATCH"))wall_batch_mode=max(0,min(3,atoi(getenv("TUINDUKE_TEST_WALL_BATCH"))));
    }
    return wall_batch_mode?8:1;
}
int td_draw_wall_columns(const TDWallColumn *columns,int count)
{
#ifdef TD_LIGHTING_MODERN
    if(world_running){int i;for(i=0;i<count;i++)td_world_wall(&columns[i]);return 1;}
    return td_modern_draw_walls(columns,count);
#else
    return 0;
#endif
}
int td_draw_art_sprite(const TDArtSprite *art)
{
#ifdef TD_LIGHTING_MODERN
    return td_modern_art_sprite(art);
#else
    return 0;
#endif
}
static void td_verify_live_spill(void)
{
    TDFixture *r=td_fixture(VIEWSCREEN);TDSource *saved;unsigned char *pixels,*art;long bytes,i,count=source_count;int red=0,blue=0,black=0,errors=0;double sr=-1,sb=-1,dark=1e30,v;FILE *f;
    if(!r||count<=0)return;bytes=(long)tilesizx[r->tile]*tilesizy[r->tile];pixels=(unsigned char *)waloff[r->tile];
    art=malloc(bytes);saved=malloc(count*sizeof(TDSource));if(!art||!saved)exit(3);memcpy(art,pixels,bytes);memcpy(saved,sources,count*sizeof(TDSource));
    for(i=0;i<255;i++){
        v=(unsigned char)palette[i*3]-(unsigned char)palette[i*3+1]-(unsigned char)palette[i*3+2];if(v>sr){sr=v;red=(int)i;}
        v=(unsigned char)palette[i*3+2]-(unsigned char)palette[i*3]-(unsigned char)palette[i*3+1];if(v>sb){sb=v;blue=(int)i;}
        v=(unsigned char)palette[i*3]+(unsigned char)palette[i*3+1]+(unsigned char)palette[i*3+2];if(v<dark){dark=v;black=(int)i;}
    }
    for(i=0;i<count;i++)if(saved[i].tile==WALLLIGHT3&&saved[i].nz==1){sources[0]=saved[i];break;}
    /* Two screens sharing one ART tile must retain independent frame colors,
       including when classic proximity logic reloads the standby tile. */
    {
        int a=MAXSPRITES-2,b=MAXSPRITES-1,old_capture=screen_capture_index;
        TDScreenEmission old_a=screen_emission[a],old_b=screen_emission[b];TDSource probe;
        memset(pixels,red,bytes);td_screen_light_begin(a);td_refresh_screen(VIEWSCREEN);td_screen_light_end();
        memset(pixels,blue,bytes);td_screen_light_begin(b);td_refresh_screen(VIEWSCREEN);td_screen_light_end();
        memset(pixels,black,bytes);td_refresh_screen(VIEWSCREEN);
        memset(&probe,0,sizeof(probe));probe.tile=VIEWSCREEN;probe.weight=1;
        if(!td_screen_source(&probe,a)||probe.color[0]<=probe.color[2]||probe.strength<=0)errors++;
        if(!td_screen_source(&probe,b)||probe.color[2]<=probe.color[0]||probe.strength<=0)errors++;
        screen_emission[a]=old_a;screen_emission[b]=old_b;screen_capture_index=old_capture;
    }
    source_count=1;sources[0].tile=VIEWSCREEN;sources[0].sprite_index=-1;
    memset(pixels,red,bytes);td_refresh_screen(VIEWSCREEN);td_light_steps(sources[0].x,sources[0].y,sources[0].z+512,sources[0].sector);
    if(sampled_rgb[0]<=sampled_rgb[2]||sampled_rgb[0]<=0)errors++;
    memset(pixels,blue,bytes);td_refresh_screen(VIEWSCREEN);td_light_steps(sources[0].x,sources[0].y,sources[0].z+512,sources[0].sector);
    if(sampled_rgb[2]<=sampled_rgb[0]||sampled_rgb[2]<=0)errors++;
    memset(pixels,black,bytes);td_refresh_screen(VIEWSCREEN);td_light_steps(sources[0].x,sources[0].y,sources[0].z+512,sources[0].sector);
    if(sampled_rgb[0]||sampled_rgb[1]||sampled_rgb[2])errors++;
    memcpy(pixels,art,bytes);td_measure_emission(r);source_count=(int)count;memcpy(sources,saved,count*sizeof(TDSource));memcpy(previous_shapes,saved,count*sizeof(TDSource));
    free(art);free(saved);if(++light_generation==0){memset(sector_generation,0,sizeof(sector_generation));light_generation=1;}
    f=fopen("emitter-live-check.txt","w");if(f){fprintf(f,"current_frame_spill_color_errors=%d\n",errors);fclose(f);}if(errors){fputs("Live screen spill verification failed\n",stderr);exit(3);}
}

static void td_verify_display_sources(void)
{
    int wanted[8]={100,871,872,966,268,1280,1289,502};
    int i,j,k,found,lit,errors=0,saved_count=source_count;TDSource *saved;double rgb[3],x,y,z;FILE *f;
    saved=malloc(sizeof(sources));if(!saved)exit(3);memcpy(saved,sources,sizeof(sources));
    f=fopen("display-source-check.csv","w");if(f)fprintf(f,"tile,sector,x,y,z,spill\n");
    for(i=0;i<8;i++){
        found=lit=0;
        for(j=0;j<saved_count;j++)if(saved[j].tile==wanted[i]||(wanted[i]==100&&saved[j].tile>=100&&saved[j].tile<116)){
            found=1;sources[0]=saved[j];source_count=1;memset(sector_generation,0,sizeof(sector_generation));
            for(k=0;k<8&&!lit;k++){
                x=sources[0].x+128*sintable[(k*256+512)&2047]/16384.0;
                y=sources[0].y+128*sintable[k*256]/16384.0;
                z=sources[0].z;if(sources[0].nz)z+=sources[0].nz*512;
                if(inside((long)x,(long)y,sources[0].sector)!=1)continue;
                td_direct_rgb(x,y,z,sources[0].sector,0,0,0,rgb,0);
                if(rgb[0]+rgb[1]+rgb[2]>0.01)lit=1;
            }
            if(f)fprintf(f,"%d,%d,%.0f,%.0f,%.0f,%d\n",wanted[i],saved[j].sector,saved[j].x,saved[j].y,saved[j].z,lit);
            if(lit)break;
        }
        if(!found||!lit)errors++;
    }
    if(f)fclose(f);memcpy(sources,saved,sizeof(sources));source_count=saved_count;free(saved);memset(sector_generation,0,sizeof(sector_generation));
    f=fopen("display-source-check.txt","w");if(f){fprintf(f,"actual_display_source_spill_errors=%d\n",errors);fclose(f);}
    if(errors){fputs("Actual display source spill verification failed\n",stderr);exit(3);}
}
#ifdef TD_LIGHTING_MODERN
static double td_lamp_sector_strength(int sect,int sprite_index)
{
    int i;double strength=0;for(i=0;i<source_count;i++)if(sources[i].sector==sect&&(sprite_index<0||sources[i].sprite_index==sprite_index)){
        TDFixture *f=td_fixture_family(sources[i].tile);if(f&&!strcmp(f->kind,"lamp"))strength+=sources[i].strength;
    }return strength;
}
static double td_lamp_test_spill(int sect)
{
    TDSource *saved=(TDSource *)malloc(sizeof(sources));int old_count=source_count,old_portal=portal_shade_enabled,i,n=0;double peak=0;long ceiling,floor;
    if(!saved)return -1;memcpy(saved,sources,sizeof(sources));
    /* Measure isolated lamp radiance, separately from native ambient feathering. */
    portal_shade_enabled=0;td_portal_shades();
    for(i=0;i<old_count;i++){TDFixture *f=td_fixture_family(saved[i].tile);if(saved[i].sector==sect&&f&&!strcmp(f->kind,"lamp"))sources[n++]=saved[i];}
    source_count=n;memset(sector_generation,0,sizeof(sector_generation));
    if(n){getzsofslope((short)sect,(long)sources[0].x,(long)sources[0].y,&ceiling,&floor);td_light_steps(sources[0].x,sources[0].y,min(floor-32,sources[0].z+512), (short)sect);peak=max(sampled_rgb[0],max(sampled_rgb[1],sampled_rgb[2]));}
    memcpy(sources,saved,sizeof(sources));source_count=old_count;free(saved);portal_shade_enabled=old_portal;td_portal_shades();memset(sector_generation,0,sizeof(sector_generation));return peak;
}
static void td_verify_lamp_circuits(void)
{
    int i,j,controller=-1,button=-1,sect=-1,plain=-1,wi=-1,errors=0,wall_cases=0,ceiling_cases=0,sprite_cases=0,flicker_cases=0;
    int lamps[]={TECHLIGHT2,TECHLIGHT4,WALLLIGHT4,WALLLIGHT3,WALLLIGHT1,WALLLIGHT2,HANGLIGHT,DOMELITE,CAMERALIGHT,SPOTLITE,DESKLAMP,POLICELIGHTPOLE,HEADLAMP};
    int live[]={TECHLIGHT2,TECHLIGHT4,WALLLIGHT4,WALLLIGHT3,WALLLIGHT1,WALLLIGHT2};
    int broken[]={TECHLIGHTBUST2,TECHLIGHTBUST4,WALLLIGHTBUST4,WALLLIGHTBUST3,WALLLIGHTBUST1,WALLLIGHTBUST2};
    double on=0,off=0,on_spill=0,off_spill=0;long bright,dark,px=0,py=0,pz=0;short oldtile,oldlotag;FILE *f=fopen("lamp-circuit-check.csv","w");
    if(f)fputs("case,sector,tile,emitted_strength\n",f);
    for(i=0;i<=36;i++){double a=td_lamp_ignition(i,1),b=td_lamp_ignition(i,0);if(a<0||a>1||b<0||b>1)errors++;if(i&&b<td_lamp_ignition(i-1,0))errors++;}
    if(td_lamp_ignition(0,1)!=0||td_lamp_ignition(36,1)!=1||td_lamp_ignition(4,1)<=td_lamp_ignition(8,1)||td_lamp_ignition(12,1)<=td_lamp_ignition(18,1))errors++;
    for(i=0;i<13;i++){TDFixture *rule=td_fixture(lamps[i]);if(!rule||rule->coverage<=0)errors++;if(f)fprintf(f,"lamp_rule_coverage,-1,%d,%.8f\n",lamps[i],rule?rule->coverage:0);}
    for(i=0;i<MAXSPRITES&&controller<0;i++)if(sprite[i].statnum==3&&sprite[i].picnum==SECTOREFFECTOR&&sprite[i].lotag==12){
        j=sprite[i].sectnum;if(!td_fixture(sector[j].ceilingpicnum)||strcmp(td_fixture(sector[j].ceilingpicnum)->kind,"lamp"))continue;
        for(j=0;j<MAXSPRITES;j++)if(sprite[j].statnum<MAXSTATUS&&sprite[j].lotag==sprite[i].hitag&&(sprite[j].picnum==LIGHTSWITCH||sprite[j].picnum==LIGHTSWITCH+1||sprite[j].picnum==LIGHTSWITCH2||sprite[j].picnum==LIGHTSWITCH2+1)){controller=i;button=j;sect=sprite[i].sectnum;break;}
    }
    if(controller<0)errors++;
    else{
        tdms_light_test(0,button);td_frame_lights();
        for(i=0;i<=10;i++){
            double level=td_lamp_sector_strength(sect,-1);if(lamp_visuals&&i==0&&level!=0)errors++;
            if(f)fprintf(f,"startup_tick_%d,%d,%d,%.8f\n",i*4,sect,sector[sect].ceilingpicnum,level);
            tdms_light_test(9,controller);td_frame_lights();
        }
        tdms_light_test(1,controller);td_frame_lights();on=td_lamp_sector_strength(sect,-1);on_spill=td_lamp_test_spill(sect);if(on<=0||on_spill<=0)errors++;
        if(f)fprintf(f,"switch_on,%d,%d,%.8f\n",sect,sector[sect].ceilingpicnum,on);
        bright=td_ambient_shade(24,sector[sect].ceilingpicnum,sect);
        tdms_light_test(0,button);td_frame_lights();tdms_light_test(1,controller);td_frame_lights();off=td_lamp_sector_strength(sect,-1);off_spill=td_lamp_test_spill(sect);if(off!=0||off_spill!=0)errors++;
        dark=td_ambient_shade(24,sector[sect].ceilingpicnum,sect);if(bright!=0||dark!=24)errors++;
        if(f)fprintf(f,"switch_off,%d,%d,%.8f\n",sect,sector[sect].ceilingpicnum,off);
        tdms_light_test(0,button);td_frame_lights();tdms_light_test(1,controller);td_frame_lights();if(td_lamp_sector_strength(sect,-1)<=0)errors++;
        if(!tdms_light_test(2,sect))errors++;td_frame_lights();if(td_lamp_sector_strength(sect,-1)!=0)errors++;tdms_light_test(1,controller);lamp_circuits_ready=0;td_frame_lights();
        if(td_lamp_sector_strength(sect,-1)!=0)errors++;
        tdms_light_test(0,button);tdms_light_test(1,controller);td_frame_lights();if(td_lamp_sector_strength(sect,-1)!=0)errors++;
        if(f)fprintf(f,"destroyed_after_switch_and_metadata_reload,%d,%d,%.8f\n",sect,sector[sect].ceilingpicnum,td_lamp_sector_strength(sect,-1));
    }
    for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum==3&&sprite[i].picnum==SECTOREFFECTOR&&sprite[i].lotag==4&&!hittype[i].temp_data[4]){
        double high,low;int present=0,k;j=sprite[i].sectnum;if((sector[j].ceilingstat&1)||lamp_circuits[j][0]!=4||lamp_circuits[j][2]<=sprite[i].shade)continue;
        oldtile=sector[j].ceilingpicnum;sector[j].ceilingpicnum=TECHLIGHT2;
        tdms_light_test(6,i);td_frame_lights();high=td_lamp_sector_strength(j,-1);
        for(k=0;k<source_count;k++)if(sources[k].sector==j&&sources[k].tile==TECHLIGHT2)present++;
        if(!present){sector[j].ceilingpicnum=oldtile;td_frame_lights();continue;}
        tdms_light_test(7,i);td_frame_lights();low=td_lamp_sector_strength(j,-1);
        if(high<=0||low>=high)errors++;flicker_cases++;
        if(f)fprintf(f,"native_flicker_bright,%d,%d,%.8f\nnative_flicker_dark,%d,%d,%.8f\n",j,sector[j].ceilingpicnum,high,j,sector[j].ceilingpicnum,low);
        sector[j].ceilingpicnum=oldtile;td_frame_lights();break;
    }
    if(!flicker_cases)errors++;
    for(i=0;i<numsectors;i++)if(!lamp_circuits[i][0]&&td_fixture(sector[i].ceilingpicnum)&&!strcmp(td_fixture(sector[i].ceilingpicnum)->kind,"lamp")){plain=i;break;}
    if(plain<0)errors++;
    else{
        oldtile=sector[plain].ceilingpicnum;
        for(i=0;i<6;i++){
            sector[plain].ceilingpicnum=(short)live[i];td_frame_lights();if(td_lamp_sector_strength(plain,-1)<=0)errors++;
            if(!tdms_light_test(2,plain)||sector[plain].ceilingpicnum!=broken[i])errors++;
            td_frame_lights();if(td_lamp_sector_strength(plain,-1)!=0)errors++;ceiling_cases++;
            if(f)fprintf(f,"ceiling_broken,%d,%d,%.8f\n",plain,broken[i],td_lamp_sector_strength(plain,-1));
        }
        sector[plain].ceilingpicnum=oldtile;
        for(i=sector[plain].wallptr;i<sector[plain].wallptr+sector[plain].wallnum;i++)if(wall[i].nextsector<0){wi=i;break;}
        if(wi<0)errors++;
        else{
            oldtile=wall[wi].picnum;oldlotag=wall[wi].lotag;wall[wi].lotag=0;
            for(i=0;i<6;i++){
                wall[wi].picnum=(short)live[i];td_frame_lights();tdms_light_test(3,wi);
                if(wall[wi].picnum!=broken[i])errors++;td_frame_lights();
                for(j=0;j<source_count;j++)if(sources[j].sector==plain&&sources[j].tile==broken[i]&&sources[j].strength!=0)errors++;wall_cases++;
            }wall[wi].picnum=oldtile;wall[wi].lotag=oldlotag;
        }
        td_frame_lights();for(i=0;i<source_count;i++)if(sources[i].sector==plain&&sources[i].strength>0){px=(long)sources[i].x;py=(long)sources[i].y;pz=(long)sources[i].z+2048;break;}
        for(i=0;i<2;i++){
            j=spawn(ps[0].i,(short)(i?DOMELITE:HANGLIGHT));if(j<0||j>=MAXSPRITES){errors++;continue;}
            changespritesect((short)j,(short)plain);sprite[j].x=px;sprite[j].y=py;sprite[j].z=pz;sprite[j].xrepeat=sprite[j].yrepeat=32;sprite[j].cstat&=~32768;
            td_frame_lights();if(td_lamp_sector_strength(sprite[j].sectnum,j)<=0)errors++;
            if(f)fprintf(f,"sprite_on,%d,%d,%.8f\n",plain,sprite[j].picnum,td_lamp_sector_strength(plain,j));
            tdms_light_test(4,j);td_frame_lights();if(sprite[j].statnum<MAXSTATUS||td_lamp_sector_strength(ps[0].cursectnum,j)!=0)errors++;sprite_cases++;
        }
    }
    if(f)fclose(f);f=fopen("lamp-circuit-check.txt","w");if(f){fprintf(f,"native_switch_on_off_on=1\nbright_and_off_texture_shading=1\ndestroyed_controller_metadata_reload=1\nlamp_art_families=13\nnative_flicker_cases=%d\nceiling_break_families=%d\nwall_break_families=%d\nsprite_break_families=%d\non_strength=%.8f\noff_strength=%.8f\non_sampled_spill=%.8f\noff_sampled_spill=%.8f\nerrors=%d\n",flicker_cases,ceiling_cases,wall_cases,sprite_cases,on,off,on_spill,off_spill,errors);fclose(f);}if(errors){fprintf(stderr,"Lamp circuit audit failed: %d\n",errors);exit(3);}td_frame_lights();
}
#endif
static void td_verify_control_toggle(void)
{
    int i,k,phase,index=-1,found,errors=0;TDSource e;double rgb[3],peak,x,y;FILE *f;
    for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum<MAXSTATUS&&sprite[i].picnum==DIPSWITCH&&sprite[i].lotag>0){index=i;break;}
    f=fopen("control-light-check.csv","w");if(f)fprintf(f,"phase,tile,r,g,b,strength,spill\n");
    if(index<0)errors++;
    else for(phase=0;phase<3;phase++){
        if(phase)checkhitswitch(0,index,1);
        if(sprite[index].picnum!=(phase==1?DIPSWITCH+1:DIPSWITCH))errors++;
        td_frame_lights();found=0;memset(&e,0,sizeof(e));
        for(i=0;i<source_count;i++)if(sources[i].sprite_index==index){e=sources[i];found=1;break;}
        if(!found){errors++;continue;}
        if(phase==1?e.color[1]<0.7:e.color[1]>0.5)errors++;
        sources[0]=e;source_count=1;memset(sector_generation,0,sizeof(sector_generation));peak=0;
        for(k=0;k<8&&peak<=0;k++){
            x=e.x+sintable[(k*256+512)&2047]/128.0;y=e.y+sintable[k*256]/128.0;
            if(!inside(td_trunc(x),td_trunc(y),e.sector))continue;
            td_light_steps(x,y,e.z,e.sector);for(i=0;i<3;i++)rgb[i]=sampled_rgb[i];peak=max(rgb[0],max(rgb[1],rgb[2]));
        }
        if(peak<=0)errors++;
        else if(phase==1?rgb[1]/peak<0.7:rgb[0]/peak<0.9)errors++;
        if(f)fprintf(f,"%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f\n",phase,sprite[index].picnum,e.color[0],e.color[1],e.color[2],e.strength,peak);
    }
    if(f)fclose(f);td_frame_lights();
    f=fopen("control-light-check.txt","w");if(f){fprintf(f,"original_switch_press_and_spill_errors=%d\n",errors);fclose(f);}
    if(errors){fputs("Control light toggle verification failed\n",stderr);exit(3);}
}
static void td_verify_color_wash(void)
{
    int old=td_color_bleed,colored=td_color_lighting,errors=0,k,ch,gray=getclosestcol(40,40,40),before[3],after[3];
    double saved[3];unsigned char original[256],neutral[256],*row;FILE *f=fopen("color-wash-check.csv","w");
    memcpy(saved,sampled_rgb,sizeof(saved));td_color_lighting=1;
    if(f)fputs("color,before_r,before_g,before_b,after_r,after_g,after_b\n",f);
    for(k=0;k<4;k++){
        for(ch=0;ch<3;ch++)sampled_rgb[ch]=(k==3||ch==k)?8.0:0;
        td_color_bleed=0;row=(unsigned char *)td_color_lookup(0,16,8);memcpy(original,row,256);
        for(ch=0;ch<3;ch++)before[ch]=(unsigned char)palette[row[gray]*3+ch];
        td_color_bleed=150;row=(unsigned char *)td_color_lookup(0,16,8);
        for(ch=0;ch<3;ch++)after[ch]=(unsigned char)palette[row[gray]*3+ch];
        if(f)fprintf(f,"%d,%d,%d,%d,%d,%d,%d\n",k,before[0],before[1],before[2],after[0],after[1],after[2]);
        if(k<3){if(after[k]-max(after[(k+1)%3],after[(k+2)%3])<=before[k]-max(before[(k+1)%3],before[(k+2)%3]))errors++;}
        else{if(memcmp(original,row,256))errors++;memcpy(neutral,row,256);}
        for(ch=0;ch<3;ch++)if((unsigned char)palette[row[0]*3+ch]!=0)errors++;
    }
    td_color_lighting=0;sampled_rgb[0]=8;sampled_rgb[1]=sampled_rgb[2]=0;
    row=(unsigned char *)td_color_lookup(0,16,8);if(memcmp(neutral,row,256))errors++;
    td_color_bleed=old;td_color_lighting=colored;memcpy(sampled_rgb,saved,sizeof(saved));if(f)fclose(f);
    f=fopen("color-wash-check.txt","w");if(f){fprintf(f,"rgb_white_black_and_toggle_errors=%d\n",errors);fclose(f);}
    if(errors){fputs("Color wash verification failed\n",stderr);exit(3);}
}
static void td_verify_pickups(void)
{
    int tiles[]={ACCESSCARD,ACCESSCARD,ACCESSCARD,ATOMICHEALTH};
    int pals[]={0,21,23,0};int i,j,k,index=-1,found,lit,errors=0;double rgb[3],x,y;FILE *f;spritetype saved;TDSource e;
    if(td_fixture(HEALTHBOX)||td_fixture(COLA)||td_fixture(SIXPAK)||td_fixture(FIRSTAID)){fputs("Ordinary health pickups must not emit\n",stderr);exit(3);}
    for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum<MAXSTATUS&&sprite[i].picnum==ATOMICHEALTH){index=i;break;}
    if(index<0){fputs("Pickup audit needs atomic-health fixture\n",stderr);exit(3);}saved=sprite[index];
    f=fopen("pickup-light-check.csv","w");if(f)fprintf(f,"tile,palette,r,g,b,strength,nearby_spill,hidden_removed\n");
    for(i=0;i<4;i++){
        sprite[index].picnum=tiles[i];sprite[index].pal=pals[i];sprite[index].cstat&=~32768;td_frame_lights();found=lit=0;memset(&e,0,sizeof(e));
        for(j=0;j<source_count;j++)if(sources[j].sprite_index==index){e=sources[j];found=1;break;}
        for(k=0;k<8&&found&&!lit;k++){
            x=e.x+128*sintable[(k*256+512)&2047]/16384.0;y=e.y+128*sintable[k*256]/16384.0;
            if(inside((long)x,(long)y,e.sector)!=1)continue;
            /* Isolate this pickup from all other map lights. */
            sources[0]=e;source_count=1;memset(sector_generation,0,sizeof(sector_generation));
            td_direct_rgb(x,y,e.z,e.sector,0,0,0,rgb,0);if(rgb[0]+rgb[1]+rgb[2]>0.01)lit=1;
        }
        if(!found||!lit||e.strength<=0)errors++;
        if(i==0&&e.color[2]<=e.color[0])errors++;
        if(i==1&&e.color[0]<=e.color[2])errors++;
        if(i==2&&(e.color[0]<=e.color[2]||e.color[1]<=e.color[2]))errors++;
        sprite[index].cstat|=32768;td_frame_lights();found=0;
        for(j=0;j<source_count;j++)if(sources[j].sprite_index==index)found=1;
        if(found)errors++;
        if(f)fprintf(f,"%d,%d,%.4f,%.4f,%.4f,%.4f,%d,%d\n",tiles[i],pals[i],e.color[0],e.color[1],e.color[2],e.strength,lit,!found);
    }
    if(f)fclose(f);sprite[index]=saved;td_frame_lights();
    if(errors){fprintf(stderr,"Pickup emission audit failed: %d\n",errors);exit(3);}
    puts("Pickup emission audit passed: blue/red/yellow cards and atomic health only; nearby spill and hidden removal");
}
static void td_verify_card_surfaces(void)
{
    int i,k,old_wall=td_render_wall;long cz,fz;double x,y,z,nx,ny,len,rgb[3];TDSource *e;walltype *a,*b;FILE *f=fopen("card-surface-check.csv","w");
    if(!f)return;fprintf(f,"sprite,palette,surface,direct_r,direct_g,direct_b,sampled_r,sampled_g,sampled_b\n");
    for(i=0;i<source_count;i++)if(sources[i].tile==ACCESSCARD){
        e=&sources[i];
        for(k=-1;k<sector[e->sector].wallnum;k++){
            x=e->x;y=e->y;nx=ny=0;td_render_wall=-1;getzsofslope(e->sector,(long)x,(long)y,&cz,&fz);z=fz-16;
            if(k>=0){td_render_wall=sector[e->sector].wallptr+k;a=&wall[td_render_wall];b=&wall[a->point2];len=sqrt((double)(b->x-a->x)*(b->x-a->x)+(double)(b->y-a->y)*(b->y-a->y));if(len<1)continue;
                nx=-(b->y-a->y)/len;ny=(b->x-a->x)/len;x=(a->x+b->x)*0.5;y=(a->y+b->y)*0.5;
                if(inside((long)(x+nx*2),(long)(y+ny*2),e->sector)!=1){nx=-nx;ny=-ny;}x+=nx*2;y+=ny*2;z=e->z;
            }
            td_direct_rgb(x,y,z,e->sector,nx,ny,k<0?-1:0,rgb,0);td_sample_light(x,y,z,e->sector,nx,ny,k<0?-1:0);
            fprintf(f,"%d,%d,%d,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f\n",e->sprite_index,sprite[e->sprite_index].pal,k,rgb[0],rgb[1],rgb[2],sampled_rgb[0],sampled_rgb[1],sampled_rgb[2]);
        }
    }
    td_render_wall=old_wall;fclose(f);
}
/* Exercise a real open map portal, close its native wall, and restore it.
   No save data is written. The same probe covers ray-cache invalidation. */
static void td_verify_sector_spill(void)
{
    int sect,wi,i,side,found=0,errors=0,broken=0;long x=0,y=0,z=0,cz,fz;double open=0,closed=0,restored=0,rgb[3],incoming[3];
    unsigned long saved_lift,stamp;short saved_flags,other_flags=0;walltype *a,*b;TDSource *e;FILE *f;
    for(i=0;i<source_count;i++)if(td_fixture_family(sources[i].tile)&&!td_fixture(sources[i].tile)){
        broken++;if(sources[i].strength!=0)errors++;
    }
    for(sect=0;sect<numsectors&&!found;sect++)if(sector_spill_shade[sect])
    for(wi=sector[sect].wallptr;wi<sector[sect].wallptr+sector[sect].wallnum&&!found;wi++){
        a=&wall[wi];b=&wall[a->point2];if(a->nextsector<0||(a->cstat&32))continue;
        for(side=-1;side<=1&&!found;side+=2){
            x=(a->x+b->x)/2+(labs(b->y-a->y)>labs(b->x-a->x)?side*32:0);
            y=(a->y+b->y)/2+(labs(b->y-a->y)>labs(b->x-a->x)?0:side*32);
            if(!inside(x,y,(short)sect))continue;getzsofslope((short)sect,x,y,&cz,&fz);z=fz-32;
            for(i=0;i<source_count&&!found;i++){
                e=&sources[i];if(!e->lamp||e->strength<=0||e->sector==sect)continue;
                open=td_exact_factor(e,x,y,z,(short)sect);if(open<=0)continue;
                if(!cansee((long)e->x,(long)e->y,(long)e->z,e->sector,x,y,z,(short)sect)){errors++;continue;}
                saved_flags=a->cstat;a->cstat|=32;if(a->nextwall>=0){other_flags=wall[a->nextwall].cstat;wall[a->nextwall].cstat|=32;}
                td_update_visibility_geometry();closed=td_exact_factor(e,x,y,z,(short)sect);
                a->cstat=saved_flags;if(a->nextwall>=0)wall[a->nextwall].cstat=other_flags;td_update_visibility_geometry();
                restored=td_exact_factor(e,x,y,z,(short)sect);if(closed!=0)continue;
                found=1;if(restored!=open)errors++;
                incoming[0]=open*e->strength*e->color[0];incoming[1]=open*e->strength*e->color[1];incoming[2]=open*e->strength*e->color[2];
                memcpy(rgb,incoming,sizeof(rgb));td_spill_recover(rgb,incoming,sect,-1,x,y,z);
                memset(rgb,0,sizeof(rgb));memset(incoming,0,sizeof(incoming));
                td_sector_lights(sect);stamp=sector_radiance[sect];saved_lift=sector_spill_shade[sect];sector_spill_shade[sect]=0;td_portal_shades();sector_generation[sect]=0;td_sector_lights(sect);if(stamp==sector_radiance[sect])errors++;
                sector_spill_shade[sect]=saved_lift;td_portal_shades();sector_generation[sect]=0;td_sector_lights(sect);
                f=fopen("sector-spill-check.txt","w");if(f){fprintf(f,"source_sector=%d\nreceiver_sector=%d\nportal_wall=%d\nopen=%.12f\nclosed=%.12f\nrestored=%.12f\nshade_recovery=%lu\nbroken_sources=%d\nerrors=%d\n",e->sector,sect,wi,open,closed,restored,saved_lift,broken,errors);fclose(f);}
            }
        }
    }
    if(!found||errors){fputs("Cross-sector spill/solid portal audit failed\n",stderr);exit(3);}td_frame_lights();
}
/* Regression for a grid node exactly on a shared edge, plus the actual
   shaded rows immediately to either side. A source-only test misses this bug. */
static void td_verify_sector_edge(void)
{
    int sect,k,wi,next,i,found=0,errors=0,plane,left=0,right=0,max_gap=0,closed=0;long px,py,z,oldwall=td_render_wall;
    short flags,other_flags=0;double dx,dy,length,x,y;TDSource *e;walltype *a,*b;FILE *f;
    td_render_wall=-1;
    for(sect=0;sect<numsectors&&!found;sect++)for(k=0;k<sector_portal_count[sect]&&!found;k++){
        wi=sector_portal_walls[sector_portal_first[sect]+k]&65535;a=&wall[wi];b=&wall[a->point2];next=a->nextsector;
        if(sector[sect].ceilingpicnum!=sector[next].ceilingpicnum||sector[sect].floorpicnum!=sector[next].floorpicnum||sector[sect].ceilingz!=sector[next].ceilingz||sector[sect].floorz!=sector[next].floorz)continue;
        px=(a->x+b->x)/2;py=(a->y+b->y)/2;z=sector[sect].ceilingz+16;
        for(i=0;i<source_count&&!found;i++){
            e=&sources[i];if(!e->lamp||e->strength<=0||cansee((long)e->x,(long)e->y,(long)e->z,e->sector,px,py,z,(short)sect))continue;
            if(!td_light_visible((long)e->x,(long)e->y,(long)e->z,e->sector,px,py,z,(short)sect))continue;
            flags=a->cstat;a->cstat|=32;if(a->nextwall>=0){other_flags=wall[a->nextwall].cstat;wall[a->nextwall].cstat|=32;}
            td_update_visibility_geometry();closed=td_light_visible((long)e->x,(long)e->y,(long)e->z,e->sector,px,py,z,(short)sect);
            a->cstat=flags;if(a->nextwall>=0)wall[a->nextwall].cstat=other_flags;td_update_visibility_geometry();
            if(closed||!td_light_visible((long)e->x,(long)e->y,(long)e->z,e->sector,px,py,z,(short)sect))errors++;
            dx=b->x-a->x;dy=b->y-a->y;length=sqrt(dx*dx+dy*dy);if(length<1)continue;
            found=1;
            for(plane=-1;plane<=1;plane+=2){
                z=plane>0?sector[sect].ceilingz+16:sector[sect].floorz-16;
                x=px-dy/length*2;y=py+dx/length*2;
                left=max(0,min(31,(plane>0?sector[sect].ceilingshade:sector[sect].floorshade)-td_sample_light(x,y,z,(short)sect,0,0,plane)));
                x=px+dy/length*2;y=py-dx/length*2;
                right=max(0,min(31,(plane>0?sector[next].ceilingshade:sector[next].floorshade)-td_sample_light(x,y,z,(short)next,0,0,plane)));
                max_gap=max(max_gap,abs(left-right));
            }
            if(max_gap>1)errors++;
            f=fopen("sector-edge-check.txt","w");if(f){fprintf(f,"endpoint_alias_cases=1\nendpoint_closed=%d\nmaximum_shade_row_gap=%d\nportal_wall=%d\nerrors=%d\n",closed,max_gap,wi,errors);fclose(f);}
        }
    }
    td_render_wall=oldwall;if(!found||errors){fputs("Open sector edge shading audit failed\n",stderr);exit(3);}td_frame_lights();
}
static void td_verify_authored_light(void)
{
    int i,sect,wi,next,k,found=0,errors=0,windows=0,apertures=0,old_enabled=authored_light_enabled,owner,wj,indirect=0;
    unsigned short old_count;unsigned long entry;short flags,other_flags=0;long x,y,z;double px,py,dx,dy,length,open=0,closed=0,restored=0,rgb[3],near_fill=0,far_fill=0;
    TDSource *e;walltype *a,*b;FILE *f;unsigned char *row,old_pixel,new_pixel;int gray=getclosestcol(40,40,40);
    memcpy(rgb,sampled_rgb,sizeof(rgb));sampled_rgb[0]=sampled_rgb[1]=sampled_rgb[2]=8;
    authored_light_enabled=0;row=(unsigned char *)td_color_lookup(0,31,23);old_pixel=row[gray];
    authored_light_enabled=1;row=(unsigned char *)td_color_lookup(0,31,23);new_pixel=row[gray];
    if(palette[new_pixel*3]+palette[new_pixel*3+1]+palette[new_pixel*3+2]<=palette[old_pixel*3]+palette[old_pixel*3+1]+palette[old_pixel*3+2])errors++;
    sampled_rgb[0]=sampled_rgb[1]=sampled_rgb[2]=0;row=(unsigned char *)td_color_lookup(0,31,31);if(row[gray]!=((unsigned char *)palookup[0])[(31<<8)+gray])errors++;
    authored_light_enabled=old_enabled;memcpy(sampled_rgb,rgb,sizeof(rgb));
    for(sect=0;sect<numsectors&&!found;sect++)for(k=0;k<sector_portal_count[sect]&&!found;k++){
        entry=sector_portal_walls[sector_portal_first[sect]+k];if(!(entry&65536))continue;
        wi=entry&65535;a=&wall[wi];b=&wall[a->point2];next=a->nextsector;
        if(td_authored_plane(sector_spill_shade[sect],-1)<=td_authored_plane(sector_spill_shade[next],-1))continue;
        dx=b->x-a->x;dy=b->y-a->y;length=sqrt(dx*dx+dy*dy);if(length<1)continue;
        px=(a->x+b->x)*0.5-dy/length*16;py=(a->y+b->y)*0.5+dx/length*16;z=sector[sect].floorz-16;
        if(!inside((long)px,(long)py,(short)sect))continue;
        old_count=sector_portal_count[sect];sector_portal_count[sect]=1;sector_portal_walls[sector_portal_first[sect]]=entry;
        open=td_portal_shade(px,py,z,sect,-1);
        if(open>0){
            flags=a->cstat;a->cstat|=32;if(a->nextwall>=0){other_flags=wall[a->nextwall].cstat;wall[a->nextwall].cstat|=32;}
            td_update_visibility_geometry();closed=td_portal_shade(px,py,z,sect,-1);
            a->cstat=flags;if(a->nextwall>=0)wall[a->nextwall].cstat=other_flags;td_update_visibility_geometry();restored=td_portal_shade(px,py,z,sect,-1);
            found=1;if(closed!=0||restored!=open)errors++;
        }
        sector_portal_count[sect]=old_count;td_portal_shades();
    }
    if(!found)errors++;
    for(sect=0;sect<numsectors&&!indirect;sect++)for(k=0;k<sector_portal_count[sect]&&!indirect;k++){
        entry=sector_portal_walls[sector_portal_first[sect]+k];wi=entry&65535;
        if(!(entry&65536)||(wi>=sector[sect].wallptr&&wi<sector[sect].wallptr+sector[sect].wallnum))continue;
        for(owner=0;owner<numsectors;owner++)if(wi>=sector[owner].wallptr&&wi<sector[owner].wallptr+sector[owner].wallnum)break;
        if(owner==numsectors)continue;
        for(wj=sector[sect].wallptr;wj<sector[sect].wallptr+sector[sect].wallnum&&!indirect;wj++){
            if(wall[wj].nextsector!=owner||(wall[wj].cstat&32))continue;a=&wall[wj];b=&wall[a->point2];
            dx=b->x-a->x;dy=b->y-a->y;length=sqrt(dx*dx+dy*dy);if(length<1)continue;
            px=(a->x+b->x)*0.5-dy/length*16;py=(a->y+b->y)*0.5+dx/length*16;z=sector[sect].floorz-16;
            if(!inside((long)px,(long)py,(short)sect)||!inside((long)(px-dy/length*256),(long)(py+dx/length*256),(short)sect))continue;
            old_count=sector_portal_count[sect];sector_portal_count[sect]=1;sector_portal_walls[sector_portal_first[sect]]=entry;
            near_fill=td_portal_shade(px,py,z,sect,-1);far_fill=td_portal_shade(px-dy/length*256,py+dx/length*256,z,sect,-1);
            if(near_fill>0&&far_fill>=0&&far_fill<near_fill)indirect=1;
            sector_portal_count[sect]=old_count;td_portal_shades();
        }
    }
    if(!indirect)errors++;
    for(i=0;i<source_count;i++)if(sources[i].tile==-3){
        e=&sources[i];wi=sky_source_portal[i];a=&wall[wi];next=a->nextsector;
        x=td_trunc(e->x+e->nx*20);y=td_trunc(e->y+e->ny*20);z=td_trunc(e->z);
        if(next<0||!inside(x,y,(short)next)||td_exact_factor(e,x,y,z,(short)next)<=0)continue;
        flags=a->cstat;a->cstat|=32;if(a->nextwall>=0){other_flags=wall[a->nextwall].cstat;wall[a->nextwall].cstat|=32;}
        td_update_visibility_geometry();if(td_exact_factor(e,x,y,z,(short)next)!=0)errors++;
        a->cstat=flags;if(a->nextwall>=0)wall[a->nextwall].cstat=other_flags;td_update_visibility_geometry();if(td_exact_factor(e,x,y,z,(short)next)<=0)errors++;
        apertures++;if(sector[next].floorz<sector[e->sector].floorz)windows++;
    }
    if(!apertures||sky_source_skipped)errors++;
    f=fopen("authored-light-check.txt","w");if(f){fprintf(f,"dark_material_lift=1\nzero_light_unchanged=1\npainted_shadow_open=%.8f\npainted_shadow_closed=%.8f\npainted_shadow_restored=%.8f\nindirect_room_cases=%d\nindirect_near=%.8f\nindirect_far=%.8f\nsky_apertures=%d\nraised_window_apertures=%d\nsky_sources_skipped=%d\nerrors=%d\n",open,closed,restored,indirect,near_fill,far_fill,apertures,windows,sky_source_skipped,errors);fclose(f);}
    if(errors){fputs("Authored-shadow/aperture light audit failed\n",stderr);exit(3);}td_frame_lights();
}
static void td_verify_controlled_spill(void)
{
    int sect,wi,next,plane,actual,change,value,equal=0,opposite=0,checked=0,errors=0;unsigned long own,other;FILE *f;
    for(sect=0;sect<numsectors;sect++){
        own=sector_spill_shade[sect];if(!(own&65536)||(own&134217728UL))continue;
        for(wi=sector[sect].wallptr;wi<sector[sect].wallptr+sector[sect].wallnum;wi++){
            next=wall[wi].nextsector;if(next<0||(wall[wi].cstat&32))continue;other=sector_spill_shade[next];if(!(other&65536)||(other&134217728UL))continue;
            for(plane=-1;plane<=1;plane++){
                actual=td_authored_plane(own,plane)-td_authored_plane(other,plane);change=td_spill_plane(own,plane)-td_spill_plane(other,plane);value=td_controlled_difference(own,other,plane);checked++;
                if(!actual&&change){equal++;if(value)errors++;}
                if(actual&&change&&((actual<0)!=(change<0))){opposite++;if(value)errors++;}
                if(abs(value)>abs(actual)||(value&&((value<0)!=(actual<0))))errors++;
            }
        }
    }
    if(!equal)errors++;
    f=fopen("controlled-spill-check.txt","w");if(f){fprintf(f,"checked_native_pairs=%d\nequal_brightness_different_origins=%d\nopposed_changes=%d\nerrors=%d\n",checked,equal,opposite,errors);fclose(f);}
    if(errors){fputs("Controlled shade spill provenance failed\n",stderr);exit(3);}
}
void td_test_light_view(void)
{
    /* A deterministic real-map camera for A/B regression captures only. */
    struct player_struct *p;TDSource *e;int i,j,k,wanted=701,stage_sector=-1;long cz,fz,cx,cy;
    double best=-1,clearance,d,dx,dy,t,wx,wy;walltype *a,*b;
    if(td_verifying&&getenv("TUINDUKE_TEST_SAVE_SLOT")){
        static int save_loaded;int slot=atoi(getenv("TUINDUKE_TEST_SAVE_SLOT"));
        if(!save_loaded){save_loaded=1;td_verification_ready=1;if(slot<0||slot>9||loadplayer((signed char)slot)!=0){fputs("Verification save load failed\n",stderr);exit(3);}
            td_frame_lights();}
        if(getenv("TUINDUKE_SECTOR_SPILL_AUDIT")){td_verify_sector_spill();td_verify_sector_edge();}
        if(getenv("TUINDUKE_AUTHORED_LIGHT_AUDIT"))td_verify_authored_light();
        if(getenv("TUINDUKE_CONTROLLED_SPILL_AUDIT"))td_verify_controlled_spill();
        td_verification_ready=1;return;
    }
    if(!getenv("TUINDUKE_LIGHT_TEST")||(td_verifying&&getenv("TUINDUKE_TEST_SPAWN_VIEW"))){if(td_verifying)td_verification_ready=1;return;}
    /* Freeze fixture animation before rendering a live camera during setup.
       Shader compilation time must not select a different security frame. */
    if(td_verifying){resettimevars();td_verification_ready=1;}
    td_frame_lights();if(!source_count)return;
#ifdef TD_LIGHTING_MODERN
    if(td_verifying&&getenv("TUINDUKE_TEST_LAMP_STAGE")){
        int age=atoi(getenv("TUINDUKE_TEST_LAMP_STAGE")),button=-1,controller=-1;
        for(i=0;i<MAXSPRITES&&controller<0;i++)if(sprite[i].statnum==3&&sprite[i].picnum==SECTOREFFECTOR&&sprite[i].lotag==12){
            int sect=sprite[i].sectnum;TDFixture *f=td_fixture(sector[sect].ceilingpicnum);if(!f||strcmp(f->kind,"lamp"))continue;
            for(j=0;j<MAXSPRITES;j++)if(sprite[j].statnum<MAXSTATUS&&sprite[j].lotag==sprite[i].hitag&&(sprite[j].picnum==LIGHTSWITCH2||sprite[j].picnum==LIGHTSWITCH2+1||sprite[j].picnum==LIGHTSWITCH||sprite[j].picnum==LIGHTSWITCH+1)){controller=i;button=j;stage_sector=sect;break;}
        }
        if(controller<0){fputs("Lamp stage fixture unavailable\n",stderr);exit(3);}
        if(age>=0){tdms_light_test(0,button);td_frame_lights();for(i=0;i<age;i+=4){tdms_light_test(9,controller);td_frame_lights();}}
    }
    if(td_verifying&&getenv("TUINDUKE_LAMP_AUDIT"))td_verify_lamp_circuits();
#endif
    if(td_verifying&&getenv("TUINDUKE_PICKUP_AUDIT"))td_verify_pickups();
    if(td_verifying&&getenv("TUINDUKE_CARD_SURFACE_AUDIT"))td_verify_card_surfaces();
    if(td_verifying&&getenv("TUINDUKE_COLOR_WASH_AUDIT"))td_verify_color_wash();
    if(getenv("TUINDUKE_TEST_FIXTURE"))wanted=atoi(getenv("TUINDUKE_TEST_FIXTURE"));
    e=&sources[0];for(i=0;i<source_count;i++)if(sources[i].tile==wanted){e=&sources[i];break;}
    if(stage_sector>=0)for(i=0;i<source_count;i++)if(sources[i].sector==stage_sector&&td_fixture(sources[i].tile)&&!strcmp(td_fixture(sources[i].tile)->kind,"lamp")){e=&sources[i];break;}
    if(getenv("TUINDUKE_TEST_SCENE")&&!strcmp(getenv("TUINDUKE_TEST_SCENE"),"redlight")&&wanted==NEON5)
        for(i=0;i<source_count;i++)if(sources[i].tile==wanted&&!(sector[sources[i].sector].ceilingstat&1)){e=&sources[i];break;}
    if(getenv("TUINDUKE_TEST_SCENE")&&!strcmp(getenv("TUINDUKE_TEST_SCENE"),"bookstore"))
        for(i=0;i<source_count;i++)if(sources[i].sector==7&&sources[i].tile==701){e=&sources[i];break;}
    p=&ps[0];getzsofslope(e->sector,(long)e->x,(long)e->y,&cz,&fz);
    p->posx=p->oposx=(long)e->x;p->posy=p->oposy=(long)e->y;
    if(wanted!=701)for(i=0;i<16;i++)for(j=256;j<=1536;j+=256) {
        cx=(long)e->x+mulscale14(sintable[(i*128+512)&2047],j);cy=(long)e->y+mulscale14(sintable[i*128],j);
        if(!inside(cx,cy,e->sector)||!cansee(cx,cy,(long)e->z,e->sector,(long)e->x,(long)e->y,(long)e->z,e->sector))continue;
        clearance=1e30;
        for(k=sector[e->sector].wallptr;k<sector[e->sector].wallptr+sector[e->sector].wallnum;k++) {
            a=&wall[k];b=&wall[a->point2];wx=b->x-a->x;wy=b->y-a->y;
            d=wx*wx+wy*wy;t=d?((cx-a->x)*wx+(cy-a->y)*wy)/d:0;t=max(0,min(1,t));
            dx=cx-a->x-t*wx;dy=cy-a->y-t*wy;clearance=min(clearance,dx*dx+dy*dy);
        }
        if(clearance>best){best=clearance;p->posx=p->oposx=cx;p->posy=p->oposy=cy;}
    }
    p->posz=p->oposz=max(cz+2048,fz-(38L<<8));p->cursectnum=e->sector;
    if(wanted!=701)p->posz=p->oposz=max(cz+1024,min((long)e->z,fz-2048));
    if(getenv("TUINDUKE_TEST_SCENE")&&!strcmp(getenv("TUINDUKE_TEST_SCENE"),"redlight")&&wanted==NEON5)p->posz=p->oposz=max(cz+2048,fz-(38L<<8));
    p->ang=p->oang=0;p->horiz=p->ohoriz=100;p->horizoff=p->ohorizoff=0;
    p->look_ang=0;p->rotscrnang=0;p->newowner=-1;p->over_shoulder_on=0;
    if(wanted!=701)p->ang=p->oang=getangle((long)e->x-p->posx,(long)e->y-p->posy);
    if(getenv("TUINDUKE_TEST_SCENE")&&!strcmp(getenv("TUINDUKE_TEST_SCENE"),"bookstore")){
        p->posx=p->oposx=-5000;p->posy=p->oposy=9250;p->cursectnum=39;
        getzsofslope(39,p->posx,p->posy,&cz,&fz);p->posz=p->oposz=fz-(38L<<8);p->ang=p->oang=1920;
    }
    p->weapon_pos=0;p->last_weapon=-1;p->kickback_pic=0;
    if(getenv("TUINDUKE_TEST_WEAPON")){
        int weapon=max(0,min(MAX_WEAPONS-1,atoi(getenv("TUINDUKE_TEST_WEAPON"))));
        p->curr_weapon=weapon;p->gotweapon[weapon]=1;p->ammo_amount[weapon]=50;p->fist_incs=0;p->knuckle_incs=0;p->last_weapon=-1;p->weapon_pos=0;
    }
    myx=omyx=p->posx;myy=omyy=p->posy;myz=omyz=p->posz;
    myang=omyang=p->ang;myhoriz=omyhoriz=100;myhorizoff=omyhorizoff=0;mycursectnum=p->cursectnum;
    p->truecz=hittype[p->i].ceilingz=cz;p->truefz=hittype[p->i].floorz=fz;
    p->pyoff=p->opyoff=0;
    changespritesect(p->i,p->cursectnum);setsprite(p->i,p->posx,p->posy,p->posz+(38L<<8));
    clearfifo();resettimevars();
    if(td_verifying&&getenv("TUINDUKE_CONTROL_AUDIT"))td_verify_control_toggle();
    if(td_verifying&&getenv("TUINDUKE_SECURITY_AUDIT")){
        int monitor=-1,camera=-1;double energy=0;FILE *check;
        for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum<MAXSTATUS&&sprite[i].picnum==VIEWSCREEN){monitor=i;break;}
        if(monitor>=0)for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum<MAXSTATUS&&sprite[i].picnum==CAMERA1&&sprite[i].lotag==sprite[monitor].hitag){camera=i;break;}
        if(camera>=0){
#ifdef TD_LIGHTING_MODERN
            tdms_camera_guard_begin(VIEWSCREEN);
#endif
            xyzmirror((short)camera,VIEWSCREEN);
#ifdef TD_LIGHTING_MODERN
            tdms_camera_guard_end();
#endif
            for(i=0;i<source_count;i++)if(sources[i].tile==VIEWSCREEN)energy+=sources[i].strength;
        }
        check=fopen("security-camera-check.txt","w");if(check){fprintf(check,"monitor=%d\ncamera=%d\nlive_frame_energy=%.6f\n",monitor,camera,energy);fclose(check);}
        if(camera<0||energy<=0){fputs("Actual security camera emission failed\n",stderr);exit(3);}
    }
    if(td_verifying&&getenv("TUINDUKE_EMITTER_AUDIT")){td_verify_display_sources();td_verify_live_spill();}
    if(verify_visibility&&getenv("TUINDUKE_TEST_SCENE")&&!strcmp(getenv("TUINDUKE_TEST_SCENE"),"bookstore")){
        long saved=sector[7].floorz;int before,closed,after;FILE *check;
        before=td_light_visible((long)e->x,(long)e->y,(long)e->z,7,p->posx,p->posy,p->posz,39);
        sector[7].floorz=sector[7].ceilingz+64;td_update_visibility_geometry();
        closed=td_light_visible((long)e->x,(long)e->y,(long)e->z,7,p->posx,p->posy,p->posz,39);
        sector[7].floorz=saved;td_update_visibility_geometry();
        after=td_light_visible((long)e->x,(long)e->y,(long)e->z,7,p->posx,p->posy,p->posz,39);
        check=fopen("moving-sector-light-check.txt","w");if(check){fprintf(check,"open=%d\nclosed=%d\nrestored=%d\n",before,closed,after);fclose(check);}
        if(!before||closed||!after){fputs("Moving-sector light invalidation failed\n",stderr);exit(3);}
    }
    if(td_verifying&&getenv("TUINDUKE_TEST_EXPLOSION_AGE")){
        i=spawn(p->i,EXPLOSION2);
        if(i>=0)sprite[i].cstat|=32768; /* Isolate spill from the explosion artwork. */
        fprintf(stdout,"Original explosion spawn: sprite=%d transient_lights=%d test_age=%s\n",i,td_transient_count(),getenv("TUINDUKE_TEST_EXPLOSION_AGE"));
    }
    td_verification_ready=1;
    fprintf(stdout,"Lighting capture camera: sector %d, fixture %d at %ld,%ld,%ld\n",e->sector,e->tile,p->posx,p->posy,p->posz);
    fprintf(stdout,"Fixture RGB %.3f %.3f %.3f, strength %.3f; camera light %d\n",e->color[0],e->color[1],e->color[2],e->strength,td_light_steps(p->posx,p->posy,p->posz,p->cursectnum));
    fprintf(stdout,"Player camera angle=%d source=%ld,%ld ceiling=%ld floor=%ld\n",p->ang,(long)e->x,(long)e->y,cz,fz);
}
