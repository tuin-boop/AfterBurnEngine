/* Doom Retro blood adapted to the original Duke/Build renderer.
   Source algorithms: Brad Harding, Doom Retro p_mobj.c/p_inter.c,
   GPL-3.0-or-later. See docs/RETRO-BLOOD.md and win32/licenses.
   Cosmetic state never consumes Duke's gameplay RNG or thinker slots. */
#include "duke3d.h"
#include <math.h>
#include "retro_blood_art.h"
/* The released Build headers omit prototypes for these original entry points. */
long mulscale14(long,long);
int updatesector(long,long,short *);
int getzsofslope(short,long,long,long *,long *);
int setsprite(short,long,long,long);
int getclosestcol(long,long,long);
int cansee(long,long,long,short,long,long,long,short);
int deletesprite(short);
int insertsprite(short,short);
extern long globalposx,globalposy,globalposz,halfxdimen;
extern long globalhoriz,xdimenscale,xdimen,ydimen;
extern short globalang;
#define TD_BLOOD_LIMIT 131072
#define TD_DROP_LIMIT 4096
#define TD_BLOOD_TILE 6040
#define TD_ENHANCED_TILE 6076
#define TD_BLOOD_HEIGHT 16
#define TD_BLOOD_CELLS 8192
int td_blood_style,td_blood_corpse_gibs;
int td_blood_fast_spans=1;
extern char *transluc;
extern long asm1,asm2;
void td_blood_mask_55(long,long,long,long,long,long);
#pragma aux td_blood_mask_55 parm [eax] [ebx] [esi] [edx] [edi] [ecx] modify [eax esi edx edi];
void td_blood_mask_66(long,long,long,long,long,long);
#pragma aux td_blood_mask_66 parm [eax] [ebx] [esi] [edx] [edi] [ecx] modify [eax esi edx edi];
void td_blood_mask_33(long,long,long,long,long,long);
#pragma aux td_blood_mask_33 parm [eax] [ebx] [esi] [edx] [edi] [ecx] modify [eax esi edx edi];
void td_blood_mask_54(long,long,long,long,long,long);
#pragma aux td_blood_mask_54 parm [eax] [ebx] [esi] [edx] [edi] [ecx] modify [eax esi edx edi];
void td_blood_hline(const unsigned char *texture,unsigned long u,unsigned long v,unsigned long du,unsigned long dv,int count,unsigned char *destination,int xb,int yb,const unsigned char *lookup,int transparent)
{
    int sx=32-xb,sy=32-yb;unsigned int texel,color;
    if(count<=0)return;
    if(!transparent&&td_blood_fast_spans){
        asm1=(long)du;asm2=(long)dv;
        switch(xb*16+yb){
        case 0x55:td_blood_mask_55(count,(long)lookup,(long)u,(long)v,(long)destination,(long)texture);return;
        case 0x66:td_blood_mask_66(count,(long)lookup,(long)u,(long)v,(long)destination,(long)texture);return;
        case 0x33:td_blood_mask_33(count,(long)lookup,(long)u,(long)v,(long)destination,(long)texture);return;
        case 0x54:td_blood_mask_54(count,(long)lookup,(long)u,(long)v,(long)destination,(long)texture);return;
        }
    }
    while(count--){
        texel=texture[((u>>sx)<<yb)|(v>>sy)];
        if(texel!=255){color=lookup[texel];*destination=transparent?(unsigned char)transluc[((unsigned int)*destination<<8)|color]:(unsigned char)color;}
        u+=du;v+=dv;destination++;
    }
}
typedef struct {long x,y,z;int next,prev,cell,next_cell,prev_cell;short sect,angle;unsigned char variant,tint,repeat;} TDBloodMark;
typedef struct {long x,y;int head,next_hash,prev_hash,next_sector,prev_sector,free_next,hash,count;short sect;} TDBloodCell;
typedef struct {double x,y,z,oldx,oldy,oldz,vx,vy,vz;short sect,tics,state;unsigned char tint,active;} TDBloodDrop;
typedef struct {long x,y,z;short tile,remaining;unsigned char seen;} TDBloodCorpse;
static TDBloodMark *marks;
static TDBloodCell *cells;
static int cell_hash[TD_BLOOD_CELLS],sector_cells[MAXSECTORS],free_cell;
static TDBloodDrop drops[TD_DROP_LIMIT];
static TDBloodCorpse corpses[MAXSPRITES];
static int sector_marks[MAXSECTORS],mark_count,mark_cursor,drop_cursor,last_style=-1,art_ready,gib_guard;
static int verification_corpse=-1;
static unsigned long visual_rng=0x9e3779b9UL,hit_count,gib_count,splat_count,draw_count,overflow_count,blast_count;
static long last_clock,tick_credit,last_gib[MAXSPRITES];
static unsigned char art[36][8*2*TD_BLOOD_HEIGHT];
static unsigned char enhanced_art[27][64*64];
static unsigned char *blood_palettes[3];
static unsigned char blood_palette_ids[3];
static double blood_build_ms,blood_raster_ms,blood_raster_start;
static unsigned long blood_views,blood_rasters;
static int blood_raster_active;
static int blood_culling=1;
static unsigned long combat_hits,air_draws,fpu_errors;
static void td_blood_fpu_env(void *);
#pragma aux td_blood_fpu_env = "fnstenv [eax]" "fldenv [eax]" parm [eax] modify exact [];
static unsigned long td_blood_fpu_state(void){unsigned long env[7];td_blood_fpu_env(env);return (env[2]<<16)|(env[1]&65535);}
static void td_blood_fpu_check(unsigned long before,const char *label)
{
    unsigned long after=td_blood_fpu_state();
    if((before>>16)!=(after>>16)||(!(before&64)&&(after&64))){if(fpu_errors++<8)printf("Blood FPU change %s: before=%08lx after=%08lx\n",label,before,after);}
}
void td_blood_combat_verify(void)
{
    static int target=-1;static long next_hit;struct player_struct *p=&ps[0];short sect=p->cursectnum,shot;long x,y,cz,fz,range=768;char *distance=getenv("TUINDUKE_TEST_MONSTER_DISTANCE");
    if(!td_verifying||!td_verification_ready||(!getenv("TUINDUKE_BLOOD_COMBAT")&&!distance))return;
    if(distance){range=max(128,min(30000,atol(distance)));if(getenv("TUINDUKE_TEST_MONSTER_ANGLE"))p->ang=p->oang=myang=omyang=atol(getenv("TUINDUKE_TEST_MONSTER_ANGLE"))&2047;}
    ud.god=1;td_notarget=1;
    x=p->posx+mulscale14(range,sintable[(p->ang+512)&2047]);y=p->posy+mulscale14(range,sintable[p->ang]);updatesector(x,y,&sect);if(sect<0)return;
    if(target<0){target=spawn(p->i,LIZTROOPSTAYPUT);getzsofslope(sect,x,y,&cz,&fz);if(distance)printf("Distance monster: range=%ld position=%ld,%ld sector=%d line_of_sight=%d\n",range,x,y,sect,cansee(p->posx,p->posy,p->posz,p->cursectnum,x,y,fz-(40<<7),sect));}
    if(target<0||sprite[target].statnum>=MAXSTATUS){fputs("Combat target disappeared\n",stderr);exit(3);}
    getzsofslope(sect,x,y,&cz,&fz);setsprite(target,x,y,fz);sprite[target].extra=10000;sprite[target].cstat=257;sprite[target].xrepeat=sprite[target].yrepeat=40;
    if(distance&&!getenv("TUINDUKE_BLOOD_COMBAT"))return;
    if(totalclock>=next_hit){
        next_hit=totalclock+12;shot=spawn(p->i,SHOTSPARK1);sprite[shot].extra=20;sprite[shot].ang=p->ang;sprite[shot].owner=p->i;
        sound(PISTOL_FIRE);checkhitsprite((short)target,shot);combat_hits++;
    }
}
static int verification_phase=-1,verification_base_angle,verification_camera_ready,verification_storage_errors;
static unsigned long verification_hash,verification_draws[3],verification_views[3];
void td_blood_camera_verify(int frame)
{
    unsigned long hash=2166136261UL;unsigned char *p=(unsigned char *)marks;long n=mark_count*sizeof(*marks),i;struct player_struct *player=&ps[0];
    if(!td_verifying||!getenv("TUINDUKE_BLOOD_TURN_SWEEP"))return;
    for(i=0;i<n;i++)hash=(hash^p[i])*16777619UL;
    if(!verification_camera_ready){verification_camera_ready=1;verification_base_angle=player->ang;verification_hash=hash;}
    else if(hash!=verification_hash)verification_storage_errors++;
    verification_phase=(frame/8)%3;
    player->ang=player->oang=myang=omyang=(verification_base_angle+(verification_phase==1?1024:0))&2047;
}
void td_blood_sprite_begin(const void *source){const spritetype *s=source;if(td_verifying&&s->picnum>=TD_BLOOD_TILE&&s->picnum<TD_ENHANCED_TILE+27){blood_raster_active=1;blood_raster_start=td_profile_ms();}}
void td_blood_sprite_end(void){if(blood_raster_active){blood_raster_ms+=td_profile_ms()-blood_raster_start;blood_rasters++;blood_raster_active=0;}}
static unsigned long td_blood_random(void){visual_rng^=visual_rng<<13;visual_rng^=visual_rng>>17;visual_rng^=visual_rng<<5;return visual_rng;}
static int td_blood_range(int low,int high){return low+(int)(td_blood_random()%(unsigned long)(high-low+1));}
static int td_blood_subrandom(void){return td_blood_range(0,255)-td_blood_range(0,255);}
static int td_blood_tint(const spritetype *s){return s->pal==6?2:(s->pal==1?1:0);}
static int td_blood_actor(const spritetype *s){return s->picnum==APLAYER||s->picnum==DUKELYINGDEAD||(badguy((spritetype *)s)&&s->picnum!=DRONE&&s->picnum!=ROTATEGUN);}
static int td_blood_corpse_actor(const spritetype *s){return td_blood_actor(s)&&s->picnum!=APLAYER&&s->picnum!=RAT&&s->picnum!=EGG;}
static int td_blood_allowed(void){return td_blood_style>0&&ud.lockout==0;}
static void td_blood_art(void)
{
    int tint,v,x,y,w,h,tile,color,level,row,index;unsigned char tones[16];double shade,r,g,b;if(art_ready)return;art_ready=1;
    if(td_verifying&&getenv("TUINDUKE_BLOOD_LEGACY_SPANS"))td_blood_fast_spans=atoi(getenv("TUINDUKE_BLOOD_LEGACY_SPANS"))==0;
    if(td_verifying&&getenv("TUINDUKE_BLOOD_CULL"))blood_culling=atoi(getenv("TUINDUKE_BLOOD_CULL"))!=0;
    for(tint=0;tint<3;tint++){
        color=getclosestcol(td_retro_rgb[tint][0]*63/255,td_retro_rgb[tint][1]*63/255,td_retro_rgb[tint][2]*63/255);
        for(v=0;v<12;v++){
            tile=TD_BLOOD_TILE+tint*12+v;w=td_retro_sizes[v][0];h=td_retro_sizes[v][1]*TD_BLOOD_HEIGHT;
            memset(art[tint*12+v],255,sizeof(art[0]));
            for(x=0;x<w;x++)for(y=0;y<h;y++)art[tint*12+v][(x+(8-w)/2)*h+y]=td_retro_masks[v][(y/TD_BLOOD_HEIGHT)*w+x]==255?255:(unsigned char)color;
            tilesizx[tile]=8;tilesizy[tile]=h;picanm[tile]=0;waloff[tile]=(long)art[tint*12+v];walock[tile]=255;
            w=8;
            picsiz[tile]=0;while((1<<(((unsigned char)picsiz[tile]&15)+1))<=w)picsiz[tile]++;
            while((1<<(((unsigned char)picsiz[tile]>>4)+1))<=h)picsiz[tile]+=16;
        }
        for(level=0;level<16;level++){
            double r=tint==0?1.0:tint==1?0.12:0.22,g=tint==2?1.0:0.04,b=tint==1?1.0:0.02;
            tones[level]=(unsigned char)getclosestcol((int)(r*(18+level*1.4)),(int)(g*(18+level*1.4)),(int)(b*(18+level*1.4)));
        }
        for(v=0;v<9;v++){
            tile=TD_ENHANCED_TILE+tint*9+v;w=td_enhanced_sizes[v][0];h=td_enhanced_sizes[v][1];
            for(x=0;x<w;x++)for(y=0;y<h;y++){color=td_enhanced_masks[v][y*w+x];enhanced_art[tint*9+v][x*h+y]=color==255?255:tones[color];}
            tilesizx[tile]=w;tilesizy[tile]=h;picanm[tile]=0;waloff[tile]=(long)enhanced_art[tint*9+v];walock[tile]=255;
            picsiz[tile]=0;while((1<<(((unsigned char)picsiz[tile]&15)+1))<=w)picsiz[tile]++;
            while((1<<(((unsigned char)picsiz[tile]>>4)+1))<=h)picsiz[tile]+=16;
        }
        /* Matte blood has a hue-preserving shade ramp. Reusing the additive
           light palette made it glow, and generic dark rows turned red brown. */
        blood_palette_ids[tint]=0;
        if(!palookup[248+tint]){
            blood_palettes[tint]=malloc(numpalookups<<8);if(!blood_palettes[tint])continue;
            for(row=0;row<numpalookups;row++){
                memcpy(blood_palettes[tint]+row*256,palookup[0]+row*256,256);
                shade=max(0.18,1.0-row/38.0);
                for(level=-1;level<16;level++){
                    index=level<0?getclosestcol(td_retro_rgb[tint][0]*63/255,td_retro_rgb[tint][1]*63/255,td_retro_rgb[tint][2]*63/255):tones[level];
                    r=(unsigned char)palette[index*3]*shade;g=(unsigned char)palette[index*3+1]*shade;b=(unsigned char)palette[index*3+2]*shade;
                    blood_palettes[tint][row*256+index]=(unsigned char)getclosestcol((int)r,(int)g,(int)b);
                }
            }
            palookup[248+tint]=(char *)blood_palettes[tint];blood_palette_ids[tint]=(unsigned char)(248+tint);
        }
    }
}
static int td_blood_storage(void)
{
    int i;if(marks)return 1;
    marks=malloc(TD_BLOOD_LIMIT*sizeof(*marks));cells=malloc(TD_BLOOD_LIMIT*sizeof(*cells));
    if(!marks||!cells){free(marks);free(cells);marks=NULL;cells=NULL;return 0;}
    for(i=0;i<TD_BLOOD_LIMIT;i++)cells[i].free_next=i+1<TD_BLOOD_LIMIT?i+1:-1;free_cell=0;return 1;
}
void td_blood_level(void)
{
    int i;mark_count=mark_cursor=drop_cursor=0;memset(drops,0,sizeof(drops));memset(corpses,0,sizeof(corpses));
    if(td_blood_style&&palookup[0]){td_blood_storage();td_blood_art();}
    for(i=0;i<MAXSECTORS;i++)sector_marks[i]=sector_cells[i]=-1;for(i=0;i<TD_BLOOD_CELLS;i++)cell_hash[i]=-1;
    free_cell=0;if(cells)for(i=0;i<TD_BLOOD_LIMIT;i++)cells[i].free_next=i+1<TD_BLOOD_LIMIT?i+1:-1;
    for(i=0;i<MAXSPRITES;i++)last_gib[i]=-120;
    last_clock=totalclock;tick_credit=0;last_style=td_blood_style;visual_rng=0x9e3779b9UL^(ud.volume_number*11+ud.level_number+1);
    hit_count=gib_count=splat_count=draw_count=overflow_count=blast_count=0;
    blood_build_ms=blood_raster_ms=0;blood_views=blood_rasters=0;
}
static void td_blood_unlink_cell(TDBloodMark *m)
{
    TDBloodCell *c=&cells[m->cell];
    if(m->prev_cell>=0)marks[m->prev_cell].next_cell=m->next_cell;else c->head=m->next_cell;
    if(m->next_cell>=0)marks[m->next_cell].prev_cell=m->prev_cell;
    if(--c->count)return;
    if(c->prev_hash>=0)cells[c->prev_hash].next_hash=c->next_hash;else cell_hash[c->hash]=c->next_hash;
    if(c->next_hash>=0)cells[c->next_hash].prev_hash=c->prev_hash;
    if(c->prev_sector>=0)cells[c->prev_sector].next_sector=c->next_sector;else sector_cells[c->sect]=c->next_sector;
    if(c->next_sector>=0)cells[c->next_sector].prev_sector=c->prev_sector;
    c->free_next=free_cell;free_cell=m->cell;
}
static void td_blood_link_cell(int index)
{
    TDBloodMark *m=&marks[index];long x=m->x>>9,y=m->y>>9;unsigned long hash=((unsigned long)x*73856093UL^(unsigned long)y*19349663UL^(unsigned long)m->sect*83492791UL)&(TD_BLOOD_CELLS-1);
    int id;TDBloodCell *c;
    for(id=cell_hash[hash];id>=0;id=cells[id].next_hash)if(cells[id].x==x&&cells[id].y==y&&cells[id].sect==m->sect)break;
    if(id<0){
        id=free_cell;c=&cells[id];free_cell=c->free_next;c->x=x;c->y=y;c->sect=m->sect;c->count=0;c->head=-1;c->hash=(int)hash;
        c->prev_hash=-1;c->next_hash=cell_hash[hash];if(c->next_hash>=0)cells[c->next_hash].prev_hash=id;cell_hash[hash]=id;
        c->prev_sector=-1;c->next_sector=sector_cells[m->sect];if(c->next_sector>=0)cells[c->next_sector].prev_sector=id;sector_cells[m->sect]=id;
    }
    c=&cells[id];m->cell=id;m->prev_cell=-1;m->next_cell=c->head;if(c->head>=0)marks[c->head].prev_cell=index;c->head=index;c->count++;
}
static int td_blood_floor(long x,long y,long maximum,short sect,int tint)
{
    TDBloodMark *m;long cz,fz;int limit=td_blood_style==2?320:TD_BLOOD_LIMIT;
    updatesector(x,y,&sect);if(sect<0||sector[sect].lotag==1||sector[sect].lotag==2||(sector[sect].floorstat&1))return 0;
    getzsofslope(sect,x,y,&cz,&fz);if(fz<maximum-256||fz-cz<64)return 0;
    if(!td_blood_storage())return 0;
    m=&marks[mark_cursor];
    if(mark_count==limit){
        td_blood_unlink_cell(m);
        if(m->prev>=0)marks[m->prev].next=m->next;else sector_marks[m->sect]=m->next;
        if(m->next>=0)marks[m->next].prev=m->prev;
    }else mark_count++;
    m->x=x;m->y=y;m->z=fz-16;m->sect=sect;m->variant=td_blood_style==2?td_blood_range(1,4):td_blood_range(0,11);m->tint=(unsigned char)tint;m->angle=(short)(td_blood_random()&2047);m->repeat=(unsigned char)td_blood_range(16,24);
    m->prev=-1;m->next=sector_marks[sect];if(m->next>=0)marks[m->next].prev=mark_cursor;sector_marks[sect]=mark_cursor;
    td_blood_link_cell(mark_cursor);
    mark_cursor=(mark_cursor+1)%limit;splat_count++;return 1;
}
static void td_blood_add(double x,double y,double z,short sect,double vx,double vy,double vz,int damage,int tint)
{
    TDBloodDrop *d=&drops[drop_cursor];drop_cursor=(drop_cursor+1)%TD_DROP_LIMIT;
    d->x=d->oldx=x;d->y=d->oldy=y;d->z=d->oldz=z;d->sect=sect;d->vx=vx;d->vy=vy;d->vz=vz;d->tint=(unsigned char)tint;
    d->state=damage<9?2:damage<=12?1:0;d->tics=d->state?8:max(1,8-(td_blood_random()&3));d->active=1;
}
void td_blood_hit(short target,short projectile)
{
    spritetype *s,*p;int count,blood,damage,i,momentum,angle,tint;double z;unsigned long fp=0;int probe=td_verifying&&getenv("TUINDUKE_BLOOD_COMBAT")!=NULL;
    if(!td_blood_allowed()||target<0||target>=MAXSPRITES||projectile<0||projectile>=MAXSPRITES)return;
    s=&sprite[target];p=&sprite[projectile];if(s->statnum>=MAXSTATUS||!td_blood_actor(s)||s->extra<=0||p->picnum==FREEZEBLAST||p->owner==target)return;
    if(probe)fp=td_blood_fpu_state();
    damage=max(1,p->extra);blood=(damage>>2)+1;count=min(blood,128);angle=(p->ang+1024)&2047;tint=td_blood_tint(s);
    z=max(s->z-(long)tilesizy[s->picnum]*s->yrepeat*4,s->z-(24L<<8));
    for(i=0;i<count;i++){
        momentum=count==1?blood:blood-i*(blood-1)/(count-1);
        td_blood_add(s->x+td_blood_range(-32,32),s->y+td_blood_range(-32,32),z+td_blood_subrandom()*4,s->sectnum,
            sintable[(angle+512)&2047]/16384.0*momentum*4,sintable[angle]/16384.0*momentum*4,-(2+momentum/6)*256.0,damage,tint);
        angle=(angle+(long)(td_blood_subrandom()*(0x002C62C6UL*(2048.0/4294967296.0))))&2047;
    }hit_count++;if(probe)td_blood_fpu_check(fp,"hit");
}
void td_blood_gib(const void *source)
{
    const spritetype *s=source;int i,index=(int)(s-sprite),tint;
    if(!td_blood_allowed()||gib_guard||index<0||index>=MAXSPRITES||!td_blood_actor(s)||totalclock-last_gib[index]<4)return;
    last_gib[index]=totalclock;tint=td_blood_tint(s);
    for(i=0;i<30;i++)td_blood_add(s->x,s->y,s->z-(16L<<8),s->sectnum,td_blood_range(2,8)*16,td_blood_range(-8,8)*16,-td_blood_range(-8,8)*256,20,tint);
    gib_count++;
}
void td_blood_explosion(short explosion,short origin)
{
    int i,damage,free_slots=0;long distance,seed;double dx,dy;short stat;spritetype *s,*p;
    if(!td_blood_allowed()||!td_blood_corpse_gibs||ud.multimode>1||ud.recstat||origin<0||origin>=MAXSPRITES||explosion<0||explosion>=MAXSPRITES||sprite[explosion].picnum!=EXPLOSION2)return;
    p=&sprite[origin];if(p->picnum!=RPG&&p->picnum!=HEAVYHBOMB&&p->picnum!=EXPLODINGBARREL&&p->picnum!=SEENINE&&p->picnum!=OOZFILTER)return;
    for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum>=MAXSTATUS)free_slots++;
    for(i=0;i<MAXSPRITES&&free_slots>=8;i++){
        if(verification_corpse>=0&&i!=verification_corpse)continue;
        s=&sprite[i];stat=s->statnum;if(stat>=MAXSTATUS||!td_blood_corpse_actor(s)||s->extra>0||!s->xrepeat||(s->cstat&32768))continue;
        dx=s->x-p->x;dy=s->y-p->y;distance=(long)(sqrt(dx*dx+dy*dy)/16.0);damage=max(128,p->extra)-(int)distance;
        if(distance>=128||damage<25||!cansee(p->x,p->y,p->z,p->sectnum,s->x,s->y,s->z-(8L<<8),s->sectnum))continue;
        td_blood_gib(s);seed=randomseed;randomseed=(long)td_blood_random();gib_guard=1;
        guts(s,JIBS1,1,myconnectindex);guts(s,JIBS2,1,myconnectindex);guts(s,JIBS3,2,myconnectindex);guts(s,JIBS5,2,myconnectindex);
        visual_rng=(unsigned long)randomseed;randomseed=seed;gib_guard=0;deletesprite(i);free_slots-=5;blast_count++;
    }
}
static void td_blood_tick_once(void)
{
    int i,j,x1,y1,x2,y2,amount,tint,radius;short sect;long x,y,z,cz,fz;TDBloodDrop *d;TDBloodCorpse *c;spritetype *s;
    for(i=0;i<TD_DROP_LIMIT;i++)if(drops[i].active){
        d=&drops[i];d->oldx=d->x;d->oldy=d->y;d->oldz=d->z;x=(long)(d->x+d->vx);y=(long)(d->y+d->vy);z=(long)(d->z+d->vz);sect=d->sect;
        updatesector(x,y,&sect);
        if(sect<0||!cansee((long)d->x,(long)d->y,(long)d->z,d->sect,x,y,(long)d->z,sect)){d->vx=d->vy=0;x=(long)d->x;y=(long)d->y;sect=d->sect;}
        getzsofslope(sect,x,y,&cz,&fz);d->x=x;d->y=y;d->z=z;d->sect=sect;
        if(z>=fz){
            td_blood_floor(x,y,fz,sect,d->tint);x1=td_blood_range(-5,5);y1=td_blood_range(-5,5);
            do{x2=td_blood_range(-5,5);}while(x2==x1);do{y2=td_blood_range(-5,5);}while(y2==y1);
            td_blood_floor(x+x1*16,y+y1*16,fz,sect,d->tint);td_blood_floor(x-x2*16,y-y2*16,fz,sect,d->tint);d->active=0;continue;
        }
        if(z<cz+16){d->z=cz+16;if(d->vz<0)d->vz=0;}
        d->vz=d->vz==0?512:d->vz+256;
        if(--d->tics<=0){if(++d->state>=3)d->active=0;else d->tics=8;}
    }
    for(i=0;i<MAXSPRITES;i++){
        s=&sprite[i];c=&corpses[i];
        /* Rats and unhatched eggs legitimately have zero health while alive.
           Health alone must not turn them into moving blood-splat emitters. */
        if(s->statnum>=MAXSTATUS||!td_blood_corpse_actor(s)||s->extra>0||(s->cstat&32768)||!s->xrepeat){c->seen=0;continue;}
        tint=td_blood_tint(s);radius=max(16,(long)tilesizx[s->picnum]*s->xrepeat/8);getzsofslope(s->sectnum,s->x,s->y,&cz,&fz);
        if(!c->seen||c->tile!=s->picnum){
            c->seen=1;c->tile=s->picnum;c->remaining=512;amount=min(512,td_blood_range(150,200)+radius/16);
            for(j=0;j<amount;j++)if(td_blood_floor(s->x+td_blood_range(-radius,radius),s->y+td_blood_range(-radius,radius),fz,s->sectnum,tint)){
                c->remaining--;if(td_blood_style==2)marks[(mark_cursor+319)%320].variant=(unsigned char)td_blood_range(5,7);
            }
            if(td_blood_style==2&&td_blood_floor(s->x,s->y,fz,s->sectnum,tint)){marks[(mark_cursor+319)%320].variant=0;marks[(mark_cursor+319)%320].repeat=40;}
        }else if(s->z>=fz-512&&c->remaining){
            amount=min(8,(int)((labs(s->x-c->x)+labs(s->y-c->y))/4));
            for(j=0;j<amount&&c->remaining;j++)if(td_blood_floor(s->x+td_blood_range(-radius,radius),s->y+td_blood_range(-radius,radius),fz,s->sectnum,tint))c->remaining--;
        }c->x=s->x;c->y=s->y;c->z=s->z;
    }
}
void td_blood_tick(void)
{
    long delta;if(last_style!=td_blood_style)td_blood_level();if(!td_blood_allowed()){last_clock=totalclock;return;}
    delta=totalclock-last_clock;last_clock=totalclock;if(delta<0||delta>120){tick_credit=0;return;}tick_credit+=delta*35;
    while(tick_credit>=120){td_blood_tick_once();tick_credit-=120;}
}
static spritetype *td_blood_temp(void)
{
    spritetype *s;if(spritesortcnt>=MAXSPRITESONSCREEN){overflow_count++;return NULL;}s=&tsprite[spritesortcnt++];memset(s,0,sizeof(*s));s->owner=ps[screenpeek].i;s->statnum=99;s->extra=-1;return s;
}
static int td_blood_visible(long x,long y,long z,long radius,long half_z,int angle,long half_w,long half_h)
{
    typedef signed __int64 Wide;
    int i,common=31,mask,count=angle<0?8:4;long px,py,pz,dx,dy,a,b;
    long c=sintable[(globalang+512)&2047],sn=sintable[globalang&2047],ac=0,as=0;
    Wide depth,across,vertical,ry;
    if(!blood_culling)return 1;
    if(angle>=0){ac=sintable[(angle+512)&2047];as=sintable[angle&2047];half_w++;half_h++;}
    else{radius++;half_z++;}
    for(i=0;i<count;i++){
        if(angle<0){px=x+((i&1)?radius:-radius);py=y+((i&2)?radius:-radius);pz=z+((i&4)?half_z:-half_z);}
        else{
            a=(i&1)?half_w:-half_w;b=(i&2)?half_h:-half_h;
            px=x+(long)((-(Wide)a*as+(Wide)b*ac)>>14);py=y+(long)(((Wide)a*ac+(Wide)b*as)>>14);pz=z;
        }
        dx=px-globalposx;dy=py-globalposy;
        depth=(((Wide)dx*c+(Wide)dy*sn)>>10);depth=(depth*viewingrange)>>16;
        if(depth<=0)mask=1;
        else{
            across=(((Wide)dy*c-(Wide)dx*sn)>>10)*halfxdimen;
            ry=(Wide)(pz-globalposz)*yxaspect/(320L<<8);
            vertical=ry*xdimen+(Wide)globalhoriz*2*depth;
            mask=(across<-(Wide)(halfxdimen+2)*depth?2:0)|(across>(Wide)(halfxdimen+2)*depth?4:0)
                |(vertical<-4*depth?8:0)|(vertical>(Wide)(ydimen+2)*2*depth?16:0);
        }
        common&=mask;if(!common)return 1;
    }
    return 0;
}
static void td_blood_render_impl(void)
{
    int i,sect,index,cell,w,h,repeat,tile;double dx,dy,depth,across,height,footprint,focal,pixel;long cz,fz;spritetype *s;TDBloodMark *m;TDBloodDrop *d;
    if(!td_blood_allowed())return;td_blood_art();
    for(i=0;i<spritesortcnt;i++){
        s=&tsprite[i];tile=s->picnum;
        if(tile==BLOOD||(tile>=BLOODSPLAT1&&tile<=BLOODSPLAT4)||(tile>=WALLBLOOD1&&tile<=WALLBLOOD8)||(tile==BLOODPOOL&&s->pal!=4))s->xrepeat=s->yrepeat=0;
    }
    focal=max(1.0,halfxdimen*65536.0/viewingrange);
    for(sect=0;sect<numsectors;sect++)if(gotsector[sect>>3]&(1<<(sect&7))){
      for(cell=sector_cells[sect];cell>=0;cell=cells[cell].next_sector){
        dx=cells[cell].x*512+256-globalposx;dy=cells[cell].y*512+256-globalposy;
        depth=(dx*sintable[(globalang+512)&2047]+dy*sintable[globalang&2047])/16384.0;
        across=(-dx*sintable[globalang&2047]+dy*sintable[(globalang+512)&2047])/16384.0;
        /* 1536 bounds the cell diagonal plus the largest supported rotated
           decal. Reject entire offscreen cells without dropping stored marks. */
        if(depth+1536<0||fabs(across)>max(0.0,depth)*viewingrange/65536.0+1536*(1+viewingrange/65536.0))continue;
        {
            long low=0x7fffffff,high=(-2147483647L-1),cx=cells[cell].x*512+256,cy=cells[cell].y*512+256;int corner;
            if(!(sector[sect].floorstat&2))low=high=sector[sect].floorz;
            else for(corner=0;corner<4;corner++){getzsofslope(sect,cx+((corner&1)?1536:-1536),cy+((corner&2)?1536:-1536),&cz,&fz);low=min(low,fz);high=max(high,fz);}
            if(!td_blood_visible(cx,cy,low+(high-low)/2-16,1536,(high-low)/2.0+16,-1,0,0))continue;
        }
        for(index=cells[cell].head;index>=0;index=marks[index].next_cell){
            m=&marks[index];dx=m->x-globalposx;dy=m->y-globalposy;depth=(dx*sintable[(globalang+512)&2047]+dy*sintable[globalang&2047])/16384.0;
            across=(-dx*sintable[globalang&2047]+dy*sintable[(globalang+512)&2047])/16384.0;
            if(sector[sect].floorstat&2)getzsofslope(sect,m->x,m->y,&cz,&fz);else fz=sector[sect].floorz;
            height=(fz-16-globalposz)/16.0;if(height<=1)continue;
            w=td_blood_style==2?td_enhanced_sizes[m->variant][0]:td_retro_sizes[m->variant][0];h=td_blood_style==2?td_enhanced_sizes[m->variant][1]:td_retro_sizes[m->variant][1];pixel=max(1.0,depth/focal);
            footprint=td_blood_style==2?max(w,h)*m->repeat/4.0:max(8.0,depth*(floor(h*16.0/pixel)+1)*pixel/max(1.0,height-16));
            if(depth+footprint<0||fabs(across)>max(0.0,depth)*viewingrange/65536.0+w*16+footprint)continue;
            repeat=max(1,min(255,(int)(footprint*4/(h*TD_BLOOD_HEIGHT)+0.5)));
            if(!td_blood_visible(m->x,m->y,fz-16,0,0,td_blood_style==2?m->angle:globalang,td_blood_style==2?w*m->repeat/8.0:64.0,td_blood_style==2?h*m->repeat/8.0:h*TD_BLOOD_HEIGHT*repeat/8.0))continue;
            s=td_blood_temp();if(!s)return;
            s->x=m->x;s->y=m->y;s->z=fz-16;s->sectnum=sect;s->picnum=td_blood_style==2?TD_ENHANCED_TILE+m->tint*9+m->variant:TD_BLOOD_TILE+m->tint*12+m->variant;
            s->cstat=td_blood_style==2?32:32|2;s->ang=td_blood_style==2?m->angle:globalang;s->xrepeat=td_blood_style==2?m->repeat:64;s->yrepeat=td_blood_style==2?m->repeat:(unsigned char)repeat;s->pal=blood_palette_ids[m->tint];s->shade=0;draw_count++;
        }
      }
    }
    for(i=0;i<TD_DROP_LIMIT;i++)if(drops[i].active){
        double fraction=tick_credit/120.0,px,py,pz;
        d=&drops[i];if(!(gotsector[d->sect>>3]&(1<<(d->sect&7))))continue;
        px=d->oldx+(d->x-d->oldx)*fraction;py=d->oldy+(d->y-d->oldy)*fraction;pz=d->oldz+(d->z-d->oldz)*fraction;
        if(!td_blood_visible((long)px,(long)py,(long)pz,128,4096,-1,0,0))continue;
        s=td_blood_temp();if(!s)return;
        s->x=(long)px;s->y=(long)py;s->z=(long)pz;s->sectnum=d->sect;s->picnum=BLOOD;s->cstat=2|128;s->xrepeat=s->yrepeat=(unsigned char)(td_blood_style==2?24-d->state*6:8-d->state*2);s->pal=d->tint==2?6:0;s->shade=0;draw_count++;air_draws++;
    }
}
void td_blood_render(void){double start;unsigned long fp=0;int probe=td_verifying&&getenv("TUINDUKE_BLOOD_COMBAT")!=NULL;unsigned long before=draw_count;if(!td_blood_allowed())return;start=td_verifying?td_profile_ms():0;if(probe)fp=td_blood_fpu_state();td_blood_render_impl();if(probe)td_blood_fpu_check(fp,"render");if(td_verifying){blood_build_ms+=td_profile_ms()-start;blood_views++;if(verification_phase>=0){int phase=-1;if(globalang==((verification_base_angle+1024)&2047))phase=1;else if(globalang==verification_base_angle)phase=verification_phase==2?2:0;if(phase>=0){verification_draws[phase]+=draw_count-before;verification_views[phase]++;}}}}
void td_blood_report(void){if(td_verifying&&getenv("TUINDUKE_BLOOD_COMBAT")){printf("Blood combat: hits=%lu airborne_draws=%lu fpu_errors=%lu final_fpu=%08lx\n",combat_hits,air_draws,fpu_errors,td_blood_fpu_state());if(!combat_hits||(td_blood_style&&(!air_draws||fpu_errors))){fputs("Combat blood floating-point audit failed\n",stderr);exit(3);}}if(td_blood_style){printf("Blood style=%d hits=%lu gibs=%lu splats=%lu retained=%d draws=%lu visible_limit=%lu blast_corpses=%lu fast_spans=%d cull=%d\n",td_blood_style,hit_count,gib_count,splat_count,mark_count,draw_count,overflow_count,blast_count,td_blood_fast_spans,blood_culling);if(blood_views)printf("Blood profile: views=%lu build_ms=%.4f raster_ms=%.4f raster_calls=%lu\n",blood_views,blood_build_ms/blood_views,blood_raster_ms/blood_views,blood_rasters);
    if(verification_phase>=0){FILE *f=fopen("blood-visibility-check.txt","w");if(f){fprintf(f,"front_draws=%lu\naway_draws=%lu\nreturned_draws=%lu\nfront_views=%lu\naway_views=%lu\nreturned_views=%lu\nstored_marks=%d\nstorage_errors=%d\n",verification_draws[0],verification_draws[1],verification_draws[2],verification_views[0],verification_views[1],verification_views[2],mark_count,verification_storage_errors);fclose(f);}if(verification_storage_errors||!verification_draws[0]||!verification_draws[2]){fputs("Blood visibility/storage audit failed\n",stderr);exit(3);}}
}}
void td_blood_verify(void)
{
    int i,j,errors=0,style=td_blood_style,tint,active=0,count,slot=-1,projectile=-1,old_gibs=td_blood_corpse_gibs,old_network=ud.multimode,old_record=ud.recstat;
    long seed=randomseed,cz,fz,x,y;struct player_struct *p=&ps[0];short sect=p->cursectnum;spritetype saved_target,saved_projectile;FILE *f;
    if(!td_verifying)return;td_blood_style=1;td_blood_level();td_blood_art();
    for(i=0;i<36;i++){int tile=TD_BLOOD_TILE+i,w=td_retro_sizes[i%12][0],h=td_retro_sizes[i%12][1];if(tilesizx[tile]!=8||tilesizy[tile]!=h*TD_BLOOD_HEIGHT)errors++;
        for(j=0;j<w*h;j++)if(td_retro_masks[i%12][j]==255&&art[i][(j%w+(8-w)/2)*h*TD_BLOOD_HEIGHT+(j/w)*TD_BLOOD_HEIGHT]!=255)errors++;
    }
    for(i=MAXSPRITES-1;i>=0;i--)if(sprite[i].statnum>=MAXSTATUS){if(slot<0)slot=i;else{projectile=i;break;}}
    if(slot<0||projectile<0){fputs("Blood verifier needs two free slots\n",stderr);exit(3);}
    saved_target=sprite[slot];saved_projectile=sprite[projectile];
    sprite[slot]=sprite[p->i];sprite[slot].picnum=LIZTROOP;sprite[slot].extra=100;sprite[slot].statnum=1;sprite[slot].pal=0;
    sprite[projectile]=sprite[p->i];sprite[projectile].picnum=SHOTSPARK1;sprite[projectile].owner=p->i;sprite[projectile].extra=20;sprite[projectile].ang=p->ang;
    td_blood_hit((short)slot,(short)projectile);for(i=0;i<TD_DROP_LIMIT;i++)if(drops[i].active)active++;
    if(active!=6||hit_count!=1||randomseed!=seed)errors++;
    td_blood_style=0;td_blood_hit((short)slot,(short)projectile);if(hit_count!=1)errors++;
    td_blood_style=1;sprite[slot].picnum=DRONE;td_blood_hit((short)slot,(short)projectile);if(hit_count!=1)errors++;
    sprite[slot].picnum=LIZTROOP;td_blood_gib(&sprite[slot]);count=0;for(i=0;i<TD_DROP_LIMIT;i++)if(drops[i].active)count++;if(count!=36||gib_count!=1)errors++;
    for(i=0;i<32;i++)td_blood_tick_once();if(splat_count<3||randomseed!=seed)errors++;
    /* Zero-health live rats/eggs must never seed a pool or a moving smear. */
    memset(drops,0,sizeof(drops));sprite[slot].picnum=RAT;sprite[slot].extra=0;sprite[slot].cstat=0;
    count=mark_count;td_blood_tick_once();if(mark_count!=count)errors++;
    sprite[slot].x+=64;td_blood_tick_once();if(mark_count!=count)errors++;
    sprite[slot].picnum=EGG;td_blood_tick_once();if(mark_count!=count)errors++;
    {short tag=sector[sect].lotag;count=mark_count;getzsofslope(sect,p->posx,p->posy,&cz,&fz);
     sector[sect].lotag=1;if(td_blood_floor(p->posx,p->posy,fz,sect,0)||mark_count!=count)errors++;
     sector[sect].lotag=2;if(td_blood_floor(p->posx,p->posy,fz,sect,0)||mark_count!=count)errors++;sector[sect].lotag=tag;}
    sprite[slot]=saved_target;sprite[projectile]=saved_projectile;
    {
        unsigned char existed[MAXSPRITES];short body,rocket,explosion;long killed=p->actors_killed;
        for(i=0;i<MAXSPRITES;i++)existed[i]=sprite[i].statnum<MAXSTATUS;
        body=insertsprite(sect,1);rocket=insertsprite(sect,4);explosion=insertsprite(sect,5);
        if(body<0||rocket<0||explosion<0){fputs("Blood verifier has no free actors\n",stderr);exit(3);}
        getzsofslope(sect,p->posx,p->posy,&cz,&fz);
        sprite[body]=sprite[p->i];sprite[body].statnum=1;sprite[body].sectnum=sect;sprite[body].picnum=LIZTROOP;sprite[body].extra=0;sprite[body].z=fz;sprite[body].cstat=0;sprite[body].xrepeat=sprite[body].yrepeat=40;
        sprite[rocket]=sprite[p->i];sprite[rocket].statnum=4;sprite[rocket].sectnum=sect;sprite[rocket].picnum=RPG;sprite[rocket].extra=128;sprite[rocket].z=fz-2048;
        sprite[explosion]=sprite[rocket];sprite[explosion].statnum=5;sprite[explosion].picnum=EXPLOSION2;
        verification_corpse=body;td_blood_corpse_gibs=0;td_blood_explosion(explosion,rocket);if(sprite[body].statnum>=MAXSTATUS)errors++;
        td_blood_corpse_gibs=1;ud.multimode=2;td_blood_explosion(explosion,rocket);if(sprite[body].statnum>=MAXSTATUS)errors++;
        ud.multimode=1;ud.recstat=1;td_blood_explosion(explosion,rocket);if(sprite[body].statnum>=MAXSTATUS)errors++;
        ud.recstat=0;sprite[body].picnum=RAT;td_blood_explosion(explosion,rocket);if(sprite[body].statnum>=MAXSTATUS)errors++;
        sprite[body].picnum=EGG;td_blood_explosion(explosion,rocket);if(sprite[body].statnum>=MAXSTATUS)errors++;
        sprite[body].picnum=LIZTROOP;td_blood_explosion(explosion,rocket);if(sprite[body].statnum<MAXSTATUS||blast_count!=1||randomseed!=seed||p->actors_killed!=killed)errors++;
        verification_corpse=-1;
        for(i=0;i<MAXSPRITES;i++)if(!existed[i]&&sprite[i].statnum<MAXSTATUS)deletesprite(i);
    }
    /* Exercise the full FIFO without allocating native thinker/sprite slots. */
    getzsofslope(sect,p->posx,p->posy,&cz,&fz);
    for(i=0;i<TD_BLOOD_LIMIT+200;i++)td_blood_floor(p->posx,p->posy,fz,sect,0);
    if(mark_count!=TD_BLOOD_LIMIT)errors++;
    count=0;for(j=sector_marks[sect];j>=0&&count<=TD_BLOOD_LIMIT;j=marks[j].next)count++;if(count!=TD_BLOOD_LIMIT)errors++;
    count=0;for(i=sector_cells[sect];i>=0;i=cells[i].next_sector){int linked=0;for(j=cells[i].head;j>=0&&linked<=TD_BLOOD_LIMIT;j=marks[j].next_cell){if(marks[j].cell!=i)errors++;linked++;}if(linked!=cells[i].count)errors++;count+=linked;}if(count!=TD_BLOOD_LIMIT)errors++;
    /* Reset to a readable real first-person scatter at three distances. */
    td_blood_style=style;td_blood_level();
    if(style)for(tint=0;tint<3;tint++)for(i=0;i<12;i++){
        int angle=(p->ang+(i%4-2)*24+(tint-1)*160)&2047,range=384+(i/4)*512;
        x=p->posx+mulscale14(range,sintable[(angle+512)&2047]);y=p->posy+mulscale14(range,sintable[angle&2047]);
        if(td_blood_floor(x,y,fz,sect,tint))marks[(mark_cursor+(style==2?320:TD_BLOOD_LIMIT)-1)%(style==2?320:TD_BLOOD_LIMIT)].variant=(unsigned char)(style==2?i%9:i);
    }
    if(style&&getenv("TUINDUKE_BLOOD_STRESS")){
        int requested=max(1,min(TD_BLOOD_LIMIT,atoi(getenv("TUINDUKE_BLOOD_STRESS")))),limit=style==2?320:TD_BLOOD_LIMIT,attempts=0;
        td_blood_level();
        for(i=0;i<requested&&attempts<requested*20;attempts++){
            int angle=(p->ang+td_blood_range(-320,320))&2047,range=td_blood_range(256,4096);
            x=p->posx+mulscale14(range,sintable[(angle+512)&2047]);y=p->posy+mulscale14(range,sintable[angle&2047]);
            if(td_blood_floor(x,y,fz,sect,0)){if(style==2&&i%40==0){marks[(mark_cursor+limit-1)%limit].variant=0;marks[(mark_cursor+limit-1)%limit].repeat=40;}i++;}
        }
    }
    td_blood_corpse_gibs=old_gibs;ud.multimode=old_network;ud.recstat=old_record;
    if(randomseed!=seed)errors++;f=fopen("retro-blood-check.txt","w");if(f){fprintf(f,"original_masks_checked=12\ntints_checked=3\nhit_particles_for_damage20=6\ngib_particles=30\nfloor_impacts_three_splats=1\nprivate_gameplay_rng_preserved=1\nfull_fifo_retained=131072\noverwrite_fifo_checked=200\nstyle_off_and_bloodless_checked=1\nerrors=%d\n",errors);fclose(f);}if(errors){fprintf(stderr,"Retro blood audit failed: %d\n",errors);exit(3);}
}
#include "wind.inc"
#include "impact.inc"
