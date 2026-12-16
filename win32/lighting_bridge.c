/* Original Watcom ABI and runtime remain authoritative. GPL-2.0-or-later. */
#include <stdarg.h>
#include <stddef.h>
#include <math.h>
#include "duke3d.h"
#include "lighting_bridge.h"
FILE *tdms_stdout,*tdms_stderr;
int __cdecl tdms_episode(void){return ud.volume_number;}
FILE *__cdecl tdms_fopen(const char *p,const char *m){return fopen(p,m);}
int __cdecl tdms_fclose(FILE *f){return fclose(f);}
char *__cdecl tdms_fgets(char *p,int n,FILE *f){return fgets(p,n,f);}
int __cdecl tdms_fprintf(FILE *f,const char *format,...){int n;va_list args;va_start(args,format);n=vfprintf(f,format,args);va_end(args);return n;}
int __cdecl tdms_fputs(const char *p,FILE *f){return fputs(p,f);}
int __cdecl tdms_puts(const char *p){return puts(p);}
int __cdecl tdms_sscanf(const char *p,const char *format,...){int n;va_list args;va_start(args,format);n=vsscanf(p,format,args);va_end(args);return n;}
void *__cdecl tdms_malloc(unsigned n){return malloc(n);}
void __cdecl tdms_free(void *p){free(p);}
void __cdecl tdms_exit(int n){exit(n);}
int __cdecl tdms_atoi(const char *p){return atoi(p);}
char *__cdecl tdms_getenv(const char *p){return getenv(p);}
double __cdecl tdms_ceil(double n){return ceil(n);}
void __cdecl tdms_bake_progress(int n,int total){td_loading_light_progress(n,total);}
void __cdecl tdms_monsters_tick(void){td_monsters_tick();}
void __cdecl tdms_xyzmirror(short i,short tile){xyzmirror(i,tile);}
void __cdecl tdms_resettimevars(void){resettimevars();}
short __cdecl tdms_spawn(short i,short tile){return spawn(i,tile);}
void __cdecl tdms_loadtile(short tile){loadtile(tile);}
/* Retain authored circuit metadata even when a destroyed SE12 has disappeared
   from a loaded save. Read the original map without changing the live board. */
