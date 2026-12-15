/* Outdoor cosmetic wind. GPL-2.0-or-later. No audio or gameplay thinker state.
   Included by blood.c to share its original Build entry-point declarations. */
#define TD_WIND_COUNT 40
#define TD_WIND_TILE 6110
long allocatepermanenttile(short,long,long);
long mulscale16(long,long);
typedef struct {long x,y,z,oldx,oldy,oldz;short sect,life,phase;unsigned char paper,active;} TDWindParticle;
static TDWindParticle wind_particles[TD_WIND_COUNT];
static unsigned long wind_rng=0x6d2b79f5UL,wind_draws,wind_spawned,wind_steps;
static long wind_clock,wind_credit,wind_phase;
static int wind_art_ready;
static unsigned long td_wind_random(void){wind_rng^=wind_rng<<13;wind_rng^=wind_rng>>17;wind_rng^=wind_rng<<5;return wind_rng;}
static int td_wind_outside(short sect)
{
    int tile;
    if(sect<0||sect>=numsectors||!(sector[sect].ceilingstat&1)||sector[sect].lotag==2)return 0;
    tile=sector[sect].ceilingpicnum;
    return !(tile>=MOONSKY1&&tile<=MOONSKY4)&&tile!=BIGORBIT1;
}
static void td_wind_art(void)
{
    int tile,x,y;unsigned char *pixels,light=(unsigned char)getclosestcol(36,34,29),dark=(unsigned char)getclosestcol(23,22,20);
    if(wind_art_ready)return;wind_art_ready=1;
    for(tile=0;tile<4;tile++){
        allocatepermanenttile(TD_WIND_TILE+tile,8,8);pixels=(unsigned char *)waloff[TD_WIND_TILE+tile];
        if(!pixels)continue;memset(pixels,255,64);picanm[TD_WIND_TILE+tile]=0;
        if(tile<2){pixels[3*8+3]=light;pixels[3*8+4]=dark;if(tile)pixels[4*8+4]=dark;}
        else for(x=1;x<7;x++)for(y=1;y<7;y++)if((x+y>3)&&(x+y<12))pixels[x*8+y]=(x==3||y==5)?dark:light;
    }
}
void td_wind_level(void)
{
    memset(wind_particles,0,sizeof(wind_particles));wind_clock=totalclock;wind_credit=wind_phase=0;
    wind_rng=0x6d2b79f5UL^(ud.volume_number*11+ud.level_number+1);wind_draws=wind_spawned=wind_steps=0;
}
static int td_wind_spawn(TDWindParticle *w,int index)
{
    struct player_struct *p=&ps[0];long range,angle,cz,fz;short sect=p->cursectnum;int attempt;
    if(!td_wind_outside(sect))return 0;
    for(attempt=0;attempt<4;attempt++){
        range=384+(td_wind_random()%(index%5==0?1664:3456));angle=td_wind_random()&2047;
        w->x=p->posx+mulscale14(range,sintable[(angle+512)&2047]);w->y=p->posy+mulscale14(range,sintable[angle]);
        sect=p->cursectnum;updatesector(w->x,w->y,&sect);if(!td_wind_outside(sect))continue;
        getzsofslope(sect,w->x,w->y,&cz,&fz);if(fz-cz<512)continue;
        w->paper=(unsigned char)(index%5==0);w->z=w->paper?fz-448:p->posz+(long)(td_wind_random()%8192)-4096;
        w->z=max(cz+128,min(fz-128,w->z));w->oldx=w->x;w->oldy=w->y;w->oldz=w->z;
        w->sect=sect;w->life=(short)(150+td_wind_random()%180);w->phase=(short)(td_wind_random()&2047);w->active=1;wind_spawned++;return 1;
    }
    return 0;
}
static void td_wind_step(void)
{
    int i,spawn_budget=2;long gust,angle,dx,dy,x,y,z,cz,fz;short sect;TDWindParticle *w;
    wind_phase+=4;wind_steps++;
    gust=12+((sintable[(wind_phase*3)&2047]+16384)>>11);
    angle=(320+(sintable[(wind_phase>>1)&2047]>>8))&2047;
    dx=mulscale14(gust,sintable[(angle+512)&2047]);dy=mulscale14(gust,sintable[angle]);
    for(i=0;i<TD_WIND_COUNT;i++){
        w=&wind_particles[i];
        if(!w->active){if(spawn_budget>0){td_wind_spawn(w,i);spawn_budget--;}continue;}
        if(!td_wind_outside(w->sect)||--w->life<=0||labs(w->x-ps[0].posx)>6144||labs(w->y-ps[0].posy)>6144){w->active=0;continue;}
        w->oldx=w->x;w->oldy=w->y;w->oldz=w->z;w->phase=(short)((w->phase+(w->paper?27:13))&2047);
        x=w->x+dx+(sintable[w->phase]>>12);y=w->y+dy+(sintable[(w->phase+512)&2047]>>12);sect=w->sect;
        updatesector(x,y,&sect);if(!td_wind_outside(sect)){w->active=0;continue;}
        getzsofslope(sect,x,y,&cz,&fz);z=w->paper?fz-448+(sintable[w->phase]>>7):w->z+(sintable[w->phase]>>10)-2;
        if(z<=cz+128||z>=fz-128||!cansee(w->x,w->y,w->z,w->sect,x,y,z,sect)){w->active=0;continue;}
        w->x=x;w->y=y;w->z=z;w->sect=sect;
    }
}
void td_wind_tick(void)
{
    long elapsed=totalclock-wind_clock;wind_clock=totalclock;
    if(!td_wind_enabled){memset(wind_particles,0,sizeof(wind_particles));wind_credit=0;return;}
    if(!(ps[0].gm&MODE_GAME)||(ps[0].gm&MODE_MENU)||td_console_open)return;
    wind_credit+=max(0,min(24,elapsed));while(wind_credit>=4){td_wind_step();wind_credit-=4;}
}
void td_wind_render(void)
{
    int i;long ratio,x,y,z;TDWindParticle *w;spritetype *s;
    if(!td_wind_enabled||ps[0].newowner>=0)return;
    ratio=min(65536L,(wind_credit<<14)+td_smooth_ratio(0));
    for(i=0;i<TD_WIND_COUNT&&spritesortcnt<MAXSPRITESONSCREEN-16;i++){
        w=&wind_particles[i];if(!w->active||!td_wind_outside(w->sect)||!(gotsector[w->sect>>3]&(1<<(w->sect&7))))continue;
        x=w->oldx+mulscale16(w->x-w->oldx,ratio);y=w->oldy+mulscale16(w->y-w->oldy,ratio);z=w->oldz+mulscale16(w->z-w->oldz,ratio);
        if(!td_blood_visible(x,y,z,128,1024,-1,0,0))continue;
        if(!wind_art_ready)td_wind_art();
        s=&tsprite[spritesortcnt++];memset(s,0,sizeof(*s));s->owner=ps[screenpeek].i;s->statnum=99;s->extra=-1;
        s->x=x;s->y=y;s->z=z;s->sectnum=w->sect;s->cstat=(short)(w->paper?128:130);
        s->picnum=(short)(TD_WIND_TILE+(w->paper?2:0)+((w->phase>>8)&1));s->ang=w->phase;
        if(w->paper){
            s->xrepeat=(unsigned char)(16+(sintable[w->phase]+16384)/2731);
            s->yrepeat=(unsigned char)(5+(sintable[(w->phase+512)&2047]+16384)/1725);
        }else s->xrepeat=s->yrepeat=10;
        s->shade=(signed char)max(-8,min(24,sector[w->sect].floorshade+3));wind_draws++;
    }
}
void td_wind_verify(void)
{
    short sect=ps[0].cursectnum;int flags,tile,tag,errors=0,i,active_count=0;long seed=randomseed;FILE *f;
    if(!td_verifying||sect<0||sect>=numsectors)return;
    flags=sector[sect].ceilingstat;tile=sector[sect].ceilingpicnum;tag=sector[sect].lotag;
    sector[sect].ceilingstat|=1;sector[sect].ceilingpicnum=89;sector[sect].lotag=0;if(!td_wind_outside(sect))errors++;
    sector[sect].ceilingstat&=~1;if(td_wind_outside(sect))errors++;
    sector[sect].ceilingstat|=1;sector[sect].ceilingpicnum=MOONSKY1;if(td_wind_outside(sect))errors++;
    sector[sect].ceilingpicnum=89;sector[sect].lotag=2;if(td_wind_outside(sect))errors++;
    sector[sect].ceilingstat=(short)flags;sector[sect].ceilingpicnum=(short)tile;sector[sect].lotag=(short)tag;
    for(i=0;i<60;i++)td_wind_step();
    for(i=0;i<TD_WIND_COUNT;i++)if(wind_particles[i].active){active_count++;if(!td_wind_outside(wind_particles[i].sect))errors++;}
    if(randomseed!=seed)errors++;
    f=fopen("wind-check.txt","w");if(f){fprintf(f,"outdoor_indoor_space_underwater_checks=4\nactive_particles=%d\ngameplay_rng_unchanged=%d\nerrors=%d\n",active_count,randomseed==seed,errors);fclose(f);}if(errors)exit(3);
}
void td_wind_report(void){printf("Outdoor wind: enabled=%d spawned=%lu steps=%lu drawn=%lu limit=%d\n",td_wind_enabled,wind_spawned,wind_steps,wind_draws,TD_WIND_COUNT);}
