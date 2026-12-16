/* Optional KVX replacements using the original Build voxel rasterizer.
   New integration code: GPL-2.0-or-later. Pack assets remain local. */
#include "duke3d.h"
int getzsofslope(short,long,long,long *,long *);
#include "monster-walk.inc"

#define TD_VOX_MODELS 2048
extern long voxoff[TD_VOX_MODELS][5];
int td_voxels_enabled;
static int loaded,available;
static short tile_model[MAXTILES];
static long tile_scale[MAXTILES];
static unsigned char tile_rotate[MAXTILES];
typedef struct {unsigned long size,crc;unsigned char *data;int failed;} TDVoxelModel;
static TDVoxelModel models[TD_VOX_MODELS];
static double voxel_load_times[TD_VOX_MODELS];
static int voxel_load_results[TD_VOX_MODELS];
typedef struct {long angle,x,y,z;short tile;unsigned char active,disabled;} TDVoxelHack;
static TDVoxelHack hacks[MAXSPRITES];
static int td_voxel_same_state(int base,int tile)
{
    if(base==tile)return 1;
    switch(base){
    case ACCESSSWITCH:case SLOTDOOR:case LIGHTSWITCH:case SPACEDOORSWITCH:
    case SPACELIGHTSWITCH:case FRANKENSTINESWITCH:case DIPSWITCH:case DIPSWITCH2:
    case DIPSWITCH3:case TECHSWITCH:case ACCESSSWITCH2:case LIGHTSWITCH2:
    case POWERSWITCH1:case POWERSWITCH2:case LOCKSWITCH1:case HANDSWITCH:
    case PULLSWITCH:case ALIENSWITCH:case HANDPRINTSWITCH:return tile==base+1;
    case MULTISWITCH:case NUKEBUTTON:return tile>base&&tile<=base+3;
    case TOILET:return tile==TOILETBROKE;
    case STALL:return tile==STALLBROKE;
    }
    return 0;
}
static unsigned long voxel_draws,voxel_fallbacks,voxel_floor_columns;
typedef struct {long tick,x,y,z;short tile,angle;unsigned char valid;} TDMonsterMotion;
static TDMonsterMotion monster_motion[MAXSPRITES];
static unsigned long monster_turn_samples;
static short td_monster_angle(short old,short current,long ratio)
{
    long delta=((current-old+1024)&2047)-1024;
    return (old+((delta*ratio)>>16))&2047;
}
void td_monster_motion_tick(void)
{
    int i;for(i=headspritestat[1];i>=0;i=nextspritestat[i]){
        spritetype *s=&sprite[i];TDMonsterMotion *m=&monster_motion[i];m->valid=0;
        if(s->extra<=0||!badguy(s))continue;
        m->valid=1;m->tick=lockclock;m->tile=s->picnum;m->angle=s->ang;m->x=s->x;m->y=s->y;m->z=s->z;
    }
}
void td_monster_motion_render(void *source,long ratio)
{
    spritetype *t=source,*s;TDMonsterMotion *m;
    if(t->owner<0||t->owner>=MAXSPRITES||t->statnum==99)return;
    s=&sprite[t->owner];m=&monster_motion[t->owner];
    if(s->statnum!=1||s->extra<=0||!m->valid||m->tick!=lockclock||m->tile!=s->picnum)return;
    if(labs(s->x-m->x)>4096||labs(s->y-m->y)>4096||labs(s->z-m->z)>(64L<<8)){
        t->x=s->x;t->y=s->y;t->z=s->z;t->ang=s->ang;return;
    }
    t->ang=td_monster_angle(m->angle,s->ang,max(0,min(65536L,ratio)));
    if(td_verifying&&m->angle!=s->ang&&ratio>0&&ratio<65536)monster_turn_samples++;
}
static char voxel_root[768]="voxels";
static const char *td_voxel_file(const char *name)
{
    static char path[1024];sprintf(path,"%s/%s",voxel_root,name);return path;
}

