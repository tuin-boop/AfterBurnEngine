/* Clip the rendered volume against Build's solid sector floors/ceilings.
   View silhouettes alone cannot subtract geometry a model intersects. */
#define TD_VOLUME_CACHE 65536
typedef struct {long x,y;short start,sector;unsigned long start_stamp,stamp;} TDVolumePoint;
static TDVolumePoint td_volume_points[TD_VOLUME_CACHE];
static struct {long x,y;short point2,nextsector;} td_volume_walls[MAXWALLS];
static struct {short first,count;} td_volume_sectors[MAXSECTORS];
static short td_volume_wall_owner[MAXWALLS];
static unsigned long td_volume_sector_stamp[MAXSECTORS],td_volume_epoch=1;
static long td_volume_wall_count=-1,td_volume_sector_count=-1;
static short td_voxel_source_sector,td_volume_uniform_sector;
static long td_volume_source_x,td_volume_source_y,td_volume_pivot_x,td_volume_pivot_y,td_volume_cos,td_volume_sin;
static long td_volume_min_z,td_volume_max_z;
static unsigned long td_volume_hits,td_volume_misses,td_volume_columns,td_volume_voids;
static unsigned long td_volume_checks,td_volume_slab_rejects;
static void td_voxel_volume_report(void)
{
    printf("Voxel volume: columns=%lu cached_points=%lu point_queries=%lu void_columns=%lu rejected_slabs=%lu checks=%lu\n",td_volume_columns,td_volume_hits,td_volume_misses,td_volume_voids,td_volume_slab_rejects,td_volume_checks);
}

