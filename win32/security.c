/* Cached, per-monitor camera feeds and emission. GPL-2.0-or-later. */
#include "duke3d.h"
typedef struct {unsigned char *pixels;int tile,camera,bytes,allocated,ready;long tick,seen;} TDMonitor;
static TDMonitor monitors[MAXSPRITES];
static short monitor_ids[MAXSPRITES];
static int monitor_count,rendering,swapped_tile=-1;
static long swapped_pointer;
static unsigned long screen_updates,screen_reuses;
static int td_monitor_camera(int index)
{
    int i,owner=sprite[index].owner;
    if(owner>=0&&owner<MAXSPRITES&&sprite[owner].statnum<MAXSTATUS&&sprite[owner].picnum==CAMERA1)return owner;
    for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum<MAXSTATUS&&sprite[i].picnum==CAMERA1&&sprite[i].lotag==sprite[index].hitag)return i;
    return -1;
}
int td_security_has_frame(int index){return index>=0&&index<MAXSPRITES&&monitors[index].ready&&monitors[index].tile==sprite[index].picnum;}
static void td_monitor_render(int index,int camera)
{
    TDMonitor *m=&monitors[index];int tile=sprite[index].picnum,i;long original;unsigned char *p;
    if(rendering||camera<0||(tile!=VIEWSCREEN&&tile!=VIEWSCREEN2))return;
    if(!waloff[tile])loadtile(tile);
    if(!m->pixels){
        m->bytes=(long)tilesizx[tile]*tilesizy[tile];if(m->bytes<=0)return;
        m->allocated=m->bytes+MAXXDIM*max(tilesizx[tile],tilesizy[tile])+4096;
        m->pixels=malloc(m->allocated);if(!m->pixels)return;
        memset(m->pixels,0x5a,m->allocated);memcpy(m->pixels,(void *)waloff[tile],m->bytes);
    }
    rendering=1;original=waloff[tile];waloff[tile]=(long)m->pixels;td_screen_light_begin(index);
    xyzmirror((short)camera,(short)tile);
    td_screen_light_end();waloff[tile]=original;rendering=0;
    if(td_verifying){for(i=m->bytes;i<m->allocated;i++)if(m->pixels[i]!=0x5a){fputs("Cached security feed exceeded tile storage\n",stderr);exit(3);}}
    m->tile=tile;m->camera=camera;m->tick=totalclock;m->ready=1;screen_updates++;
}
void td_security_level(void)
{
    int i,camera;
    for(i=0;i<MAXSPRITES;i++)if(monitors[i].pixels)free(monitors[i].pixels);
    memset(monitors,0,sizeof(monitors));monitor_count=0;rendering=0;swapped_tile=-1;screen_updates=screen_reuses=0;
    td_screen_light_reset();td_frame_lights();
    for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum<MAXSTATUS&&(sprite[i].picnum==VIEWSCREEN||sprite[i].picnum==VIEWSCREEN2)&&sprite[i].xrepeat&&sprite[i].yrepeat){
        monitor_ids[monitor_count++]=(short)i;camera=td_monitor_camera(i);
        if(camera>=0)td_monitor_render(i,camera);
        td_loading_messages();
    }
    printf("Security feed cache: %d monitors initialized before lighting bake\n",monitor_count);
}
void td_security_update(void)
{
    int n,index,camera,best=-1,best_camera=-1;long age,best_age=-1;double dx,dy,dz,radius;TDMonitor *m;struct player_struct *p=&ps[screenpeek];
    if(rendering||(p->gm&MODE_MENU))return;
    radius=max(2048.0,2048.0*td_light_bleed/100.0)+512;
    for(n=0;n<monitor_count;n++){
        index=monitor_ids[n];m=&monitors[index];
        if(sprite[index].statnum>=MAXSTATUS||(sprite[index].picnum!=VIEWSCREEN&&sprite[index].picnum!=VIEWSCREEN2)||!sprite[index].xrepeat||!sprite[index].yrepeat)continue;
        dx=sprite[index].x-p->posx;dy=sprite[index].y-p->posy;dz=(sprite[index].z-p->posz)/16.0;
        if(dx*dx+dy*dy+dz*dz>radius*radius&&(!m->seen||totalclock-m->seen>24))continue;
        camera=td_monitor_camera(index);if(camera<0)continue;age=totalclock-m->tick;
        if(!m->ready||camera!=m->camera)age=0x3fffffff;
        if(age>=12&&age>best_age){best=index;best_camera=camera;best_age=age;}
    }
    if(best>=0)td_monitor_render(best,best_camera);
}
void td_security_refresh(int index,int camera,int tile)
{
    TDMonitor *m;if(index<0||index>=MAXSPRITES)return;m=&monitors[index];camera=td_monitor_camera(index);
    /* Scheduled refreshes supply the normal cadence. The classic near-screen
       callback only needs immediate work after a channel change/cache miss. */
    if(camera>=0&&(!m->ready||m->camera!=camera))td_monitor_render(index,camera);
}
void td_security_sprite_begin(const void *render_sprite)
{
    const spritetype *s=render_sprite;TDMonitor *m;int index=s->owner;
    if(rendering||swapped_tile>=0||(s->picnum!=VIEWSCREEN&&s->picnum!=VIEWSCREEN2)||!td_security_has_frame(index))return;
    m=&monitors[index];m->seen=totalclock;swapped_tile=s->picnum;swapped_pointer=waloff[swapped_tile];
    waloff[swapped_tile]=(long)m->pixels;td_texture_invalidate(swapped_tile);screen_reuses++;
}
void td_security_sprite_end(void)
{
    if(swapped_tile<0)return;waloff[swapped_tile]=swapped_pointer;swapped_tile=-1;
}
void td_security_report(void){printf("Security cache: camera_updates=%lu cached_sprite_draws=%lu monitors=%d\n",screen_updates,screen_reuses,monitor_count);}