static unsigned long td_voxel_crc_reference(const unsigned char *p,long size)
{
    unsigned long crc=~0UL;int k;
    while(size--){crc^=*p++;for(k=0;k<8;k++)crc=(crc>>1)^(0xedb88320UL&-(long)(crc&1));}
    return ~crc;
}
static unsigned long td_voxel_crc_fast(const unsigned char *p,long size)
{
    static unsigned long table[256];static int ready;unsigned long crc=~0UL,value;int i,k;
    if(!ready){for(i=0;i<256;i++){value=i;for(k=0;k<8;k++)value=(value>>1)^(0xedb88320UL&-(long)(value&1));table[i]=value;}ready=1;}
    while(size--)crc=table[(crc^*p++)&255]^(crc>>8);
    return ~crc;
}
static unsigned long voxel_crc_audits;
static unsigned long td_voxel_crc(const unsigned char *p,long size)
{
    static int legacy=-1,verify;unsigned long crc;
    if(legacy<0){legacy=td_verifying&&getenv("TUINDUKE_TEST_LEGACY_VOXEL_CRC")!=NULL;verify=td_verifying&&getenv("TUINDUKE_VOXEL_CRC_AUDIT")!=NULL;}
    crc=legacy?td_voxel_crc_reference(p,size):td_voxel_crc_fast(p,size);
    if(verify){voxel_crc_audits++;if(crc!=td_voxel_crc_reference(p,size)){fputs("Voxel checksum mismatch\n",stderr);exit(3);}}
    return crc;
}
static void td_voxel_crc_verify(void)
{
    unsigned char data[32776];unsigned long random=0x5a93217bUL;volatile unsigned long result=0;
    long sizes[]={0,1,7,31,255,256,1023,32768};int i,j,errors=0;double start,fast,reference;FILE *f;
    if(!td_verifying||!getenv("TUINDUKE_VOXEL_CRC_AUDIT"))return;
    for(i=0;i<sizeof(data);i++){random^=random<<13;random^=random>>17;random^=random<<5;data[i]=(unsigned char)random;}
    for(i=0;i<8;i++)for(j=0;j<8;j++)if(td_voxel_crc_fast(data+j,sizes[i])!=td_voxel_crc_reference(data+j,sizes[i]))errors++;
    if(td_voxel_crc_fast((const unsigned char *)"123456789",9)!=0xcbf43926UL)errors++;
    start=td_profile_ms();for(i=0;i<32;i++)result^=td_voxel_crc_fast(data,32768);fast=td_profile_ms()-start;
    start=td_profile_ms();for(i=0;i<32;i++)result^=td_voxel_crc_reference(data,32768);reference=td_profile_ms()-start;
    f=fopen("voxel-crc-check.txt","w");if(f){fprintf(f,"length_alignment_cases=64\nstandard_crc32_vector=1\nbytes_per_timing=1048576\nfast_ms=%.4f\nreference_ms=%.4f\nresult=%lu\nerrors=%d\n",fast,reference,result,errors);fclose(f);}if(errors)exit(3);
}
static void td_voxel_init(void)
{
    FILE *f;char line[160];int tile,model,rotate;long scale;unsigned long size,crc;
    if(loaded)return;loaded=1;td_voxel_crc_verify();memset(tile_model,255,sizeof(tile_model));
    if(td_verifying&&getenv("TUINDUKE_TEST_NO_VOXEL_PACK"))return;
    f=fopen("autoload/active-voxels.txt","r");if(f){if(fgets(voxel_root,sizeof(voxel_root),f))voxel_root[strcspn(voxel_root,"\r\n")]=0;fclose(f);}
    f=fopen(td_voxel_file("models.txt"),"r");if(!f)return;
    while(fgets(line,sizeof(line),f))if(sscanf(line,"%d %lu %lu",&model,&size,&crc)==3&&model>=0&&model<TD_VOX_MODELS&&size>=908&&size<=16777216){models[model].size=size;models[model].crc=crc;}
    fclose(f);f=fopen(td_voxel_file("tiles.txt"),"r");if(!f)return;
    while(fgets(line,sizeof(line),f))if(sscanf(line,"%d %d %ld %d",&tile,&model,&scale,&rotate)==4&&tile>=0&&tile<MAXTILES&&model>=0&&model<TD_VOX_MODELS&&models[model].size&&scale>0&&scale<=1048576){tile_model[tile]=(short)model;tile_scale[tile]=scale;tile_rotate[tile]=rotate!=0;available++;}
    fclose(f);printf("Voxel pack: %d tile replacements available\n",available);
}
int td_voxels_available(void){td_voxel_init();return available>0;}
static int td_voxel_floor_magazine(const spritetype *s,int tile)
{
    return (tile==FEMMAG1||tile==FEMMAG2)&&(s->cstat&48)==32;
}
int td_voxel_transform(const void *source,int tile)
{
    const spritetype *s=source;int flags=td_voxel_floor_magazine(s,tile)?1:0;
    /* Face actors acquire camera-dependent flips during directional animation.
       Authored wall/floor flips describe actual model placement instead. */
    if((s->cstat&48)==16||(s->cstat&48)==32){
        flags|=16; /* Map-aligned geometry uses world XY units, not face-sprite pixel aspect. */
        if((s->cstat&48)==16)flags|=32; /* KVX pivots already register wall-mounted ART. */
        if(s->cstat&4)flags|=2;
        if(s->cstat&8)flags|=(s->cstat&32)?8:4;
    }
    return flags;
}
static int td_voxel_load_impl(int model)
{
    TDVoxelModel *m=&models[model];FILE *f;char path[80];unsigned char *data;unsigned long off,size,*header;int i;
    if(m->data)return 1;if(m->failed)return 0;m->failed=1;
    sprintf(path,"%04d.kvx",model);f=fopen(td_voxel_file(path),"rb");if(!f)return 0;
    data=malloc(m->size);if(!data){fclose(f);return 0;}
    if(fread(data,1,m->size,f)!=m->size||fgetc(f)!=EOF){fclose(f);free(data);return 0;}fclose(f);
    if(td_voxel_crc(data,m->size)!=m->crc){free(data);return 0;}
    off=0;for(i=0;i<5;i++){
        if(off+28>m->size-768){free(data);return 0;}header=(unsigned long *)(data+off);size=header[0];
        if(size<24||size>m->size-768-off-4||!header[1]||header[1]>256||!header[2]||header[2]>256||!header[3]||header[3]>256){free(data);return 0;}
        off+=size+4;
    }
    if(off!=m->size-768){free(data);return 0;}
    m->data=data;off=0;for(i=0;i<5;i++){size=*(unsigned long *)(data+off);voxoff[model][i]=(long)(data+off+4);off+=size+4;}
    return 1;
}
static int td_voxel_load(int model)
{
    int result;double start;
    if(models[model].data)return 1;if(models[model].failed)return 0;
    start=td_verifying?td_profile_ms():0;td_profile_scope(12,1);result=td_voxel_load_impl(model);td_profile_scope(12,0);
    if(td_verifying){voxel_load_times[model]=td_profile_ms()-start;voxel_load_results[model]=result;}
    return result;
}
static void td_voxel_audit(void);
void td_voxels_level(void)
{
    FILE *f;char name[80],line[240],map[80];const char *filename,*base;int fd,index,tile,disabled,count=0;long length,angle,x,y,z;unsigned long crc,size,actual;unsigned char *data;
    memset(monster_motion,0,sizeof(monster_motion));
    td_monster_walk_reset();
    if(td_verifying&&getenv("TUINDUKE_MOTION_AUDIT")){
        int errors=0;
        if(td_monster_angle(2040,8,0)!=2040||td_monster_angle(2040,8,32768)!=0||td_monster_angle(2040,8,65536)!=8)errors++;
        if(td_monster_angle(8,2040,32768)!=0||td_monster_angle(100,300,16384)!=150)errors++;
        printf("Monster motion audit: wrap_and_subtick_errors=%d\n",errors);if(errors)exit(3);
    }
    memset(hacks,0,sizeof(hacks));td_voxel_init();if(!available)return;
    if(td_verifying&&getenv("TUINDUKE_TEST_VOXEL_TILE_SWAP")){
        int from,to;if(sscanf(getenv("TUINDUKE_TEST_VOXEL_TILE_SWAP"),"%d,%d",&from,&to)==2&&from>=0&&from<MAXTILES&&to>=0&&to<MAXTILES)
            for(index=0;index<MAXSPRITES;index++)if(sprite[index].statnum<MAXSTATUS&&sprite[index].picnum==from)sprite[index].picnum=(short)to;
    }
    filename=boardfilename[0]&&ud.level_number==7&&ud.volume_number==0?boardfilename:level_file_names[ud.volume_number*11+ud.level_number];
    base=filename;for(name[0]=0;*filename;filename++)if(*filename=='/'||*filename=='\\')base=filename+1;
    strncpy(name,base,sizeof(name)-1);name[sizeof(name)-1]=0;
    filename=boardfilename[0]&&ud.level_number==7&&ud.volume_number==0?boardfilename:level_file_names[ud.volume_number*11+ud.level_number];
    fd=kopen4load((char *)filename,0);if(fd<0)return;length=kfilelength(fd);
    if(length<=0||length>16777216){kclose(fd);return;}data=malloc(length);if(!data){kclose(fd);return;}
    actual=kread(fd,data,length);kclose(fd);if(actual!=(unsigned long)length){free(data);return;}actual=td_voxel_crc(data,length);free(data);
    if(td_verifying&&getenv("TUINDUKE_TEST_MISMATCH_VOXEL_MAP"))actual^=1;
    f=fopen(td_voxel_file("maphacks.txt"),"r");if(!f)return;
    while(fgets(line,sizeof(line),f)){
        if(sscanf(line,"%79s %lu %lu %d %d %ld %ld %ld %ld %d",map,&crc,&size,&index,&tile,&angle,&x,&y,&z,&disabled)!=10)continue;
        if(stricmp(name,map)||crc!=actual||size!=(unsigned long)length||index<0||index>=MAXSPRITES||sprite[index].statnum>=MAXSTATUS)continue;
        if(!td_voxel_same_state(tile,sprite[index].picnum))continue; /* Reject unrelated reused slots, preserve authored state families. */
        hacks[index].active=1;hacks[index].disabled=disabled!=0;hacks[index].tile=(short)tile;
        hacks[index].angle=angle;hacks[index].x=x;hacks[index].y=y;hacks[index].z=z;count++;
    }
    fclose(f);printf("Voxel maphacks: %s CRC=%08lx, %d matching sprite fixes\n",name,actual,count);
    if(td_verifying&&getenv("TUINDUKE_VOXEL_STATE_AUDIT")){
        f=fopen("voxel-state.csv","w");if(f){
            fputs("index,tile,cstat,stat,sector,x,y,z,angle,xrepeat,yrepeat,model,hack_tile,hack_angle,hack_z,disabled\n",f);
            for(index=0;index<MAXSPRITES;index++)if(sprite[index].statnum<MAXSTATUS){spritetype *s=&sprite[index];TDVoxelHack *h=&hacks[index];
                fprintf(f,"%d,%d,%u,%d,%d,%ld,%ld,%ld,%d,%d,%d,%d,%d,%ld,%ld,%d\n",index,s->picnum,(unsigned short)s->cstat,s->statnum,s->sectnum,s->x,s->y,s->z,s->ang,s->xrepeat,s->yrepeat,tile_model[s->picnum],h->tile,h->angle,h->z,h->disabled);
            }fclose(f);
        }
    }
    if(td_verifying&&getenv("TUINDUKE_VOXEL_AUDIT"))td_voxel_audit();
}
int td_voxel_angle_frame(const void *source,int base,int offset)
{
    const spritetype *s=source;int model;
    if(!td_voxels_enabled||base<0||base>=MAXTILES||(s->cstat&2)||s->statnum==99)return offset;
    td_voxel_init();model=tile_model[base];if(model<0)return offset;
    if(s->owner>=0&&s->owner<MAXSPRITES&&hacks[s->owner].active&&td_voxel_same_state(hacks[s->owner].tile,sprite[s->owner].picnum)&&hacks[s->owner].disabled)return offset;
    return td_voxel_load(model)?0:offset;
}
int td_voxel_prepare(const void *source,void *replacement,int tile)
{
    const spritetype *s=source;spritetype *v=replacement;TDVoxelHack *h=NULL;int model;
    if(!td_voxels_enabled)return -1;td_voxel_init();
    if(tile<0||tile>=MAXTILES||s->owner<0||s->owner>=MAXSPRITES||(s->cstat&2)||s->statnum==99)return -1;
    model=tile_model[tile];if(model<0)return -1;
    if(hacks[s->owner].active&&td_voxel_same_state(hacks[s->owner].tile,sprite[s->owner].picnum))h=&hacks[s->owner];
    if(h&&h->disabled)return -1;
    if(!td_voxel_load(model)){voxel_fallbacks++;return -1;}
    *v=*s;v->cstat=(v->cstat&~(48|4|8))|48;
    if(td_voxel_floor_magazine(s,tile)){
        v->cstat&=~128;
        v->yoffset=-(signed char)((picanm[sprite[s->owner].picnum]>>16)&255);
    }
    v->xrepeat=max(1,min(255,((long)s->xrepeat*tile_scale[tile]+32768)>>16));
    v->yrepeat=max(1,min(255,((long)s->yrepeat*tile_scale[tile]+32768)>>16));
    if(tile==STALLBROKE&&(s->cstat&48)==16){
        /* The original broken KVX includes floor fragments. Its half-voxel
           pivot leaves a small seam at this mounting height; settle that
           seam without moving gameplay sprites or altering the asset. */
        long *header=(long *)(models[model].data+4),ceiling,floor,bottom,gap;
        getzsofslope(s->sectnum,s->x,s->y,&ceiling,&floor);
        bottom=v->z+((header[2]*128-256-header[5])*v->yrepeat)/64-((long)v->yoffset*v->yrepeat*4);
        gap=floor-bottom;if(gap>0&&gap<=(long)v->yrepeat*16)v->z+=gap;
    }
    if(h){v->ang=(v->ang+h->angle)&2047;v->x+=h->x;v->y+=h->y;v->z+=h->z;}
    if(tile_rotate[tile])v->ang=(v->ang+(td_lighting_clock<<3))&2047;
    voxel_draws++;return model;
}
void td_voxels_report(void){if(td_voxels_enabled)printf("Voxel summary: draws=%lu failed_models=%lu rotated_floor_columns=%lu\n",voxel_draws,voxel_fallbacks,voxel_floor_columns);if(td_verifying){int i;for(i=0;i<TD_VOX_MODELS;i++)if(voxel_load_times[i]>0)printf("Voxel asset load: model=%d bytes=%lu result=%d ms=%.4f\n",i,models[i].size,voxel_load_results[i],voxel_load_times[i]);if(voxel_crc_audits)printf("Voxel checksum: audited_files=%lu\n",voxel_crc_audits);printf("Monster motion: interpolated_turns=%lu\n",monster_turn_samples);printf("Fluid walking: enabled=%d checks=%lu substeps=%lu overlap_fallbacks=%lu\n",td_fluid_monsters,td_walk_checks,td_walk_steps,td_walk_overlaps);}}
int td_voxel_floor_column(const void *mip,int x,int y,unsigned char *out)
{
    /* Sample the original KVX with a quarter-turn about local X. Nothing is
       written into model memory or saved as a new model. Logical (x,y,z)
       addresses original (x,z,old_zsize-1-y). */
    const unsigned long *h=mip;const unsigned char *table=(const unsigned char *)mip+24,*p,*end;
    const unsigned long *xs=(const unsigned long *)table;const unsigned short *ys;
    unsigned char colors[256],faces[256],present[256];int z,target=(int)h[2]-1-y,n=0,mask,turned,start,count,last;
    memset(present,0,sizeof(present));voxel_floor_columns++;
    for(z=0;z<(int)h[1];z++){
        ys=(const unsigned short *)(table+(h[0]+1)*4+x*(h[1]+1)*2);
        p=table+xs[x]+ys[z];end=table+xs[x]+ys[z+1];
        while(p<end){
            if(target>=p[0]&&target<p[0]+p[1]){
                colors[z]=p[3+target-p[0]];mask=p[2]&15;
                if(target==p[0])mask|=p[2]&16;if(target==p[0]+p[1]-1)mask|=p[2]&32;
                turned=(mask&3)|((mask&4)<<2)|((mask&8)<<2)|((mask&16)>>1)|((mask&32)>>3);
                faces[z]=(unsigned char)turned;present[z]=1;break;
            }
            p+=p[1]+3;
        }
    }
    z=0;while(z<(int)h[1]){
        if(!present[z]){z++;continue;}start=z;mask=faces[z];
        do{last=faces[z];z++;}while(z<(int)h[1]&&present[z]&&z-start<255&&(faces[z]&15)==(mask&15)&&!(last&32)&&!(faces[z]&16));
        count=z-start;out[n++]=(unsigned char)start;out[n++]=(unsigned char)count;out[n++]=(mask&31)|(last&32);
        memcpy(out+n,colors+start,count);n+=count;
    }
    return n;
}
int td_voxel_column(const void *mip,int x,int y,unsigned char *out,int flags)
{
    const unsigned long *h=mip,*xs;const unsigned short *ys;const unsigned char *table=(const unsigned char *)mip+24,*p,*end;
    unsigned char column[1024];int bytes,n=0,k,start,count,mask,zsize=(flags&1)?h[1]:h[2],ysize=(flags&1)?h[2]:h[1];
    if((flags&15)==1)return td_voxel_floor_column(mip,x,y,out);
    if(flags&2)x=h[0]-1-x;if(flags&8)y=ysize-1-y;
    if(flags&1)bytes=td_voxel_floor_column(mip,x,y,column);
    else{xs=(const unsigned long *)table;ys=(const unsigned short *)(table+(h[0]+1)*4+x*(h[1]+1)*2);
        p=table+xs[x]+ys[y];bytes=(int)(ys[y+1]-ys[y]);memcpy(column,p,bytes);}
    for(p=column,end=column+bytes;p<end;p+=count+3){
        start=p[0];count=p[1];mask=p[2];
        if(flags&2)mask=(mask&~3)|((mask&1)<<1)|((mask&2)>>1);
        if(flags&8)mask=(mask&~12)|((mask&4)<<1)|((mask&8)>>1);
        if(flags&4){start=zsize-start-count;mask=(mask&~48)|((mask&16)<<1)|((mask&32)>>1);}
        out[n++]=(unsigned char)start;out[n++]=(unsigned char)count;out[n++]=(unsigned char)mask;
        for(k=0;k<count;k++)out[n++]=p[3+((flags&4)?count-1-k:k)];
    }
    /* Vertical reflection reverses slab order as well as color order. */
    if(flags&4){memcpy(column,out,n);bytes=n;n=0;while(bytes){
        for(p=column;p+p[1]+3<column+bytes;p+=p[1]+3);count=p[1]+3;memcpy(out+n,p,count);n+=count;bytes=(int)(p-column);
    }}
    return n;
}
static int td_voxel_floor_audit(int tile)
{
    TDVoxelModel *m=&models[tile_model[tile]];unsigned long off=0,expected=0,actual=0,hash1=0,hash2=0;
    const unsigned long *h,*xs;const unsigned short *ys;const unsigned char *mip,*table,*p,*end;unsigned char column[1024];int level,x,y,z,k,bytes;
    for(level=0;level<5;level++){
        mip=m->data+off+4;h=(const unsigned long *)mip;table=mip+24;xs=(const unsigned long *)table;
        for(x=0;x<(int)h[0];x++){
            ys=(const unsigned short *)(table+(h[0]+1)*4+x*(h[1]+1)*2);
            for(y=0;y<(int)h[1];y++)for(p=table+xs[x]+ys[y],end=table+xs[x]+ys[y+1];p<end;p+=p[1]+3)
                for(k=0;k<p[1];k++){z=p[0]+k;expected++;hash1+=(x*73856093UL)^(y*19349663UL)^(z*83492791UL)^((p[3+k]+1)*2654435761UL);}
            for(y=0;y<(int)h[2];y++){
                bytes=td_voxel_floor_column(mip,x,y,column);
                for(p=column,end=column+bytes;p<end;p+=p[1]+3)for(k=0;k<p[1];k++){
                    z=p[0]+k;actual++;hash2+=(x*73856093UL)^(z*19349663UL)^((h[2]-1-y)*83492791UL)^((p[3+k]+1)*2654435761UL);
                }
            }
        }
        off+=*(const unsigned long *)(m->data+off)+4;
    }
    return expected!=actual||hash1!=hash2||td_voxel_crc(m->data,m->size)!=m->crc;
}
static int td_voxel_mirror_audit(void)
{
    int tiles[]={1009,596,FEMMAG1,FEMMAG2},ti,level,flags,x,y,z,k,bytes,nx,ny,nz,mask,turned,errors=0,last;
    unsigned long off,expected,actual,hash1,hash2;TDVoxelModel *m;const unsigned long *h,*xs;
    const unsigned short *ys;const unsigned char *mip,*table,*p,*end;unsigned char column[1024];
    for(ti=0;ti<4;ti++){
        m=&models[tile_model[tiles[ti]]];off=0;
        for(level=0;level<5;level++){
            mip=m->data+off+4;h=(const unsigned long *)mip;table=mip+24;xs=(const unsigned long *)table;
            for(flags=2;flags<16;flags+=2){
                expected=actual=hash1=hash2=0;
                for(x=0;x<(int)h[0];x++)for(y=0;y<(int)h[1];y++){
                    ys=(const unsigned short *)(table+(h[0]+1)*4+x*(h[1]+1)*2);
                    for(p=table+xs[x]+ys[y],end=table+xs[x]+ys[y+1];p<end;p+=p[1]+3)for(k=0;k<p[1];k++){
                        z=p[0]+k;nx=(flags&2)?h[0]-1-x:x;ny=(flags&8)?h[1]-1-y:y;nz=(flags&4)?h[2]-1-z:z;
                        mask=p[2]&15;if(!k)mask|=p[2]&16;if(k==p[1]-1)mask|=p[2]&32;turned=mask;
                        if(flags&2)turned=(turned&~3)|((turned&1)<<1)|((turned&2)>>1);
                        if(flags&8)turned=(turned&~12)|((turned&4)<<1)|((turned&8)>>1);
                        if(flags&4)turned=(turned&~48)|((turned&16)<<1)|((turned&32)>>1);
                        expected++;hash1+=(nx*73856093UL)^(ny*19349663UL)^(nz*83492791UL)^((p[3+k]+1)*2654435761UL)^(turned*2246822519UL);
                    }
                    bytes=td_voxel_column(mip,x,y,column,flags);last=-1;
                    for(p=column,end=column+bytes;p<end;p+=p[1]+3){
                        if(p[0]<=last)errors++;last=p[0]+p[1]-1;
                        for(k=0;k<p[1];k++){
                            z=p[0]+k;mask=p[2]&15;if(!k)mask|=p[2]&16;if(k==p[1]-1)mask|=p[2]&32;
                            actual++;hash2+=(x*73856093UL)^(y*19349663UL)^(z*83492791UL)^((p[3+k]+1)*2654435761UL)^(mask*2246822519UL);
                        }
                    }
                }
                if(expected!=actual||hash1!=hash2)errors++;
            }
            off+=*(const unsigned long *)(m->data+off)+4;
        }
        if(td_voxel_crc(m->data,m->size)!=m->crc)errors++;
    }
    return errors;
}
static void td_voxel_audit(void)
{
    int i,errors=0,count=0,large=0,fixes=0,excluded=0,old=td_voxels_enabled,result;FILE *f;spritetype input,output,saved;
    td_voxels_enabled=1;
    for(i=0;i<TD_VOX_MODELS;i++)if(models[i].size){count++;if(!td_voxel_load(i))errors++;if(i>255)large++;}
    for(i=0;i<MAXSPRITES;i++)if(hacks[i].active){
        input=sprite[i];input.owner=i;saved=input;result=td_voxel_prepare(&input,&output,input.picnum);
        if(memcmp(&saved,&input,sizeof(input)))errors++;
        if(hacks[i].disabled){excluded++;if(result>=0)errors++;}
        else if(result>=0){fixes++;if(output.x!=input.x+hacks[i].x||output.y!=input.y+hacks[i].y||output.z!=input.z+hacks[i].z||output.pal!=input.pal)errors++;}
    }
    if(tile_model[1680]<0||tile_model[1680]!=tile_model[1684])errors++;
    if(!td_voxel_same_state(SLOTDOOR,SLOTDOOR+1)||td_voxel_same_state(SLOTDOOR,ACCESSSWITCH)||!td_voxel_same_state(STALL,STALLBROKE))errors++;
    {
        short player=ps[0].i,original=sprite[player].picnum;int frame;
        sprite[player].picnum=TOILETWATER;input=sprite[player];input.owner=player;input.cstat=0;
        for(frame=0;frame<4;frame++)if(td_voxel_prepare(&input,&output,TOILETWATER+frame)!=tile_model[TOILETWATER+frame])errors++;
        sprite[player].picnum=original;
    }
    input=sprite[ps[0].i];input.picnum=ACCESSCARD;input.owner=ps[0].i;input.cstat=0;
    input.picnum=568;input.cstat=32;saved=input;
    if(td_voxel_prepare(&input,&output,568)!=tile_model[568]||memcmp(&saved,&input,sizeof(input)))errors++;
    input.cstat=97;if(td_voxel_prepare(&input,&output,568)!=tile_model[568])errors++;
    input.cstat=0;if(td_voxel_prepare(&input,&output,568)<0)errors++;
    {
        int magazine,alignment,flip;int tiles[]={FEMMAG1,FEMMAG2};
        for(magazine=0;magazine<2;magazine++){
            int tile=tiles[magazine];
            if(tile_model[tile]<0){errors++;continue;}
            errors+=td_voxel_floor_audit(tile);
            for(alignment=0;alignment<=32;alignment+=16)for(flip=0;flip<16;flip+=4){
                input.picnum=tile;input.cstat=alignment|flip;saved=input;
                if(td_voxel_prepare(&input,&output,tile)!=tile_model[tile]||memcmp(&saved,&input,sizeof(input)))errors++;
                if((td_voxel_transform(&input,tile)&1)!=(alignment==32))errors++;
            }
        }
    }
    errors+=td_voxel_mirror_audit();
    input.cstat=20;if(td_voxel_transform(&input,1009)!=50)errors++;
    input.cstat=24;if(td_voxel_transform(&input,1009)!=52)errors++;
    input.cstat=4;if(td_voxel_transform(&input,1009)!=0)errors++;
    input.picnum=ACCESSCARD;
    if(td_voxel_angle_frame(&input,1680,4)!=0)errors++;
    input.cstat=2;if(td_voxel_prepare(&input,&output,ACCESSCARD)>=0)errors++;
    input.cstat=0;td_voxels_enabled=0;if(td_voxel_prepare(&input,&output,ACCESSCARD)>=0||td_voxel_angle_frame(&input,1680,4)!=4)errors++;
    td_voxels_enabled=old;
    f=fopen("voxel-check.txt","w");if(f){fprintf(f,"models_loaded=%d\nindices_above_255=%d\nmaphack_replacements_checked=%d\nmaphack_exclusions_checked=%d\nfloor_magazine_uses_original_kvx=1\nfloor_magazine_models_checked=2\nfloor_rotation_mips_and_colors_checked=5\nupright_magazine_voxel_checked=1\nmirror_models_checked=4\nmirror_mip_levels_checked=5\nmirror_axis_combinations_checked=7\nmap_aligned_aspect_checked=1\nerrors=%d\n",count,large,fixes,excluded,errors);fclose(f);}
    if(errors){fprintf(stderr,"Voxel audit failed: %d\n",errors);exit(3);}
}