void td_engine_volume_reset(void)
{
    td_volume_wall_count=td_volume_sector_count=-1;
    memset(td_volume_points,0,sizeof(td_volume_points));
}
static void td_voxel_geometry_update(void)
{
    unsigned char changed[MAXSECTORS];long i,j;int full=td_volume_wall_count!=numwalls||td_volume_sector_count!=numsectors,dirty=0;
    memset(changed,0,sizeof(changed));
    if(!full)for(i=0;i<numsectors;i++)if(td_volume_sectors[i].first!=sector[i].wallptr||td_volume_sectors[i].count!=sector[i].wallnum){full=1;break;}
    if(full){
        memset(td_volume_wall_owner,255,sizeof(td_volume_wall_owner));
        for(i=0;i<numsectors;i++){
            td_volume_sectors[i].first=sector[i].wallptr;td_volume_sectors[i].count=sector[i].wallnum;
            for(j=sector[i].wallptr;j<sector[i].wallptr+sector[i].wallnum;j++)td_volume_wall_owner[j]=(short)i;
            changed[i]=1;
        }
        dirty=1;
    }
    for(i=0;i<numwalls;i++){
        if(full||td_volume_walls[i].x!=wall[i].x||td_volume_walls[i].y!=wall[i].y||td_volume_walls[i].point2!=wall[i].point2||td_volume_walls[i].nextsector!=wall[i].nextsector){
            dirty=1;j=td_volume_wall_owner[i];if(j>=0)changed[j]=1;
            if(!full&&td_volume_walls[i].nextsector>=0)changed[td_volume_walls[i].nextsector]=1;
            if(wall[i].nextsector>=0)changed[wall[i].nextsector]=1;
            td_volume_walls[i].x=wall[i].x;td_volume_walls[i].y=wall[i].y;
            td_volume_walls[i].point2=wall[i].point2;td_volume_walls[i].nextsector=wall[i].nextsector;
        }
    }
    if(dirty){
        if(!++td_volume_epoch){memset(td_volume_points,0,sizeof(td_volume_points));td_volume_epoch=1;full=1;}
        for(i=0;i<numsectors;i++)if(full||changed[i])td_volume_sector_stamp[i]=td_volume_epoch;
    }
    td_volume_wall_count=numwalls;td_volume_sector_count=numsectors;
}
static short td_volume_sector_at(long x,long y,short start)
{
    unsigned long hash=(unsigned long)x*73856093UL^(unsigned long)y*19349663UL^(unsigned long)start*83492791UL;
    TDVolumePoint *p=&td_volume_points[(hash^(hash>>16))&(TD_VOLUME_CACHE-1)];short found=start;
    if(start<0||start>=numsectors)return -1;
    if(p->x==x&&p->y==y&&p->start==start&&p->start_stamp==td_volume_sector_stamp[start]&&p->stamp==(p->sector<0?td_volume_epoch:td_volume_sector_stamp[p->sector])){
        if(td_verifying&&td_volume_checks<4096){short reference=start;updatesector(x,y,&reference);if(reference!=p->sector)td_occlusion_errors++;td_volume_checks++;}
        if(td_verifying)td_volume_hits++;return p->sector;
    }
    updatesector(x,y,&found);
    p->x=x;p->y=y;p->start=start;p->sector=found;p->start_stamp=td_volume_sector_stamp[start];p->stamp=found<0?td_volume_epoch:td_volume_sector_stamp[found];
    if(td_verifying)td_volume_misses++;return found;
}
static void td_volume_world(long x,long y,long *wx,long *wy)
{
    x=(x<<8)+128-td_volume_pivot_x;y=(y<<8)+128-td_volume_pivot_y;
    *wx=td_volume_source_x+dmulscale18(x,td_volume_cos,y,-td_volume_sin);
    *wy=td_volume_source_y+dmulscale18(y,td_volume_cos,x,td_volume_sin);
}
static void td_voxel_volume_begin(long x,long y,long pivot_x,long pivot_y,long cosine,long sine,long width,long height,long min_z,long max_z)
{
    long corner,wx,wy,minx=0x7fffffff,miny=0x7fffffff,maxx=(-2147483647L-1),maxy=(-2147483647L-1),i;short found;
    td_volume_source_x=x;td_volume_source_y=y;td_volume_pivot_x=pivot_x;td_volume_pivot_y=pivot_y;td_volume_cos=cosine;td_volume_sin=sine;
    td_volume_min_z=min_z;td_volume_max_z=max_z;
    td_volume_uniform_sector=-1;
    /* A whole-model fast path is safe if its box touches no sector edge.
       Most walking actors need no per-column point classification at all. */
    for(corner=0;corner<4;corner++){
        td_volume_world((corner&1)?width:0,(corner&2)?height:0,&wx,&wy);
        minx=min(minx,wx);miny=min(miny,wy);maxx=max(maxx,wx);maxy=max(maxy,wy);
    }
    minx-=2;miny-=2;maxx+=2;maxy+=2;
    found=td_volume_sector_at((minx+maxx)/2,(miny+maxy)/2,td_voxel_source_sector);if(found<0)return;
    for(i=sector[found].wallptr;i<sector[found].wallptr+sector[found].wallnum;i++){
        walltype *a=&wall[i],*b=&wall[a->point2];
        if(min(a->x,b->x)<=maxx&&max(a->x,b->x)>=minx&&min(a->y,b->y)<=maxy&&max(a->y,b->y)>=miny)return;
    }
    td_volume_uniform_sector=found;
}
static int td_voxel_volume_column(long x,long y,long *ceiling,long *floor)
{
    long wx,wy;short found=td_volume_uniform_sector;
    if(found<0){td_volume_world(x,y,&wx,&wy);found=td_volume_sector_at(wx,wy,td_voxel_source_sector);}else wx=wy=0;
    if(td_verifying)td_volume_columns++;
    if(found<0){if(td_verifying)td_volume_voids++;return 0;}
    if((sector[found].ceilingstat|sector[found].floorstat)&2){
        td_volume_world(x,y,&wx,&wy);getzsofslope(found,wx,wy,ceiling,floor);
    }else{*ceiling=sector[found].ceilingz;*floor=sector[found].floorz;}
    if(sector[found].ceilingstat&1)*ceiling=(-2147483647L-1);
    if(sector[found].floorstat&1)*floor=0x7fffffff;
    if(td_volume_min_z>=*floor||td_volume_max_z<=*ceiling)return 0;
    if(td_volume_min_z>=*ceiling&&td_volume_max_z<=*floor){*ceiling=(-2147483647L-1);*floor=0x7fffffff;}
    return 1;
}
static void td_voxel_volume_verify(void)
{
    static int done;short start,found,reference,old_source=td_voxel_source_sector;long x=globalposx,y=globalposy,w,i,old_x,old_floor,c1,f1,c2,f2;
    unsigned long epoch,misses,hits;int errors=0,floor_checks=0,local_checks=0,retained=0,slope_checks=0,ceiling_checks=0;
    if(done||!td_verifying||!getenv("TUINDUKE_VOLUME_AUDIT"))return;done=1;
    start=globalcursectnum;found=td_volume_sector_at(x,y,start);if(found<0){td_occlusion_errors++;return;}
    td_voxel_source_sector=start;td_voxel_volume_begin(x,y,0,0,0,0,1,1,(-2147483647L-1),0x7fffffff);
    if(!(sector[found].floorstat&1)){
        td_voxel_volume_column(0,0,&c1,&f1);old_floor=sector[found].floorz;epoch=td_volume_epoch;
        sector[found].floorz+=1024;td_voxel_geometry_update();td_voxel_volume_column(0,0,&c2,&f2);
        if(f2!=f1+1024||td_volume_epoch!=epoch)errors++;
        sector[found].floorz=old_floor;td_voxel_geometry_update();floor_checks++;
    }
    if(!(sector[found].ceilingstat&1)){
        long old_ceiling=sector[found].ceilingz;td_voxel_volume_column(0,0,&c1,&f1);
        sector[found].ceilingz-=1024;td_voxel_volume_column(0,0,&c2,&f2);
        if(c2!=c1-1024)errors++;sector[found].ceilingz=old_ceiling;ceiling_checks++;
    }
    {
        short old_stat=sector[found].floorstat,old_slope=sector[found].floorheinum;
        sector[found].floorstat=(old_stat&~1)|2;sector[found].floorheinum=128;
        getzsofslope(found,x,y,&c1,&f1);td_voxel_volume_column(0,0,&c2,&f2);if(c1!=c2||f1!=f2)errors++;slope_checks++;
        sector[found].floorheinum=-128;getzsofslope(found,x,y,&c1,&f1);td_voxel_volume_column(0,0,&c2,&f2);if(c1!=c2||f1!=f2)errors++;slope_checks++;
        sector[found].floorstat=old_stat;sector[found].floorheinum=old_slope;
    }
    w=sector[found].wallptr;old_x=wall[w].x;epoch=td_volume_sector_stamp[found];
    td_volume_sector_at(x,y,start);misses=td_volume_misses;wall[w].x+=64;td_voxel_geometry_update();
    reference=start;updatesector(x,y,&reference);
    if(td_volume_sector_at(x,y,start)!=reference||td_volume_sector_stamp[found]==epoch||td_volume_misses==misses)errors++;
    wall[w].x=old_x;td_voxel_geometry_update();reference=start;updatesector(x,y,&reference);
    if(td_volume_sector_at(x,y,start)!=reference)errors++;local_checks++;
    for(i=numsectors-1;i>=0;i--)if(i!=found&&i!=start&&sector[i].wallnum){
        w=sector[i].wallptr;if(wall[w].nextsector==found||wall[w].nextsector==start)continue;
        old_x=wall[w].x;hits=td_volume_hits;misses=td_volume_misses;
        wall[w].x+=32;td_voxel_geometry_update();
        if(td_volume_sector_at(x,y,start)!=reference||td_volume_hits!=hits+1||td_volume_misses!=misses)errors++;
        wall[w].x=old_x;td_voxel_geometry_update();retained++;break;
    }
    td_voxel_source_sector=old_source;td_volume_uniform_sector=-1;
    printf("Voxel volume audit: moving_floor=%d moving_ceiling=%d slope_checks=%d local_wall=%d unrelated_retained=%d errors=%d\n",floor_checks,ceiling_checks,slope_checks,local_checks,retained,errors);
    td_occlusion_errors+=errors;
}
