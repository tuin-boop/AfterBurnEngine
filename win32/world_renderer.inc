/* Original geometry -> resident indexed textures -> GPU opaque world. */
#define TD_WORLD_COMMANDS 65536
#define TD_WORLD_LIGHTS 1048576
#define TD_WORLD_ATLAS (128UL*1024*1024)
#define TD_WORLD_SCENE (4UL*1024*1024)
#define TD_WORLD_RAW (16UL*1024*1024)
typedef struct {unsigned long word[24];double projected[12];} TDWorldCommand;
typedef struct {unsigned long offset,size,revision,epoch;} TDWorldTexture;
static TDWorldCommand *world_commands;
static double *world_lights;
static unsigned long *world_light_owner;
static int world_node_audit,world_field_mode,world_tail_light=-1;
static unsigned long world_nodes_total;
static unsigned char *world_atlas,*world_raw,*world_palettes;
static TDWorldTexture world_textures[MAXTILES][2];
static long world_pal_offset[256],world_palette_capacity,world_palette_used;
static unsigned long world_atlas_used=TD_WORLD_SCENE,world_atlas_epoch=1,world_raw_used;
static int world_command_count,world_light_count,world_failed;
static long world_frame,world_pitch,world_height;
static unsigned long world_views,world_draws,world_fallbacks,world_pixels,world_light_total;
static int world_command_limit=TD_WORLD_COMMANDS;
static double world_record_start,world_record_ms,world_draw_ms;
static void td_world_sample(int id,double *rgb)
{
    unsigned long *w=world_commands[world_light_owner[id]].word;long block=id-w[16],offset=block*8,length=min(8L,(long)w[1]-offset);
    td_render_sector=w[18];td_render_wall=(long)w[19];td_render_ceiling=w[20];
    if(w[10]==0)td_flat_light((long)w[21]-offset-length/2,w[22]);else if(w[10]==4)td_flat_light(w[21],w[22]+offset+(length-1)/2);else td_wall_light(w[21],w[22]+offset+length/2);
    memcpy(rgb,sampled_rgb,24);
}
static unsigned long world_gpu_nodes,world_gpu_node_fallbacks,world_node_audits,world_node_calls;
static double world_node_times[4];
static void td_world_nodes_impl(void *nodes,int count)
{
    static int request_nodes[TD_GPU_REQUESTS];
    double clock=tdms_time_ms(),stamp;
    unsigned long *data=(unsigned long *)nodes;double saved[3],rgb[3];int previous_requests=gpu_request_count;memcpy(saved,sampled_rgb,24);world_nodes_total+=count;gpu_request_count=0;
    for(int i=0;i<count;i++){
        unsigned long *n=data+i*16;double *normal=(double *)(n+4);float *value=(float *)(n+11);short sect=(short)n[3];
        td_sector_lights(sect);
        if(world_field_mode<2){n[10]=td_irradiance_node((long)n[0],(long)n[1],(long)n[2],sect,normal[0],normal[1],normal[2],rgb);for(int j=0;j<3;j++)value[j]=(float)rgb[j];continue;}
        long ix=td_trunc(normal[0]*65536),iy=td_trunc(normal[1]*65536),iz=td_trunc(normal[2]*65536),cz,fz,z=(long)n[2];
        unsigned long h=n[0]*73856093UL^n[1]*19349663UL^n[2]*83492791UL^(unsigned long)sect*2654435761UL;
        h^=(unsigned long)ix*2246822519UL^(unsigned long)iy*3266489917UL^(unsigned long)iz;h^=h>>16;h*=0x7feb352dUL;h^=h>>15;TDIrradiance *p=&irradiance_nodes[h&(TD_IRRADIANCE_CACHE-1)];
        if(p->geometry==sector_geometry_stamp[sect]&&p->radiance==sector_radiance[sect]&&p->field_sector==sect&&p->x==(long)n[0]&&p->y==(long)n[1]&&p->z==z&&p->nx==ix&&p->ny==iy&&p->nz==iz){n[10]=p->valid;memcpy(value,p->rgb,12);continue;}
        n[10]=inside((long)n[0],(long)n[1],sect)==1;value[0]=value[1]=value[2]=0;
        if(n[10]){getzsofslope(sect,(long)n[0],(long)n[1],&cz,&fz);if(fz-cz<32)n[10]=0;else z=normal[2]?(normal[2]<0?fz-16:cz+16):max(cz+16,min(z,fz-16));}
        if(n[10]){
            int id=td_gpu_request((long)n[0],(long)n[1],z,sect,normal[0],normal[1],normal[2]);gpu_requests[id].position[3]=1;request_nodes[id]=i;
        }
        n[14]=h&(TD_IRRADIANCE_CACHE-1);
    }
    stamp=tdms_time_ms();world_node_times[0]+=stamp-clock;clock=stamp;
    if(gpu_request_count){
        int nc=td_gpu_scene(0),good;stamp=tdms_time_ms();world_node_times[1]+=stamp-clock;clock=stamp;good=tdms_gpu_light_dispatch(gpu_requests,gpu_request_count,gpu_sources,source_count,gpu_sectors,numsectors,gpu_walls,numwalls,gpu_candidates,nc,gpu_results,td_light_intensity,test_old_bleed,geometry_generation);
        stamp=tdms_time_ms();world_node_times[2]+=stamp-clock;clock=stamp;
        for(int i=0;i<gpu_request_count;i++){
            unsigned long *n=data+request_nodes[i]*16;double *normal=(double *)(n+4);float *value=(float *)(n+11);TDGPURequest *r=&gpu_requests[i];
            if(!good||gpu_results[i][3]<0){td_direct_rgb(r->position[0],r->position[1],r->position[2],(short)n[3],normal[0],normal[1],normal[2],gpu_results[i],1);world_gpu_node_fallbacks++;}else world_gpu_nodes++;
            if(world_node_audit){
                td_direct_rgb(r->position[0],r->position[1],r->position[2],(short)n[3],normal[0],normal[1],normal[2],rgb,1);world_node_audits++;
                for(int j=0;j<3;j++)if((float)rgb[j]!=(float)gpu_results[i][j]){fprintf(stderr,"GPU world node mismatch at %ld,%ld,%ld sector %lu channel %d CPU %.17g GPU %.17g\n",(long)n[0],(long)n[1],(long)n[2],n[3],j,rgb[j],gpu_results[i][j]);exit(3);}
            }
            for(int j=0;j<3;j++)value[j]=(float)gpu_results[i][j];
            TDIrradiance *p=&irradiance_nodes[n[14]];p->x=n[0];p->y=n[1];p->z=n[2];p->field_sector=(short)n[3];p->nx=td_trunc(normal[0]*65536);p->ny=td_trunc(normal[1]*65536);p->nz=td_trunc(normal[2]*65536);p->geometry=sector_geometry_stamp[n[3]];p->radiance=sector_radiance[n[3]];p->valid=n[10];memcpy(p->rgb,value,12);
        }
    }
    world_node_times[3]+=tdms_time_ms()-clock;world_node_calls++;gpu_request_count=previous_requests;memcpy(sampled_rgb,saved,24);
}
static unsigned long world_gpu_exact,world_cpu_exact;
static void td_world_exact_impl(void *records,int count)
{
    unsigned char *data=(unsigned char *)records;int previous=gpu_request_count;double saved[3],rgb[3];memcpy(saved,sampled_rgb,24);gpu_request_count=count;
    for(int i=0;i<count;i++){
        unsigned long *w=(unsigned long *)(data+i*80);memcpy(&gpu_requests[i],w,64);gpu_requests[i].position[3]=0;
        if(w[17]){long cz,fz;getzsofslope((short)gpu_requests[i].normal[3],td_trunc(gpu_requests[i].position[0]),td_trunc(gpu_requests[i].position[1]),&cz,&fz);gpu_requests[i].position[2]=w[17]==1?cz+16:fz-16;}
    }
    int nc=td_gpu_scene(0),good=tdms_gpu_light_dispatch(gpu_requests,count,gpu_sources,source_count,gpu_sectors,numsectors,gpu_walls,numwalls,gpu_candidates,nc,gpu_results,td_light_intensity,test_old_bleed,geometry_generation);
    for(int i=0;i<count;i++){
        TDGPURequest *r=&gpu_requests[i];
        if(!good||gpu_results[i][3]<0){td_direct_rgb(r->position[0],r->position[1],r->position[2],(short)r->normal[3],r->normal[0],r->normal[1],r->normal[2],gpu_results[i],0);world_cpu_exact++;}else world_gpu_exact++;
        if(world_node_audit){td_direct_rgb(r->position[0],r->position[1],r->position[2],(short)r->normal[3],r->normal[0],r->normal[1],r->normal[2],rgb,0);for(int j=0;j<3;j++)if(fabs(rgb[j]-gpu_results[i][j])>0.00000001){fputs("GPU world exact ray mismatch\n",stderr);exit(3);}}
        memcpy(data+i*80,gpu_results[i],24);
    }
    gpu_request_count=previous;memcpy(sampled_rgb,saved,24);
}
static void td_world_validate_impl(void *nodes,int count)
{
    unsigned long *data=(unsigned long *)nodes;double saved[3],rgb[3];memcpy(saved,sampled_rgb,24);
    for(int i=0;i<count;i++){
        unsigned long *n=data+i*16;double *normal=(double *)(n+4);float *value=(float *)(n+11);int valid=td_irradiance_node((long)n[0],(long)n[1],(long)n[2],(short)n[3],normal[0],normal[1],normal[2],rgb);
        if(valid!=(int)n[10]){fprintf(stderr,"GPU world node geometry mismatch id=%d/%d sector=%lu point=%ld,%ld,%ld CPU=%d GPU=%lu\n",i,count,n[3],(long)n[0],(long)n[1],(long)n[2],valid,n[10]);exit(3);}
        for(int j=0;j<3;j++)if((float)rgb[j]!=value[j]){fprintf(stderr,"GPU world node RGB mismatch id=%d/%d sector=%lu point=%ld,%ld,%ld channel=%d CPU=%.17g GPU=%.17g\n",i,count,n[3],(long)n[0],(long)n[1],(long)n[2],j,rgb[j],(double)value[j]);exit(3);}world_node_audits++;
    }
    memcpy(sampled_rgb,saved,24);
}
static int td_world_scene(void)
{
    unsigned char seen[MAXSECTORS];long *header=(long *)world_atlas;int previous=gpu_request_count,nc,bytes=128;memset(seen,0,sizeof(seen));gpu_request_count=0;
    for(int i=0;i<world_command_count;i++){unsigned long *w=world_commands[i].word;if(w[15]!=1||seen[w[18]])continue;seen[w[18]]=1;gpu_requests[gpu_request_count++].normal[3]=w[18];}
    nc=td_gpu_scene(0);gpu_request_count=previous;memset(header,0,128);header[0]=source_count;header[1]=numsectors;header[2]=numwalls;header[3]=td_light_intensity;header[4]=test_old_bleed;header[5]=geometry_generation;
    header[6]=bytes/4;memcpy(world_atlas+bytes,gpu_sources,source_count*128);bytes+=source_count*128;
    header[7]=bytes/4;memcpy(world_atlas+bytes,gpu_sectors,numsectors*64);bytes+=numsectors*64;
    header[8]=bytes/4;memcpy(world_atlas+bytes,gpu_walls,numwalls*32);bytes+=numwalls*32;
    header[9]=bytes/4;header[10]=nc;memcpy(world_atlas+bytes,gpu_candidates,nc*4);bytes+=(nc*4+15)&~15;return bytes;
}
static void td_world_replay(void)
{
    int n;long i,end,shade;double saved[3];memcpy(saved,sampled_rgb,sizeof(saved));
    for(n=0;n<world_command_count;n++){
        unsigned long *w=world_commands[n].word;unsigned char *dst=(unsigned char *)world_frame+w[0];
        if(w[10]==4){
            double *p=world_commands[n].projected,z=p[8]+p[9];unsigned long recip=(unsigned long)(long)p[11],u=w[4]+w[6]*(recip<<3),v=w[5]+w[7]*(recip<<3);long remaining=w[1];
            while(remaining>0){union{float f;unsigned long u;} zf;unsigned long next,du,dv,bits,idx;int block=min(8L,remaining);zf.f=(float)z;bits=zf.u<<1;idx=(bits&0x00ffe000UL)>>13;
                next=((unsigned long)(2199023255552ULL/(idx+2048)))>>(((bits>>24)-2)&31);if(zf.u&0x80000000UL)next=~next;
                du=(w[6]*(next-recip)&~255UL)|(unsigned long)block;dv=w[7]*(next-recip);recip=next;z+=p[9];
                for(int k=0;k<block;k++){
                    i=remaining-1-k;unsigned long index=((u>>((32-w[8]-w[9])&31))&(((1UL<<w[8])-1)<<w[9]))+(v>>((32-w[9])&31));
                    unsigned char texel=world_atlas[w[11]+index],*row;long ambient=world_raw[w[3]+i*2+1],light;u+=du;v+=dv;memcpy(sampled_rgb,world_lights+(w[16]+i/8)*3,24);
                    light=min(31,td_floor_grid(max(sampled_rgb[0],max(sampled_rgb[1],sampled_rgb[2]))+0.5));row=(unsigned char *)td_color_lookup(w[17],ambient,max(0,ambient-light));unsigned long color=row[texel];*(dst+i*(long)w[2])=(unsigned char)color;dv=(dv&~255UL)|color;du=(du&~255UL)|((du-1)&255UL);
                }remaining-=block;
            }continue;
        }
        for(i=0;i<(long)w[1];i=end){
            unsigned char *row=NULL;unsigned long u=w[4]-i*w[6],v=w[5]+i*(w[10]?w[7]:0UL-w[7]);
            end=min((long)w[1],i+8);
            if(w[10]!=3){
                shade=(long)w[14];if(w[15]){
                    long lightId=w[16]+i/8;memcpy(sampled_rgb,world_lights+lightId*3,sizeof(sampled_rgb));
                    shade-=min(31,td_floor_grid(max(sampled_rgb[0],max(sampled_rgb[1],sampled_rgb[2]))+0.5));
                }
                shade=max(0,min(numpalookups-1,shade));
                row=w[15]?(unsigned char *)td_color_lookup(w[17],w[13],shade):(unsigned char *)palookup[w[17]]+(shade<<8);
            }
            for(;i<end;i++,dst+=(long)w[2]){
                if(w[10]==3){*dst=world_raw[w[3]+i];continue;}
                unsigned long index=w[10]?v>>(w[9]&31):((u>>((32-w[8])&31))<<w[9])|(w[9]?(v>>(32-w[9])):0);
                if(w[10]==2&&index>=w[11])index%=w[11];
                if(td_verifying&&(index>=world_atlas_used||w[3]>=world_atlas_used-index)){
                    FILE *bad=fopen("world-invalid-command.txt","w");if(bad){fprintf(bad,"command=%d pixel=%ld index=%lu atlas=%lu tile=%lu dims=%d,%d camera=%ld,%ld,%ld\n",n,i,index,world_atlas_used,w[23],tilesizx[w[23]],tilesizy[w[23]],globalposx,globalposy,globalposz);for(int k=0;k<24;k++)fprintf(bad,"word%d=%lu\n",k,w[k]);fclose(bad);}
                    fputs("World replay texture index outside atlas\n",stderr);exit(3);
                }
                unsigned char value=world_atlas[w[3]+index];*dst=row[(w[10]==1?(index&~255UL):0)|value];u-=w[6];v+=w[10]?w[7]:0UL-w[7];
            }
        }
    }
    memcpy(sampled_rgb,saved,sizeof(saved));
}
static void td_world_flush(void)
{
    TDWorldBatch b;double start;int result;
    if(!world_command_count)return;
    world_light_total+=world_light_count;world_record_ms+=tdms_time_ms()-world_record_start;start=tdms_time_ms();
    memset(&b,0,sizeof(b));b.frame=(void *)world_frame;b.commands=world_commands;b.lights=world_lights;b.textures=world_atlas;b.palettes=world_palettes;b.raw=world_raw;
    b.command_count=world_command_count;b.light_count=world_light_count;b.texture_bytes=world_atlas_used;b.palette_bytes=world_palette_used;b.raw_bytes=world_raw_used;
    b.pitch=world_pitch;b.height=world_height;b.lookup_count=numpalookups;b.color_lighting=td_color_lighting;b.color_bleed=td_color_bleed;b.old_bleed=test_old_bleed;b.reference=td_reference_lighting;b.texture_generation=world_atlas_epoch;b.field_mode=world_field_mode;b.audit=world_node_audit;if(world_field_mode>=2)b.scene_bytes=td_world_scene();b.tail_light=world_tail_light;b.tail_rgb=sampled_rgb;((long *)world_atlas)[11]=authored_light_enabled;b.scene_bytes=max(b.scene_bytes,128);
    b.bake_generation=level_bake_serial;
    if(level_bake_storage){((unsigned long *)level_bake_storage)[1]=level_bake_count;b.baked=level_bake_storage;b.bake_bytes=16+TD_LEVEL_BAKE_CAP*4+level_bake_count*sizeof(TDIrradiance);}
    b.camera[0]=globalposx;b.camera[1]=globalposy;b.camera[2]=globalposz;b.camera[3]=globalhoriz;b.camera[4]=xdimenscale;b.camera[5]=halfxdimen;b.camera[6]=viewingrange/65536.0;b.camera[7]=sintable[(globalang+512)&2047]/16384.0;b.camera[8]=sintable[globalang&2047]/16384.0;
    b.camera[9]=td_flashlight_active()&&!suppress_sources;b.camera[10]=td_flashlight_axis_z();
    result=tdms_gpu_world_draw(&b);if(result<=0){
        if(world_field_mode){double saved[3];long context[3]={td_render_sector,td_render_wall,td_render_ceiling};memcpy(saved,sampled_rgb,24);for(int i=0;i<world_light_count;i++)td_world_sample(i,world_lights+i*3);memcpy(sampled_rgb,saved,24);td_render_sector=context[0];td_render_wall=context[1];td_render_ceiling=context[2];}
        td_world_replay();if(world_field_mode&&world_tail_light>=0)memcpy(sampled_rgb,world_lights+world_tail_light*3,24);world_fallbacks++;world_failed=result==0;}else world_draws++;
    world_tail_light=-1;
    world_draw_ms+=tdms_time_ms()-start;world_command_count=world_light_count=world_raw_used=0;world_record_start=tdms_time_ms();
}
static int td_world_begin_impl(long frame,int pitch,int width,int height)
{
    int mode=tdms_gpu_world_mode(),r,g,b;
    if(td_verifying&&getenv("TUINDUKE_TEST_WORLD_COMMAND_LIMIT"))world_command_limit=max(1,min(TD_WORLD_COMMANDS,atoi(getenv("TUINDUKE_TEST_WORLD_COMMAND_LIMIT"))));
    if(world_running||world_failed||!mode||!tdms_gpu_world_available()||pitch<width||height<=0)return 0;
    if(!world_commands){
        world_commands=(TDWorldCommand *)malloc(TD_WORLD_COMMANDS*sizeof(TDWorldCommand));world_lights=(double *)malloc(TD_WORLD_LIGHTS*24UL);world_light_owner=(unsigned long *)malloc(TD_WORLD_LIGHTS*4UL);
        world_atlas=(unsigned char *)malloc(TD_WORLD_ATLAS);world_raw=(unsigned char *)malloc(TD_WORLD_RAW);
        if(!world_commands||!world_lights||!world_light_owner||!world_atlas||!world_raw){world_failed=1;return 0;}
    }
    if(world_palette_capacity<33536L+256L*numpalookups*256L){
        free(world_palettes);world_palette_capacity=33536L+256L*numpalookups*256L;world_palettes=(unsigned char *)malloc(world_palette_capacity);
        if(!world_palettes){world_failed=1;return 0;}
    }
    if(!color_ready){
        for(r=0;r<32;r++)for(g=0;g<32;g++)for(b=0;b<32;b++)nearest_rgb[(r<<10)|(g<<5)|b]=(unsigned char)getclosestcol((r*63+15)/31,(g*63+15)/31,(b*63+15)/31);
        color_ready=1;puts("Colored lighting palette lookup ready");
    }
    memcpy(world_palettes,palette,768);memcpy(world_palettes+768,nearest_rgb,32768);world_palette_used=33536;
    for(r=0;r<256;r++)world_pal_offset[r]=-1;
    world_node_audit=td_verifying&&getenv("TUINDUKE_VERIFY_GPU_WORLD_NODES")!=NULL;
    world_field_mode=td_verifying&&getenv("TUINDUKE_TEST_GPU_WORLD_FIELDS")?atoi(getenv("TUINDUKE_TEST_GPU_WORLD_FIELDS")):(tdms_gpu_light_mode()?2:0);
    if(exact_field||td_reference_lighting||test_ambient_only||!td_lighting_enabled)world_field_mode=0;
    world_frame=frame;world_pitch=pitch;world_height=height;world_command_count=world_light_count=world_raw_used=0;world_tail_light=-1;world_running=1;world_views++;world_record_start=tdms_time_ms();return 1;
}
static void td_world_reserve(int lights,long raw)
{
    if(world_command_count==world_command_limit||world_light_count+lights>TD_WORLD_LIGHTS||world_raw_used+raw>TD_WORLD_RAW)td_world_flush();
}
static long td_world_texture(int tile,int filtered,const unsigned char *base)
{
    unsigned long bytes=(unsigned long)tilesizx[tile]*tilesizy[tile]*(filtered?16:1),revision=tdms_texture_revision(tile);TDWorldTexture *t=&world_textures[tile][filtered!=0];
    if(!bytes||bytes+TD_WORLD_SCENE+4>TD_WORLD_ATLAS)return -1;
    if(t->epoch==world_atlas_epoch&&t->revision==revision&&t->size==bytes)return t->offset;
    if(world_atlas_used+((bytes+3)&~3UL)>TD_WORLD_ATLAS){
        td_world_flush();world_atlas_used=TD_WORLD_SCENE;world_atlas_epoch++;memset(world_textures,0,sizeof(world_textures));
    }
    t->offset=world_atlas_used;t->size=bytes;t->revision=revision;t->epoch=world_atlas_epoch;
    memcpy(world_atlas+world_atlas_used,base,bytes);memset(world_atlas+world_atlas_used+bytes,0,(-bytes)&3);world_atlas_used+=(bytes+3)&~3UL;return t->offset;
}
static long td_world_palette(int pal)
{
    unsigned char *lookup=(unsigned char *)palookup[pal];if(!lookup){pal=0;lookup=(unsigned char *)palookup[0];}
    if(world_pal_offset[pal]<0){world_pal_offset[pal]=world_palette_used;memcpy(world_palettes+world_palette_used,lookup,numpalookups*256L);world_palette_used+=numpalookups*256L;}
    return world_pal_offset[pal];
}
static unsigned long *td_world_command(long dest,int stride,int count,long tex,int type,int pal,int ambient,int shade,int lit)
{
    unsigned long *w=world_commands[world_command_count++].word;memset(w,0,sizeof(TDWorldCommand));w[0]=dest-world_frame;w[1]=count;w[2]=stride;w[3]=tex;w[10]=type;
    if(type!=3){w[12]=td_world_palette(pal);w[13]=ambient;w[14]=shade;w[15]=lit;w[16]=world_light_count;w[17]=pal;}
    world_pixels+=count;return w;
}
static int td_world_slope(const TDWorldSlope *slope)
{
    const TDWorldSlope *v=slope;int count=v->bottom-v->top+1;long tex;unsigned long *w;double *p;long *base=(long *)v->original;
    if(!world_field_mode||!td_surface_lights(td_render_sector,td_render_ceiling)||v->top<0||v->bottom>=MAXYDIM)return 0;
    tex=td_world_texture(v->tile,0,(const unsigned char *)waloff[v->tile]);if(tex<0)return 0;
    td_world_reserve((count+7)/8,(count*2+3)&~3);
    w=td_world_command(v->destination,v->stride,count,world_raw_used,4,v->pal,0,0,td_surface_lights(td_render_sector,td_render_ceiling));p=world_commands[world_command_count-1].projected;
    w[4]=v->x1;w[5]=v->y1;w[6]=v->x3;w[7]=v->y3;w[8]=v->bits&255;w[9]=(v->bits>>8)&255;w[11]=tex;
    sectortype *sec=&sector[td_render_sector];walltype *a=&wall[sec->wallptr],*b=&wall[a->point2];double wx=b->x-a->x,wy=b->y-a->y,len=sqrt(wx*wx+wy*wy),h=td_render_ceiling?sec->ceilingheinum:sec->floorheinum,nz=td_render_ceiling?1.0:-1.0,nx,ny,norm;
    w[18]=td_render_sector;w[20]=td_render_ceiling;w[21]=v->x;w[22]=v->top;
    p[6]=a->x;p[7]=a->y;p[10]=td_render_ceiling?sec->ceilingz:sec->floorz;
    if(len>=1){p[0]=-wy*h/(len*256.0);p[1]=wx*h/(len*256.0);nx=-nz*p[0]/16.0;ny=-nz*p[1]/16.0;norm=sqrt(nx*nx+ny*ny+1.0);p[2]=nx/norm;p[3]=ny/norm;p[4]=nz/norm;p[5]=1;}
    w[21]=v->x;w[22]=v->top;p[8]=v->z;p[9]=v->dz;p[11]=v->reciprocal;
    for(int i=0;i<count;i++){world_raw[world_raw_used+i*2]=0;world_raw[world_raw_used+i*2+1]=(unsigned char)((base[i]-(long)palookup[v->pal])>>8);}
    world_raw_used+=(count*2+3)&~3;
    for(int i=0;i<count;i+=8){world_light_owner[world_light_count++]=world_command_count-1;world_tail_light=world_light_count-1;}return 1;
}
static void td_world_capture_impl(long dest,int stride,int count,int sampled)
{
    int i;unsigned long *w;unsigned char saved[MAXXDIM>MAXYDIM?MAXXDIM:MAXYDIM];if(!world_running||count<=0)return;
    if(sampled)world_tail_light=-1;
    for(i=0;i<count;i++)saved[i]=*(unsigned char *)(dest+i*stride);
    td_world_reserve(0,(count+3)&~3);
    w=td_world_command(dest,stride,count,world_raw_used,3,0,0,0,0);
    for(i=0;i<count;i++)world_raw[world_raw_used+i]=saved[i];
    memset(world_raw+world_raw_used+count,0,(-count)&3);world_raw_used+=(count+3)&~3;
}
static int td_world_flat(const TDFlatSpan *s)
{
    TDFlatSpan unlit;if(s->lit==2&&!td_flashlight_row_possible(s->y)){unlit=*s;unlit.lit=0;s=&unlit;}
    long tex=td_world_texture(s->tile,s->texture_scale==4,s->texture);if(tex<0){td_modern_draw_flat(s);td_world_capture_impl((long)s->destination,-1,s->right-s->left+1,s->lit);return 1;}
    long count=s->right-s->left+1,blocks=s->lit?(count+7)/8:0;td_world_reserve(blocks,0);
    unsigned long *w=td_world_command((long)s->destination,-1,count,tex,0,s->pal,s->ambient,s->lit?s->shade+(s->visibility>>8):s->ambient,s->lit);
    w[4]=s->u;w[5]=s->v;w[6]=s->du;w[7]=s->dv;w[8]=s->xbits;w[9]=s->ybits;w[18]=td_render_sector;w[20]=td_render_ceiling;w[21]=s->right;w[22]=s->y;w[23]=s->tile;
    double *projected=world_commands[world_command_count-1].projected;projected[10]=td_render_ceiling?sector[td_render_sector].ceilingz:sector[td_render_sector].floorz;
    for(long i=0;i<count&&s->lit;i+=8){long length=min(8,count-i);world_light_owner[world_light_count]=world_command_count-1;if(!world_field_mode){td_flat_light(s->right-i-length/2,s->y);memcpy(world_lights+world_light_count*3,sampled_rgb,24);}world_light_count++;world_tail_light=world_light_count-1;}return 1;
}
static int td_world_wall(const TDWallColumn *s)
{
    TDWallColumn unlit;if(s->lit==2&&!td_flashlight_column_possible(s->x)){unlit=*s;unlit.lit=0;s=&unlit;}
    long length=s->bottom-s->top;unsigned long bits=32-(s->shift&31),bytes=(unsigned long)tilesizx[s->tile]*tilesizy[s->tile]*(s->filtered?16:1),offset=(unsigned long)(s->texture-s->texture_base);
    if(s->filtered>=2){td_world_flush();td_modern_draw_wall(s);td_world_capture_impl((long)s->destination,s->stride,length,s->lit);return 1;}
    if(bits>=31||(!s->filtered&&(offset+(1UL<<bits)>bytes||(s->lit&&bits>8)))){
        td_modern_draw_wall(s);td_world_capture_impl((long)s->destination,s->stride,length,s->lit);return 1;
    }
    long tex=td_world_texture(s->tile,s->filtered!=0,s->texture_base);if(tex<0){td_modern_draw_wall(s);td_world_capture_impl((long)s->destination,s->stride,length,s->lit);return 1;}
    td_world_reserve(s->lit?(length+7)/8:0,0);
    unsigned long *w=td_world_command((long)s->destination,s->stride,length,tex+offset,s->filtered?2:1,s->pal,s->ambient,s->shade+(s->visibility>>8),s->lit);
    w[5]=s->v;w[7]=s->increment;w[9]=s->shift;w[11]=s->texture_height;w[18]=td_render_sector;w[19]=td_render_wall;w[21]=s->x;w[22]=s->top;
    if(s->lit&&world_field_mode){
        double *p=world_commands[world_command_count-1].projected;walltype *a=&wall[td_render_wall],*b=&wall[a->point2];double rx,ry,wx=b->x-a->x,wy=b->y-a->y,den,t,len;
        td_ray(min(((s->x>>2)<<2)+2,halfxdimen*2-1),&rx,&ry);den=rx*wy-ry*wx;len=sqrt(wx*wx+wy*wy);
        p[6]=a->x;p[7]=a->y;p[8]=wx;p[9]=wy;
        if(fabs(den)>=0.00001&&len>=1){t=((a->x-globalposx)*wy-(a->y-globalposy)*wx)/den;if(t>0){p[0]=globalposx+rx*(t-.25);p[1]=globalposy+ry*(t-.25);p[2]=t;p[3]=-wy/len;p[4]=wx/len;if((globalposx-p[0])*p[3]+(globalposy-p[1])*p[4]<0){p[3]=-p[3];p[4]=-p[4];}p[5]=1;}}
    }
    for(long y=s->top;y<s->bottom&&s->lit;y+=8){world_light_owner[world_light_count]=world_command_count-1;if(!world_field_mode){td_wall_light(s->x,y+min(8,s->bottom-y)/2);memcpy(world_lights+world_light_count*3,sampled_rgb,24);}world_light_count++;world_tail_light=world_light_count-1;}return 1;
}

