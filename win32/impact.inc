/* Bounded cosmetic wall impacts. GPL-2.0-or-later.
   No game sprites, sounds or gameplay random-number calls. */
#define TD_IMPACT_COUNT 128
#define TD_IMPACT_TILE 6112
int loadtile(short);
int inside(long,long,short);
int hitscan(long,long,long,short,long,long,long,short *,short *,short *,long *,long *,long *,long);
typedef struct {long x,y,z,ox,oy,oz,vx,vy,vz;short sect,life,tile;unsigned char kind,active;} TDImpact;
static TDImpact impacts[TD_IMPACT_COUNT];
static unsigned long impact_rng=0xa512b391UL,impact_spawned[3],impact_draws;
static long impact_clock,impact_credit;
static int impact_cursor,impact_art_ready;
static unsigned char impact_tints[MAXTILES];
static const unsigned char impact_colors[8][3]={{28,27,25},{27,19,12},{36,13,9},{16,23,32},{17,29,17},{39,32,21},{44,43,39},{15,15,16}};
static unsigned long td_impact_random(void){impact_rng^=impact_rng<<13;impact_rng^=impact_rng>>17;impact_rng^=impact_rng<<5;return impact_rng;}
static int td_impact_material(int tile)
{
    if((tile>=SCREENBREAK1&&tile<=SCREENBREAK13)||(tile>=W_SCREENBREAK&&tile<=W_SCREENBREAK+2))return 2;
    switch(tile){
    case GLASS:case GLASS2:case GLASS3:case STAINGLASS1:case MIRROR:case MIRRORBROKE:
    case SCREENBREAK14:case SCREENBREAK15:case SCREENBREAK16:case SCREENBREAK17:case SCREENBREAK18:case SCREENBREAK19:return 2;
    case W_TECHWALL1:case W_TECHWALL2:case W_TECHWALL3:case W_TECHWALL4:case W_TECHWALL5:case W_TECHWALL6:
    case W_TECHWALL7:case W_TECHWALL8:case W_TECHWALL9:case W_TECHWALL10:case W_TECHWALL11:case W_TECHWALL12:
    case W_TECHWALL13:case W_TECHWALL14:case W_TECHWALL15:case W_TECHWALL16:case FANSPRITE:case FANSPRITEBROKE:
    case ATM:case ATMBROKE:case VENDMACHINE:case VENDMACHINEBROKE:case COLAMACHINE:case COLAMACHINEBROKE:return 1;
    }
    return 0;
}
static int td_impact_tint(int tile)
{
    long count,step,i,r=0,g=0,b=0,n=0,best=0x7fffffff,score,dr,dg,db;int color=0,t;unsigned char *pixels;
    if(tile<0||tile>=MAXTILES)return 0;if(impact_tints[tile])return impact_tints[tile]-1;
    if(!waloff[tile])loadtile((short)tile);pixels=(unsigned char *)waloff[tile];count=(long)tilesizx[tile]*tilesizy[tile];
    if(pixels&&count){step=max(1L,count/32);for(i=0;i<count&&n<32;i+=step){t=pixels[i];if(t==255)continue;r+=(unsigned char)palette[t*3];g+=(unsigned char)palette[t*3+1];b+=(unsigned char)palette[t*3+2];n++;}}
    if(n){r/=n;g/=n;b/=n;for(t=0;t<8;t++){dr=r-impact_colors[t][0];dg=g-impact_colors[t][1];db=b-impact_colors[t][2];score=dr*dr+dg*dg+db*db;if(score<best){best=score;color=t;}}}
    impact_tints[tile]=(unsigned char)(color+1);return color;
}
static void td_impact_art(void)
{
    int tile,x,y;unsigned char *pixels,color;if(impact_art_ready)return;impact_art_ready=1;
    for(tile=0;tile<12;tile++){
        allocatepermanenttile(TD_IMPACT_TILE+tile,8,8);pixels=(unsigned char *)waloff[TD_IMPACT_TILE+tile];if(!pixels)continue;
        memset(pixels,255,64);picanm[TD_IMPACT_TILE+tile]=0;
        if(tile<8){color=(unsigned char)getclosestcol(impact_colors[tile][0],impact_colors[tile][1],impact_colors[tile][2]);for(x=2;x<6;x++)for(y=2;y<6;y++)if((x+y)%3) pixels[x*8+y]=color;}
        else if(tile<10){color=(unsigned char)getclosestcol(63,tile==8?37:56,12);for(y=2;y<6;y++)pixels[3*8+y]=color;pixels[4*8+3]=color;}
        else{color=(unsigned char)getclosestcol(tile==10?33:47,48,57);pixels[3*8+2]=pixels[3*8+3]=pixels[3*8+4]=pixels[4*8+3]=color;}
    }
}
void td_impact_level(void)
{
    memset(impacts,0,sizeof(impacts));memset(impact_tints,0,sizeof(impact_tints));memset(impact_spawned,0,sizeof(impact_spawned));
    impact_clock=totalclock;impact_credit=impact_cursor=0;impact_draws=0;
}
void td_impact_wall(short spr,short wallnum,long x,long y,long z,short weapon)
{
    long dx,dy,length,nx,ny,cz,fz;short sect;int tile,kind,tint,i,count;TDImpact *p;
    if(!td_impact_effects||spr<0||spr>=MAXSPRITES||wallnum<0||wallnum>=numwalls)return;
    if(weapon!=SHOTSPARK1&&weapon!=CHAINGUN&&weapon!=SHOTGUN)return;
    sect=sprite[spr].sectnum;if(sect<0||sect>=numsectors)return;
    tile=((wall[wallnum].cstat&16)&&wall[wallnum].overpicnum>0)?wall[wallnum].overpicnum:wall[wallnum].picnum;
    kind=td_impact_material(tile);tint=td_impact_tint(tile);count=kind==0?5:6;
    dx=wall[wall[wallnum].point2].x-wall[wallnum].x;dy=wall[wall[wallnum].point2].y-wall[wallnum].y;
    length=max(labs(dx),labs(dy));if(!length)return;nx=dy*32/length;ny=-dx*32/length;
    if(!inside(x+nx,y+ny,sect)){nx=-nx;ny=-ny;}
    x+=nx;y+=ny;updatesector(x,y,&sect);if(sect<0)return;
    getzsofslope(sect,x,y,&cz,&fz);if(fz-cz<128)return;z=max(cz+64,min(fz-64,z));
    for(i=0;i<count;i++){
        p=&impacts[impact_cursor++&(TD_IMPACT_COUNT-1)];memset(p,0,sizeof(*p));
        p->x=p->ox=x;p->y=p->oy=y;p->z=p->oz=z;p->sect=sect;p->kind=(unsigned char)(kind==1&&i>=4?0:kind);
        p->vx=nx+(long)(td_impact_random()%33)-16;p->vy=ny+(long)(td_impact_random()%33)-16;p->vz=-(long)(td_impact_random()%160)-32;
        p->life=(short)(p->kind==1?7+td_impact_random()%7:14+td_impact_random()%12);
        p->tile=(short)(TD_IMPACT_TILE+(p->kind==0?tint:p->kind==1?8+(i&1):10+(i&1)));p->active=1;impact_spawned[p->kind]++;
    }
}
static void td_impact_step(void)
{
    int i;long x,y,z,cz,fz;short sect;TDImpact *p;
    for(i=0;i<TD_IMPACT_COUNT;i++){
        p=&impacts[i];if(!p->active)continue;if(--p->life<=0){p->active=0;continue;}
        p->ox=p->x;p->oy=p->y;p->oz=p->z;x=p->x+p->vx;y=p->y+p->vy;z=p->z+p->vz;sect=p->sect;updatesector(x,y,&sect);
        if(sect<0){p->active=0;continue;}getzsofslope(sect,x,y,&cz,&fz);
        if(z>=fz-32){z=fz-32;p->vz=-labs(p->vz)/3;p->vx/=2;p->vy/=2;}
        if(z<=cz+32||!cansee(p->x,p->y,p->z,p->sect,x,y,z,sect)){p->active=0;continue;}
        p->x=x;p->y=y;p->z=z;p->sect=sect;
        if(!p->kind){p->vx=p->vx*3/4;p->vy=p->vy*3/4;p->vz=p->vz*3/4-3;}else p->vz+=32;
    }
}
static int td_impact_fixture(int kind)
{
    struct player_struct *p=&ps[0];short sect,hitwall,hitsp,pic,over,flags;long x,y,z;
    hitscan(p->posx,p->posy,p->posz,p->cursectnum,sintable[(p->ang+512)&2047],sintable[p->ang&2047],0,&sect,&hitwall,&hitsp,&x,&y,&z,CLIPMASK0);
    if(hitwall<0||hitwall>=numwalls)return 0;
    pic=wall[hitwall].picnum;over=wall[hitwall].overpicnum;flags=wall[hitwall].cstat;
    wall[hitwall].cstat&=~16;wall[hitwall].picnum=(short)(kind==2?GLASS:kind==1?W_TECHWALL1:BRICK);
    td_impact_wall(p->i,hitwall,x,y,z,SHOTSPARK1);
    wall[hitwall].picnum=pic;wall[hitwall].overpicnum=over;wall[hitwall].cstat=flags;return 1;
}
void td_impact_tick(void)
{
    long elapsed=totalclock-impact_clock;impact_clock=totalclock;
    if(!td_impact_effects){memset(impacts,0,sizeof(impacts));impact_credit=0;return;}
    if(!(ps[0].gm&MODE_GAME)||(ps[0].gm&MODE_MENU)||td_console_open)return;
    impact_credit+=max(0,min(24,elapsed));while(impact_credit>=4){td_impact_step();impact_credit-=4;}
    if(td_verifying&&getenv("TUINDUKE_TEST_IMPACT_CAPTURE")){static int frames;if(!(++frames%12))td_impact_fixture(atoi(getenv("TUINDUKE_TEST_IMPACT_CAPTURE")));}
}
void td_impact_render(void)
{
    int i;long ratio,x,y,z;TDImpact *p;spritetype *s;if(!td_impact_effects||ps[0].newowner>=0)return;
    ratio=min(65536L,(impact_credit<<14)+td_smooth_ratio(0));
    for(i=0;i<TD_IMPACT_COUNT&&spritesortcnt<MAXSPRITESONSCREEN-16;i++){
        p=&impacts[i];if(!p->active||!(gotsector[p->sect>>3]&(1<<(p->sect&7))))continue;
        x=p->ox+mulscale16(p->x-p->ox,ratio);y=p->oy+mulscale16(p->y-p->oy,ratio);z=p->oz+mulscale16(p->z-p->oz,ratio);
        if(!td_blood_visible(x,y,z,64,512,-1,0,0))continue;if(!impact_art_ready)td_impact_art();
        s=&tsprite[spritesortcnt++];memset(s,0,sizeof(*s));s->owner=ps[screenpeek].i;s->statnum=99;s->extra=-1;
        s->x=x;s->y=y;s->z=z;s->sectnum=p->sect;s->cstat=(short)(p->kind==1?128:130);s->picnum=p->tile;
        s->xrepeat=s->yrepeat=(unsigned char)(p->kind==0?min(30,12+(26-p->life)/2):10);
        s->shade=(signed char)(p->kind==1?-32:max(-8,min(24,sector[p->sect].floorshade)));impact_draws++;
    }
}
void td_impact_verify(void)
{
    int errors=0,i,enabled=td_impact_effects,actors=0,active_count=0;long seed=randomseed;unsigned long rng=impact_rng;FILE *f;
    if(td_impact_material(GLASS)!=2||td_impact_material(SCREENBREAK19)!=2||td_impact_material(W_TECHWALL8)!=1||td_impact_material(BRICK)!=0)errors++;
    for(i=0;i<1000;i++)td_impact_random();if(randomseed!=seed)errors++;impact_rng=rng;
    for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum<MAXSTATUS)actors++;
    td_impact_effects=1;
    for(i=0;i<3;i++)if(!td_impact_fixture(i))errors++;
    if(impact_spawned[0]!=7||impact_spawned[1]!=4||impact_spawned[2]!=6)errors++;
    for(i=0;i<60;i++)td_impact_step();for(i=0;i<TD_IMPACT_COUNT;i++)if(impacts[i].active)active_count++;
    if(active_count)errors++;for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum<MAXSTATUS)actors--;if(actors||randomseed!=seed)errors++;
    td_impact_level();impact_rng=rng;td_impact_effects=enabled;
    f=fopen("impact-check.txt","w");if(f){fprintf(f,"material_cases=4\nnative_hitscan_material_bursts=3\nexpiry_collision_steps=60\ngame_actor_count_delta=%d\ncosmetic_rng_calls=1000\ngameplay_rng_unchanged=%d\nparticle_limit=%d\nerrors=%d\n",actors,randomseed==seed,TD_IMPACT_COUNT,errors);fclose(f);}if(errors)exit(3);
}
void td_impact_report(void){printf("Impact effects: enabled=%d dust=%lu sparks=%lu glass=%lu drawn=%lu limit=%d\n",td_impact_effects,impact_spawned[0],impact_spawned[1],impact_spawned[2],impact_draws,TD_IMPACT_COUNT);}
