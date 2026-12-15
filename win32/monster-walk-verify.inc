/* Included after the original CON move() so the regression exercises that
   actual interpreter path, including its legacy cadence gates. Test only. */
void td_verify_monster_walk(void)
{
    short old_i=g_i,old_p=g_p,actor,blocker=-1,sect,origin_sect,old_skill=ud.player_skill,old_multi=ud.multimode,old_rec=ud.recstat;
    long old_x=g_x,*old_t=g_t,old_clock=lockclock,origin_x=0,origin_y=0,floor,ceiling,heading=0,dx,dy,lastx,lasty;
    long movement[2]={64,0};spritetype *old_sp=g_sp,old_actor,old_blocker;
    struct weaponhit old_hit,old_blocker_hit;int old_enabled=td_fluid_monsters,errors=0,found=0,attempt,test,tick,moved,cadence,speed,expected,collision=0,overlap=0;
    unsigned long seed=randomseed;FILE *report;
    if(!td_verifying)return;
    actor=headspritesect[MAXSECTORS];if(actor<0){fputs("No free walk audit actor\n",stderr);exit(3);}
    old_actor=sprite[actor];old_hit=hittype[actor];sect=ps[0].cursectnum;
    if(insertsprite(sect,1)!=actor){fputs("Walk audit slot mismatch\n",stderr);exit(3);}
    memset(&sprite[actor],0,sizeof(sprite[actor]));sprite[actor].sectnum=sect;sprite[actor].statnum=1;
    sprite[actor].picnum=LIZTROOP;sprite[actor].owner=actor;sprite[actor].extra=100;
    sprite[actor].xrepeat=sprite[actor].yrepeat=40;sprite[actor].clipdist=48;sprite[actor].hitag=geth;
    memset(&hittype[actor],0,sizeof(hittype[actor]));hittype[actor].actorstayput=-1;
    td_fluid_monsters=1;ud.multimode=1;ud.recstat=0;ud.player_skill=2;
    for(attempt=0;attempt<8&&!found;attempt++){
        heading=(attempt&3)*512;sect=ps[0].cursectnum;
        origin_x=ps[0].posx+mulscale14(attempt<4?1024:2048,sintable[(heading+512)&2047]);
        origin_y=ps[0].posy+mulscale14(attempt<4?1024:2048,sintable[heading]);
        updatesector(origin_x,origin_y,&sect);if(sect<0||sector[sect].lotag||sector[sect].floorpicnum==MIRROR)continue;
        getzsofslope(sect,origin_x,origin_y,&ceiling,&floor);if(floor-ceiling<(96L<<8))continue;
        setsprite(actor,origin_x,origin_y,floor-256);sprite[actor].ang=heading;sprite[actor].xvel=64;
        hittype[actor].floorz=floor;hittype[actor].ceilingz=ceiling;hittype[actor].bposz=sprite[actor].z;
        if(td_monster_walk_divisor(actor,4)!=4)continue;
        movesprite(actor,mulscale14(1024,sintable[(heading+512)&2047]),mulscale14(1024,sintable[heading]),0,CLIPMASK0);
        if(labs(sprite[actor].x-origin_x)+labs(sprite[actor].y-origin_y)==512)found=1;
    }
    if(!found){fputs("No clear native walking audit lane\n",stderr);exit(3);}
    origin_sect=sect;g_i=actor;g_p=0;g_sp=&sprite[actor];g_t=hittype[actor].temp_data;g_x=10000;
    report=fopen("monster-walk-check.csv","w");if(report)fputs("case,tick,fluid,cadence,speed,x,y,moved\n",report);
    for(test=0;test<8;test++){
        td_fluid_monsters=test&1;ud.player_skill=(test&2)?1:2;ud.multimode=1;ud.recstat=0;
        speed=(test&4)?7:64;cadence=ud.player_skill<2?2:4;movement[0]=speed;
        setsprite(actor,origin_x,origin_y,floor-256);sprite[actor].ang=heading;sprite[actor].xvel=speed;sprite[actor].zvel=0;
        memset(g_t,0,sizeof(hittype[actor].temp_data));g_t[1]=(long)movement;moved=0;
        for(tick=0;tick<8;tick++){
            lastx=g_sp->x;lasty=g_sp->y;hittype[actor].bposx=lastx;hittype[actor].bposy=lasty;hittype[actor].bposz=g_sp->z;
            lockclock+=TICSPERFRAME;move();
            if(lastx!=g_sp->x||lasty!=g_sp->y)moved++;
            if(report)fprintf(report,"%d,%d,%d,%d,%d,%ld,%ld,%d\n",test,tick,td_fluid_monsters,cadence,speed,g_sp->x,g_sp->y,lastx!=g_sp->x||lasty!=g_sp->y);
        }
        dx=g_sp->x-origin_x;dy=g_sp->y-origin_y;expected=td_fluid_monsters?8:8/cadence;
        if(moved!=expected||labs(dx)+labs(dy)!=4*speed||g_t[0]!=8)errors++;
    }
    /* Compatibility gates must bypass subdivision altogether. */
    ud.player_skill=2;td_fluid_monsters=1;sprite[actor].xvel=64;hittype[actor].bposz=sprite[actor].z;
    ud.multimode=2;if(td_monster_walk_divisor(actor,4)!=1)errors++;
    ud.multimode=1;ud.recstat=1;if(td_monster_walk_divisor(actor,4)!=1)errors++;ud.recstat=0;
    sprite[actor].extra=0;if(td_monster_walk_divisor(actor,4)!=1)errors++;sprite[actor].extra=100;
    sprite[actor].zvel=-128;if(td_monster_walk_divisor(actor,4)!=1)errors++;sprite[actor].zvel=0;
    /* Real sprite collision: the substeps must stop at a blocking barrel. */
    setsprite(actor,origin_x,origin_y,floor-256);sprite[actor].ang=heading;sprite[actor].xvel=64;movement[0]=64;g_t[0]=0;g_t[1]=(long)movement;
    blocker=headspritesect[MAXSECTORS];old_blocker=sprite[blocker];old_blocker_hit=hittype[blocker];insertsprite(origin_sect,0);
    memset(&sprite[blocker],0,sizeof(sprite[blocker]));sprite[blocker].sectnum=origin_sect;sprite[blocker].statnum=0;
    sprite[blocker].picnum=EXPLODINGBARREL;sprite[blocker].xrepeat=sprite[blocker].yrepeat=64;sprite[blocker].clipdist=32;sprite[blocker].cstat=257;
    setsprite(blocker,origin_x+mulscale14(512,sintable[(heading+512)&2047]),origin_y+mulscale14(512,sintable[heading]),floor-256);
    for(tick=0;tick<8;tick++){sprite[actor].ang=heading;hittype[actor].bposz=sprite[actor].z;lockclock+=TICSPERFRAME;move();if(hittype[actor].movflag)collision++;}
    if(!collision||labs(sprite[actor].x-origin_x)+labs(sprite[actor].y-origin_y)>=256)errors++;
    setsprite(blocker,sprite[actor].x,sprite[actor].y,sprite[actor].z);
    if(td_monster_walk_divisor(actor,4)!=1)errors++;
    deletesprite(blocker);sprite[blocker]=old_blocker;hittype[blocker]=old_blocker_hit;
    for(sect=0;sect<numsectors&&!overlap;sect++){
        int w;for(w=sector[sect].wallptr;w<sector[sect].wallptr+sector[sect].wallnum&&!overlap;w++)if(wall[w].nextsector<0){
            origin_x=(wall[w].x+wall[wall[w].point2].x)/2;origin_y=(wall[w].y+wall[wall[w].point2].y)/2;
            getzsofslope(sect,origin_x,origin_y,&ceiling,&floor);if(floor-ceiling<(96L<<8))continue;
            changespritesect(actor,sect);sprite[actor].x=origin_x;sprite[actor].y=origin_y;sprite[actor].z=floor-256;hittype[actor].bposz=sprite[actor].z;
            if(td_monster_walk_divisor(actor,4)==1)overlap=1;
        }
    }
    if(!overlap)errors++;if(report)fclose(report);
    deletesprite(actor);sprite[actor]=old_actor;hittype[actor]=old_hit;
    g_i=old_i;g_p=old_p;g_x=old_x;g_t=old_t;g_sp=old_sp;lockclock=old_clock;
    ud.player_skill=old_skill;ud.multimode=old_multi;ud.recstat=old_rec;td_fluid_monsters=old_enabled;
    if(randomseed!=seed)errors++;
    printf("Native walk audit: cases=8 native_move_calls=72 collision_checks=%d overlap_fallback=%d errors=%d\n",collision,overlap,errors);
    report=fopen("monster-walk-check.txt","w");if(report){fprintf(report,"native_cadence_cases=8\nspeeds_checked=2\ncontinuous_tics=8\nlegacy_tics=2_or_4\ncollision_checks=%d\noverlap_fallback=%d\nerrors=%d\n",collision,overlap,errors);fclose(report);}
    if(errors)exit(3);
}
