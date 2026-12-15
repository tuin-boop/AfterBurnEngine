/* Continuous ground walking for the original CON movement path. The original
   interpreter still runs once per simulation tick; only its 2/4-tick stride
   batching is subdivided. No new actor/save fields or asset substitutions. */
int pushmove(long *,long *,long *,short *,long,long,long,unsigned long);
int movesprite(short,long,long,long,unsigned long);
static struct {long x,y,z,tick,move,action,rx,ry;short tile,divisor;int valid;} td_walk_credit[MAXSPRITES];
static unsigned long td_walk_steps,td_walk_overlaps,td_walk_checks;
static void td_monster_walk_reset(void){memset(td_walk_credit,0,sizeof(td_walk_credit));}
int td_monster_walk_divisor(short actor,int cadence)
{
    spritetype *s=&sprite[actor],*other;long x,y,z,original_z,radius,reach,height,bottom;short sect=s->sectnum,j;
    if(!td_fluid_monsters||ud.multimode>1||ud.recstat||ud.pause_on||s->extra<=0||s->statnum!=1||s->xvel<=0||s->zvel||hittype[actor].bposz!=s->z||sect<0||!badguy(s))return 1;
    radius=s->xrepeat>60?1024:s->picnum==LIZMAN?292:(actortype[s->picnum]&3)?s->clipdist*4:192;
    x=s->x;y=s->y;original_z=z=s->z-(long)tilesizy[s->picnum]*s->yrepeat*2;
    /* Build's pushmove has its face-sprite pass commented out. Detect those
       existing overlaps without moving anything or bypassing collision. */
    for(j=headspritesect[sect];j>=0;j=nextspritesect[j])if(j!=actor){
        other=&sprite[j];if(!(other->cstat&1)||((other->cstat&48)!=0&&(other->cstat&48)!=48))continue;
        reach=radius+((long)other->clipdist<<2);
        if(labs(x-other->x)>=reach||labs(y-other->y)>=reach)continue;
        height=(long)tilesizy[other->picnum]*other->yrepeat*4;
        bottom=other->z+((other->cstat&128)?height/2:0)-(long)(signed char)(picanm[other->picnum]>>16)*other->yrepeat*4;
        if(z<bottom+(4L<<8)&&z>bottom-height-(4L<<8)){if(td_verifying)td_walk_overlaps++;td_walk_credit[actor].valid=0;return 1;}
    }
    /* As in Doom Enhanced, retain the original full collision-checked stride
       when spawned intersecting geometry: tiny steps may not clear overlap. */
    if(pushmove(&x,&y,&z,&sect,radius,4L<<8,4L<<8,CLIPMASK0)<0||x!=s->x||y!=s->y||z!=original_z||sect!=s->sectnum){
        if(td_verifying)td_walk_overlaps++;td_walk_credit[actor].valid=0;return 1;
    }
    if(td_verifying)td_walk_checks++;
    return cadence;
}
int td_monster_walk_move(short actor,long full_x,long full_y,long z,unsigned long mask,int divisor)
{
    spritetype *s=&sprite[actor];long dx,dy,denominator=divisor*2;int result;
    if(divisor<2)return movesprite(actor,full_x,full_y,z,mask);
    if(!td_walk_credit[actor].valid||td_walk_credit[actor].tick+TICSPERFRAME!=lockclock||td_walk_credit[actor].tile!=s->picnum||td_walk_credit[actor].divisor!=divisor||td_walk_credit[actor].move!=hittype[actor].temp_data[1]||td_walk_credit[actor].action!=hittype[actor].temp_data[4]||td_walk_credit[actor].x!=s->x||td_walk_credit[actor].y!=s->y||td_walk_credit[actor].z!=s->z){
        td_walk_credit[actor].rx=td_walk_credit[actor].ry=0;
    }
    /* TICSPERFRAME=4: native movesprite's XY scale is one half. Retain the
       fractional world-unit budget instead of rounding every small step. */
    td_walk_credit[actor].rx+=full_x;td_walk_credit[actor].ry+=full_y;
    dx=td_walk_credit[actor].rx/denominator;dy=td_walk_credit[actor].ry/denominator;
    td_walk_credit[actor].rx-=dx*denominator;td_walk_credit[actor].ry-=dy*denominator;
    result=movesprite(actor,dx*2,dy*2,z,mask);
    td_walk_credit[actor].valid=result==0;
    td_walk_credit[actor].x=s->x;td_walk_credit[actor].y=s->y;td_walk_credit[actor].z=s->z;
    td_walk_credit[actor].tick=lockclock;td_walk_credit[actor].tile=s->picnum;td_walk_credit[actor].divisor=divisor;
    td_walk_credit[actor].move=hittype[actor].temp_data[1];td_walk_credit[actor].action=hittype[actor].temp_data[4];
    if(td_verifying)td_walk_steps++;
    return result;
}
