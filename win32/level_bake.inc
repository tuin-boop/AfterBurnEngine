/* Persistent world-space irradiance, built before play at the original grid.
   This file is included only by the modern module. */
#define TD_LEVEL_BAKE_CAP 8388608UL
#define TD_LEVEL_BAKE_NODES 4194304UL
static_assert(sizeof(TDIrradiance)==48,"Level bake GPU record layout");
static void *level_bake_storage;
static unsigned long *level_bake_slots;
static TDIrradiance *level_bake;
static unsigned long level_bake_count,level_bake_overflow,level_bake_queries,level_bake_hits,level_bake_audits,level_bake_serial;
static int level_bake_bypass,level_bake_verify,level_bake_disabled;
static unsigned long td_bake_hash(long x,long y,long z,int sect,long nx,long ny,long nz)
{
    unsigned long h=(unsigned long)x*73856093UL^(unsigned long)y*19349663UL^(unsigned long)z*83492791UL^(unsigned long)sect*2654435761UL;
    h^=(unsigned long)nx*2246822519UL^(unsigned long)ny*3266489917UL^(unsigned long)nz;h^=h>>16;h*=0x7feb352dUL;h^=h>>15;return h;
}
static TDIrradiance *td_bake_slot(long x,long y,long z,int sect,long nx,long ny,long nz,int create)
{
    unsigned long hash;int probe;TDIrradiance *p;
    if(!level_bake||level_bake_bypass)return NULL;
    hash=td_bake_hash(x,y,z,sect,nx,ny,nz);
    for(probe=0;probe<16;probe++){
        unsigned long *slot=&level_bake_slots[(hash+probe)&(TD_LEVEL_BAKE_CAP-1)];
        if(!*slot){
            if(!create)return NULL;
            if(level_bake_count==TD_LEVEL_BAKE_NODES){level_bake_overflow++;return NULL;}
            *slot=level_bake_count+1;return &level_bake[level_bake_count];
        }
        p=&level_bake[*slot-1];
        if(p->x==x&&p->y==y&&p->z==z&&p->field_sector==sect&&p->nx==nx&&p->ny==ny&&p->nz==nz)return p;
    }
    if(create)level_bake_overflow++;return NULL;
}
static void td_bake_record(const TDIrradiance *sample)
{
    TDIrradiance *p=td_bake_slot(sample->x,sample->y,sample->z,sample->field_sector,sample->nx,sample->ny,sample->nz,1);
    if(p){if(!p->geometry)level_bake_count++;*p=*sample;}
}
static int td_irradiance_node(long,long,long,short,double,double,double,double *);
static void td_bake_sample(long x,long y,long z,short sect,double nx,double ny,double nz)
{
    double rgb[3],dx,dy,dz,zsample;long cz,fz;int i,possible=0;TDSource *e;level_bake_queries++;
    if(!(level_bake_queries&1023))tdms_bake_progress(sect,numsectors);
    /* Sector rectangles include empty space outside concave polygons. There
       is no surface/light to bake there; original invalid-node lookup remains. */
    if(inside(x,y,sect)!=1)return;
    getzsofslope(sect,x,y,&cz,&fz);if(fz-cz<32)return;
    zsample=nz?(nz<0?fz-16:cz+16):max(cz+16,min(z,fz-16));
    /* Zero outside every emitter's support is implicit: no ray or stored
       irradiance is needed. Occluded points inside support are still baked. */
    for(i=0;i<sector_source_count[sect];i++){
        e=&sources[sector_sources[sect][i]];if(e->strength<=0)continue;
        dx=x-e->x;dy=y-e->y;dz=(zsample-e->z)/16.0;
        if(dx*dx+dy*dy+dz*dz>=e->radius*e->radius)continue;
        if((nx||ny||nz)&&(-dx*nx-dy*ny-dz*nz)<=0)continue;
        possible=1;break;
    }
    if(possible)td_irradiance_node(x,y,z,sect,nx,ny,nz,rgb);
}
static void td_bake_level_impl(void)
{
    int sect,plane,wi,sign;long x,y,z,u,low,high,cz,fz,x0,x1,y0,y1,u0,u1;double start=tdms_time_ms(),wx,wy,length,nx,ny,nz,gx,gy,h,norm,ratio,axis;
    walltype *a,*b;sectortype *s;
    free(level_bake_storage);level_bake_storage=NULL;level_bake_slots=NULL;level_bake=NULL;level_bake_count=level_bake_overflow=level_bake_queries=level_bake_hits=level_bake_audits=0;
    level_bake_disabled=td_verifying&&getenv("TUINDUKE_TEST_NO_LEVEL_BAKE")!=NULL;
    level_bake_verify=td_verifying&&getenv("TUINDUKE_VERIFY_LEVEL_BAKE")!=NULL;
    if(++level_bake_serial==0)level_bake_serial=1;
    if(level_bake_disabled||!td_lighting_enabled)return;
    td_frame_lights();if(!source_count)return;
    level_bake_storage=malloc(16+TD_LEVEL_BAKE_CAP*4+TD_LEVEL_BAKE_NODES*sizeof(TDIrradiance));
    if(level_bake_storage){
        memset(level_bake_storage,0,16+TD_LEVEL_BAKE_CAP*4+TD_LEVEL_BAKE_NODES*sizeof(TDIrradiance));
        level_bake_slots=(unsigned long *)level_bake_storage+4;
        level_bake=(TDIrradiance *)(level_bake_slots+TD_LEVEL_BAKE_CAP);
        ((unsigned long *)level_bake_storage)[0]=TD_LEVEL_BAKE_CAP;
    }
    if(!level_bake){puts("Level light bake: allocation unavailable, original live lighting retained");return;}
    puts("Baking original-resolution level lighting");tdms_bake_progress(0,numsectors);
    for(sect=0;sect<numsectors;sect++){
        if(!td_sector_lights(sect))continue;s=&sector[sect];
        x0=td_floor_grid(sector_bounds[sect][0]/128.0)*128;x1=td_floor_grid(sector_bounds[sect][2]/128.0)*128+128;
        y0=td_floor_grid(sector_bounds[sect][1]/128.0)*128;y1=td_floor_grid(sector_bounds[sect][3]/128.0)*128+128;
        a=&wall[s->wallptr];b=&wall[a->point2];wx=b->x-a->x;wy=b->y-a->y;length=sqrt(wx*wx+wy*wy);
        for(plane=0;plane<2;plane++){
            nz=plane?1.0:-1.0;nx=ny=0;
            if(((plane?s->ceilingstat:s->floorstat)&2)&&length>=1){
                h=plane?s->ceilingheinum:s->floorheinum;gx=-wy*h/(length*256.0);gy=wx*h/(length*256.0);
                nx=-nz*gx/16.0;ny=-nz*gy/16.0;norm=sqrt(nx*nx+ny*ny+1.0);nx/=norm;ny/=norm;nz/=norm;
            }
            for(y=y0;y<=y1;y+=128)for(x=x0;x<=x1;x+=128)td_bake_sample(x,y,0,(short)sect,nx,ny,nz);
        }
        /* Static world-space grid also serves sprite/player light queries. */
        for(y=y0;y<=y1;y+=128)for(x=x0;x<=x1;x+=128){
            if(inside(x,y,(short)sect)!=1)continue;
            getzsofslope((short)sect,x,y,&cz,&fz);
            low=td_floor_grid(cz/2048.0)*2048;high=td_floor_grid(fz/2048.0)*2048+2048;
            for(z=low;z<=high;z+=2048)td_bake_sample(x,y,z,(short)sect,0,0,0);
        }
        for(wi=s->wallptr;wi<s->wallptr+s->wallnum;wi++){
            a=&wall[wi];b=&wall[a->point2];wx=b->x-a->x;wy=b->y-a->y;length=sqrt(wx*wx+wy*wy);if(length<1)continue;
            getzsofslope((short)sect,a->x,a->y,&cz,&fz);low=cz;high=fz;
            getzsofslope((short)sect,b->x,b->y,&cz,&fz);low=min(low,cz);high=max(high,fz);
            low=td_floor_grid(low/2048.0)*2048;high=td_floor_grid(high/2048.0)*2048+2048;
            axis=fabs(wx)>=fabs(wy);u0=td_floor_grid((axis?min(a->x,b->x):min(a->y,b->y))/128.0)*128;
            u1=td_floor_grid((axis?max(a->x,b->x):max(a->y,b->y))/128.0)*128+128;
            for(sign=-1;sign<=1;sign+=2){nx=-wy/length*sign;ny=wx/length*sign;
                for(u=u0;u<=u1;u+=128){ratio=axis?(u-a->x)/wx:(u-a->y)/wy;ratio=max(0,min(1,ratio));
                    x=td_trunc(a->x+ratio*wx+nx*2);y=td_trunc(a->y+ratio*wy+ny*2);
                    for(z=low;z<=high;z+=2048)td_bake_sample(x,y,z,(short)sect,nx,ny,0);
                }
            }
        }
        tdms_bake_progress(sect+1,numsectors);
    }
    ((unsigned long *)level_bake_storage)[1]=level_bake_count;
    tdms_bake_progress(numsectors,numsectors);
    printf("Level light bake: entries=%lu samples=%lu overflow=%lu ms=%.2f\n",level_bake_count,level_bake_queries,level_bake_overflow,tdms_time_ms()-start);
}