static void td_world_report(void)
{
    fprintf(stdout,"GPU world summary: views=%lu draws=%lu CPU_replays=%lu pixels=%lu light_samples=%lu atlas_bytes=%lu record_ms=%.4f draw_read_ms=%.4f\n",world_views,world_draws,world_fallbacks,world_pixels,world_light_total,world_atlas_used,world_views?world_record_ms/world_views:0,world_views?world_draw_ms/world_views:0);
    fprintf(stdout,"GPU world fields: nodes=%lu mode=%d\n",world_nodes_total,world_field_mode);
    fprintf(stdout,"GPU world CPU node phases: lookup=%.4f scene=%.4f dispatch=%.4f finish=%.4f ms/call\n",world_node_times[0]/max(1UL,world_node_calls),world_node_times[1]/max(1UL,world_node_calls),world_node_times[2]/max(1UL,world_node_calls),world_node_times[3]/max(1UL,world_node_calls));
    fprintf(stdout,"GPU world exact samples: GPU=%lu CPU_fallbacks=%lu\n",world_gpu_exact,world_cpu_exact);
    fprintf(stdout,"GPU world node evaluation: GPU=%lu CPU_fallbacks=%lu audited=%lu\n",world_gpu_nodes,world_gpu_node_fallbacks,world_node_audits);
}