int __cdecl tdms_light_circuits(short *out,int capacity)
{
    static sectortype original[MAXSECTORS];short count,walls,actors;long version;int fd,i,sect,kind,found=0;char *name;spritetype item;
    memset(out,0,capacity*4*sizeof(short));
    name=boardfilename[0]&&ud.level_number==7&&ud.volume_number==0?boardfilename:level_file_names[ud.volume_number*11+ud.level_number];
    fd=kopen4load(name,0);if(fd<0)return 0;
    if(kread(fd,&version,4)!=4||version!=7)goto done;
    klseek(fd,20,SEEK_SET);if(kread(fd,&count,2)!=2||count<=0||count>MAXSECTORS||count>capacity)goto done;
    if(kread(fd,original,count*sizeof(sectortype))!=count*sizeof(sectortype))goto done;
    if(kread(fd,&walls,2)!=2||walls<0||walls>MAXWALLS)goto done;
    klseek(fd,(long)walls*sizeof(walltype),SEEK_CUR);
    if(kread(fd,&actors,2)!=2||actors<0||actors>MAXSPRITES)goto done;
    for(i=0;i<actors;i++){
        if(kread(fd,&item,sizeof(item))!=sizeof(item))break;sect=item.sectnum;kind=item.lotag;
        if(item.picnum!=SECTOREFFECTOR||sect<0||sect>=count||(kind!=3&&kind!=4&&kind!=8&&kind!=9&&kind!=12))continue;
        if(out[sect*4]==12&&kind!=12)continue;
        out[sect*4]=(short)kind;out[sect*4+1]=item.shade;out[sect*4+2]=original[sect].floorshade;out[sect*4+3]=original[sect].ceilingshade;found++;
    }
done:kclose(fd);return found;
}
int __cdecl tdms_light_test(int action,int index)
{
    int i;long x,y,z;walltype *a,*b;
    if(!td_verifying)return 0;
    switch(action){
    case 0:return checkhitswitch(0,index,1);
    case 1:for(i=0;i<64;i++){totalclock+=4;moveeffectors();td_frame_lights();}return 1;
    case 2:return checkhitceiling((short)index);
    case 3:a=&wall[index];b=&wall[a->point2];x=(a->x+b->x)/2;y=(a->y+b->y)/2;z=ps[0].posz;checkhitwall(ps[0].i,(short)index,x,y,z,SHOTSPARK1);return 1;
    case 4:checkhitsprite((short)index,ps[0].i);return 1;
    case 6:global_random=0;moveeffectors();return 1;
    case 7:global_random=8*(sprite[index].hitag+1);moveeffectors();return 1;
    case 9:totalclock+=4;moveeffectors();return 1;
    }
    return 0;
}
int __cdecl tdms_cansee(long x,long y,long z,short s,long a,long b,long c,short t){return cansee(x,y,z,s,a,b,c,t);}
long __cdecl tdms_slope_denominator(short sector){return td_engine_slope_denominator(sector);}
double __cdecl tdms_time_ms(void){static LARGE_INTEGER frequency;LARGE_INTEGER now;if(!frequency.QuadPart)QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&now);return (double)now.QuadPart*1000.0/frequency.QuadPart;}
int __cdecl tdms_gpu_light_available(void){return td_gpu_light_available();}
int __cdecl tdms_gpu_light_mode(void){extern int td_gpu_lighting_mode;return td_gpu_lighting_mode;}
static unsigned char *camera_guard;
static unsigned camera_guard_bytes,camera_guard_alloc;
static long camera_guard_original;
static short camera_guard_tile;
void __cdecl tdms_camera_guard_begin(short tile){
    if(!waloff[tile])loadtile(tile);camera_guard_bytes=(unsigned)tilesizx[tile]*tilesizy[tile];
    camera_guard_alloc=camera_guard_bytes+MAXXDIM*max(tilesizx[tile],tilesizy[tile])+4096;
    camera_guard=malloc(camera_guard_alloc);if(!camera_guard)exit(3);
    memset(camera_guard,0x5a,camera_guard_alloc);memcpy(camera_guard,(void *)waloff[tile],camera_guard_bytes);
    camera_guard_original=waloff[tile];camera_guard_tile=tile;waloff[tile]=(long)camera_guard;
}
void __cdecl tdms_camera_guard_end(void){
    unsigned i,changed=0;FILE *f;
    for(i=camera_guard_bytes;i<camera_guard_alloc;i++)if(camera_guard[i]!=0x5a)changed++;
    memcpy((void *)camera_guard_original,camera_guard,camera_guard_bytes);waloff[camera_guard_tile]=camera_guard_original;
    free(camera_guard);camera_guard=NULL;
    f=fopen("camera-stride-check.txt","w");if(f){fprintf(f,"tile_bytes=%u\nguard_bytes=%u\nchanged_after_tile=%u\n",camera_guard_bytes,camera_guard_alloc-camera_guard_bytes,changed);fclose(f);}
    if(changed){fputs("Security camera wrote outside tile\n",stderr);exit(3);}
}
int __cdecl tdms_gpu_world_available(void){return td_gpu_world_available();}
int __cdecl tdms_gpu_world_draw(const TDWorldBatch *b){return td_gpu_world_draw(b);}
int __cdecl tdms_gpu_world_mode(void){return td_gpu_world_mode;}
unsigned long __cdecl tdms_texture_revision(int tile){return td_texture_revision(tile);}
int __cdecl tdms_gpu_light_dispatch(const void *r,int n,const void *s,int ns,const void *sec,int nsec,const void *w,int nw,const void *c,int nc,void *out,int intensity,int old,unsigned long geometry){return td_gpu_light_dispatch(r,n,s,ns,sec,nsec,w,nw,c,nc,out,intensity,old,geometry);}
int __cdecl tdms_inside(long x,long y,short s){return inside(x,y,s);}
void __cdecl tdms_getzsofslope(short s,long x,long y,long *c,long *f){getzsofslope(s,x,y,c,f);}
int __cdecl tdms_getclosestcol(long r,long g,long b){return getclosestcol(r,g,b);}
long __cdecl tdms_mulscale14(long a,long b){return mulscale14(a,b);}
int __cdecl tdms_getangle(long x,long y){return getangle(x,y);}
int __cdecl tdms_changespritesect(short i,short s){return changespritesect(i,s);}
int __cdecl tdms_setsprite(short i,long x,long y,long z){return setsprite(i,x,y,z);}
void __cdecl tdms_clearfifo(void){clearfifo();}
int __cdecl tdms_checkhitswitch(short p,long i,char type){return checkhitswitch(p,i,type);}
int __cdecl tdms_loadplayer(signed char slot){int result=loadplayer(slot);if(!result)printf("Loaded saved benchmark: slot=%d name=%.19s episode=%d level=%d position=%ld,%ld,%ld angle=%d\n",slot,ud.savegame[slot],ud.volume_number+1,ud.level_number+1,ps[0].posx,ps[0].posy,ps[0].posz,ps[0].ang);return result;}

