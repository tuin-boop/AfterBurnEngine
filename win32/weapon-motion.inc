/* Render-only weapon translation interpolation. GPL-2.0-or-later.
   Keep native frame selection and draw order. Interpolate one base translation
   for the complete multipart weapon; never rerun displayweapon or its RNG. */
#define TD_WEAPON_PARTS 64
typedef struct {long x,y,zoom,cx1,cy1,cx2,cy2;short angle,tile;int bits;signed char shade;char pal;} TDWeaponPart;
static TDWeaponPart weapon_parts[TD_WEAPON_PARTS];
static int weapon_active,weapon_count,weapon_valid,weapon_id,weapon_player;
static long weapon_tick,weapon_ratio,weapon_x,weapon_y,weapon_oldx,weapon_oldy;
static unsigned long weapon_smoothed,weapon_fractional;
static long td_weapon_lerp(long a,long b,long ratio){return a+(long)(((signed __int64)(b-a)*ratio)>>16);}
void td_weapon_level(void){weapon_active=weapon_count=weapon_valid=0;weapon_smoothed=weapon_fractional=0;}
void td_weapon_begin(int player,long ratio)
{
    if(weapon_player!=player)weapon_valid=0;
    weapon_count=0;weapon_player=player;weapon_ratio=max(0,min(65536L,ratio));weapon_active=td_smooth_weapons;
    if(!weapon_active)weapon_valid=0;
}
static void td_weapon_paint(TDWeaponPart *p,long dx,long dy)
{
    rotatesprite(p->x+dx,p->y+dy,p->zoom,p->angle,p->tile,p->shade,p->pal,p->bits,p->cx1,p->cy1,p->cx2,p->cy2);
}
void td_weapon_sprite(long x,long y,long zoom,short angle,short tile,signed char shade,char pal,int bits,long cx1,long cy1,long cx2,long cy2)
{
    TDWeaponPart *p;int i;
    if(weapon_active&&weapon_count==TD_WEAPON_PARTS){
        for(i=0;i<weapon_count;i++)td_weapon_paint(&weapon_parts[i],0,0);
        weapon_count=weapon_active=weapon_valid=0;
    }
    if(!weapon_active){rotatesprite(x,y,zoom,angle,tile,shade,pal,bits,cx1,cy1,cx2,cy2);return;}
    p=&weapon_parts[weapon_count++];p->x=x;p->y=y;p->zoom=zoom;p->angle=angle;p->tile=tile;p->shade=shade;p->pal=pal;p->bits=bits;
    p->cx1=cx1;p->cy1=cy1;p->cx2=cx2;p->cy2=cy2;
}
void td_weapon_end(void)
{
    TDWeaponPart *anchor;struct player_struct *p;long x,y,dx=0,dy=0;int id,i;
    if(!weapon_active)return;weapon_active=0;
    if(!weapon_count){weapon_valid=0;return;}
    p=&ps[weapon_player];id=p->last_weapon>=0?p->last_weapon:p->curr_weapon;
    anchor=&weapon_parts[weapon_count-1];x=anchor->x;y=anchor->y;
    if(!weapon_valid||weapon_id!=id||labs(lockclock-weapon_tick)>TICSPERFRAME||labs(x-weapon_x)>(64L<<16)||labs(y-weapon_y)>(96L<<16)){
        weapon_oldx=weapon_x=x;weapon_oldy=weapon_y=y;weapon_valid=1;weapon_tick=lockclock;weapon_id=id;
    }else if(weapon_tick!=lockclock){weapon_oldx=weapon_x;weapon_oldy=weapon_y;weapon_x=x;weapon_y=y;weapon_tick=lockclock;}
    dx=td_weapon_lerp(weapon_oldx,weapon_x,weapon_ratio)-x;dy=td_weapon_lerp(weapon_oldy,weapon_y,weapon_ratio)-y;
    if(dx||dy){weapon_smoothed++;if((dx&65535)||(dy&65535))weapon_fractional++;}
    for(i=0;i<weapon_count;i++)td_weapon_paint(&weapon_parts[i],dx,dy);
    weapon_count=0;
}
void td_weapon_verify(void)
{
    int errors=0;FILE *f;if(!td_verifying)return;
    if(td_weapon_lerp(0,65536,0)!=0||td_weapon_lerp(0,65536,32768)!=32768||td_weapon_lerp(0,65536,65536)!=65536)errors++;
    if(td_weapon_lerp(65536,-65536,16384)!=32768||td_weapon_lerp(-100*65536L,100*65536L,32768)!=0)errors++;
    f=fopen("weapon-motion-check.txt","w");if(f){fprintf(f,"endpoint_subpixel_negative_checks=5\nerrors=%d\n",errors);fclose(f);}if(errors)exit(3);
}
void td_weapon_report(void){printf("Weapon motion: enabled=%d interpolated_frames=%lu fractional_frames=%lu\n",td_smooth_weapons,weapon_smoothed,weapon_fractional);}