int __cdecl tdm_check_layout(const long *);
static void tdms_check(void){
    static int done;long layout[]={sizeof(sectortype),sizeof(walltype),sizeof(spritetype),sizeof(ps[0]),sizeof(hittype[0]),offsetof(struct player_struct,posx),offsetof(struct player_struct,cursectnum),offsetof(struct player_struct,curr_weapon),offsetof(struct player_struct,ammo_amount),offsetof(struct player_struct,knuckle_incs),sizeof(TDFlatSpan),offsetof(TDFlatSpan,destination),sizeof(TDWallColumn),offsetof(TDWallColumn,texture),sizeof(TDArtSprite),offsetof(TDArtSprite,texture),sizeof(TDWorldBatch),offsetof(TDWorldBatch,texture_generation),sizeof(TDWorldSlope),offsetof(TDWorldSlope,stride)};
    if(done)return;tdms_stdout=stdout;tdms_stderr=stderr;
    if(!tdm_check_layout(layout)){fputs("Modern lighting structure layout mismatch\n",stderr);exit(3);}done=1;
}
void __cdecl tdm_world_validate(void *,int);
void td_world_validate(void *p,int n){tdm_world_validate(p,n);}
void __cdecl tdm_world_exact(void *,int);
void td_world_exact(void *p,int n){tdm_world_exact(p,n);}
void __cdecl tdm_world_nodes(void *,int);
void td_world_nodes(void *p,int n){tdm_world_nodes(p,n);}
int __cdecl tdm_draw_slope(const TDWorldSlope *);
int td_draw_slope(const TDWorldSlope *s){return tdm_draw_slope(s);}
int __cdecl tdm_world_begin(long,int,int,int);
int __cdecl tdm_world_active(void);
void __cdecl tdm_world_end(void);
void __cdecl tdm_world_capture(long,int,int,int);
int td_world_begin(long f,int p,int w,int h){tdms_check();return tdm_world_begin(f,p,w,h);}
int td_world_active(void){return tdm_world_active();}
void td_world_end(void){tdm_world_end();}
void td_world_capture(long d,int s,int n,int sampled){tdm_world_capture(d,s,n,sampled);}
void __cdecl tdm_light_view(void);
int __cdecl tdm_light_batch_begin(long,long,long,long,long,long,long,long);
void __cdecl tdm_light_batch_end(void);
void __cdecl tdm_light_batch_done(void);
int __cdecl tdm_light_deferred(void);
void __cdecl tdm_light_batch_report(void);
int __cdecl tdm_light_geometry_moving(void);
void __cdecl tdm_frame_lights(void);
void __cdecl tdm_bake_level_lights(void);
int __cdecl tdm_sector_lights(int);
int __cdecl tdm_surface_lights(int,int);
int __cdecl tdm_wall_lights(int,int);
void __cdecl tdm_explosion_spawn(int);
void __cdecl tdm_reset_transient_lights(void);
int __cdecl tdm_transient_count(void);
long __cdecl tdm_sprite_shade(long,long,long,long,short,int);
long __cdecl tdm_sprite_ambient(void);
long __cdecl tdm_ambient_shade(long,int,int);
void __cdecl tdm_refresh_screen(int);
void __cdecl tdm_screen_light_reset(void);
void __cdecl tdm_screen_light_begin(int);
void __cdecl tdm_screen_light_end(void);
long __cdecl tdm_color_lookup(long,long,long);
long __cdecl tdm_sprite_color_palette(long,long,long);
int __cdecl tdm_light_steps(double,double,double,short);
int __cdecl tdm_lights_active(void);
int __cdecl tdm_wall_light(long,long);
int __cdecl tdm_flat_light(long,long);
long __cdecl tdm_slope_palettes(long,long,long,long,long);
void __cdecl tdm_test_light_view(void);
int __cdecl tdm_draw_flat_span(const TDFlatSpan *);
int __cdecl tdm_draw_wall_column(const TDWallColumn *);
int __cdecl tdm_draw_wall_columns(const TDWallColumn *,int);
int __cdecl tdm_wall_batch_size(void);
int __cdecl tdm_draw_art_sprite(const TDArtSprite *);
void td_light_view(void){tdm_light_view();}
int td_light_batch_begin(long x,long y,long z,long angle,long horizon,long sector,long width,long height){return tdm_light_batch_begin(x,y,z,angle,horizon,sector,width,height);}
void td_light_batch_end(void){tdm_light_batch_end();}
void td_light_batch_done(void){tdm_light_batch_done();}
int td_light_deferred(void){return tdm_light_deferred();}
void td_light_batch_report(void){tdm_light_batch_report();}
int td_light_geometry_moving(void){return tdm_light_geometry_moving();}
void td_frame_lights(void){tdms_check();tdm_frame_lights();}
void td_bake_level_lights(void){tdms_check();tdm_bake_level_lights();}
int td_sector_lights(int s){return tdm_sector_lights(s);}
int td_surface_lights(int s,int c){return tdm_surface_lights(s,c);}
int td_wall_lights(int w,int s){return tdm_wall_lights(w,s);}
void td_explosion_spawn(int i){tdm_explosion_spawn(i);}
void td_reset_transient_lights(void){tdm_reset_transient_lights();}
int td_transient_count(void){return tdm_transient_count();}
long td_sprite_shade(long a,long x,long y,long z,short s,int t){return tdm_sprite_shade(a,x,y,z,s,t);}
long td_sprite_ambient(void){return tdm_sprite_ambient();}
long td_ambient_shade(long a,int t,int s){return tdm_ambient_shade(a,t,s);}
void td_refresh_screen(int t){tdm_refresh_screen(t);}
void td_screen_light_reset(void){tdm_screen_light_reset();}
void td_screen_light_begin(int i){tdm_screen_light_begin(i);}
void td_screen_light_end(void){tdm_screen_light_end();}
long td_color_lookup(long p,long a,long b){return tdm_color_lookup(p,a,b);}
long td_sprite_color_palette(long p,long a,long b){return tdm_sprite_color_palette(p,a,b);}
int td_light_steps(double x,double y,double z,short s){return tdm_light_steps(x,y,z,s);}
int td_lights_active(void){return tdm_lights_active();}
int td_wall_light(long x,long y){return tdm_wall_light(x,y);}
int td_flat_light(long x,long y){return tdm_flat_light(x,y);}
long td_slope_palettes(long x,long top,long bottom,long original,long pal){return tdm_slope_palettes(x,top,bottom,original,pal);}
void td_test_light_view(void){tdms_check();tdm_test_light_view();}
int td_draw_flat_span(const TDFlatSpan *s){return tdm_draw_flat_span(s);}
int td_draw_wall_column(const TDWallColumn *s){return tdm_draw_wall_column(s);}
int td_draw_wall_columns(const TDWallColumn *s,int n){return tdm_draw_wall_columns(s,n);}
int td_wall_batch_size(void){tdms_check();return tdm_wall_batch_size();}
int td_draw_art_sprite(const TDArtSprite *s){return tdm_draw_art_sprite(s);}
