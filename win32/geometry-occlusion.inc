/* Included in the generated original renderer, where Build's saved wall
   silhouettes are available. Cache exact perspective wall depths per screen
   column; blood and voxel slabs share them instead of testing object origins.
   Rebuilt lazily per view, with retained allocations and binary-search queries. */
typedef struct { double depth; long top,bottom; } TDOcclusionStep;
typedef struct { TDOcclusionStep *steps; long capacity,count; unsigned long view; double near_depth,far_depth; long top,bottom; } TDOcclusionColumn;
static TDOcclusionColumn td_occlusion_columns[MAXXDIM];
static unsigned long td_occlusion_view;
static long td_voxel_top[MAXXDIM],td_voxel_bottom[MAXXDIM];
static long td_blood_plane_z;
#define TD_FLOOR_BLOCKS ((MAXXDIM+31)/32)
static unsigned long td_floor_mask[TD_FLOOR_BLOCKS][MAXYDIM+1],td_floor_view[TD_FLOOR_BLOCKS];
static long td_floor_z[TD_FLOOR_BLOCKS];
static unsigned long td_occlusion_builds,td_occlusion_queries,td_occlusion_hits,td_occlusion_errors,td_occlusion_checks;
static unsigned long td_floor_checks;
static unsigned long td_voxel_far_rejected;
static unsigned long td_voxel_far_reciprocals;
static void td_voxel_geometry_update(void);
static void td_voxel_volume_report(void);
static void td_voxel_volume_verify(void);

static unsigned long td_voxel_recip(long depth)
{
    long index=depth>>14;
    if((unsigned long)index<16384UL)return distrecip[index];
    if(index<=0)return 0;
    if(td_verifying)td_voxel_far_reciprocals++;
    /* Same integer quotient as the original table, without its 16K-index
       distance limit. Common near samples still use the unchanged lookup. */
    return (unsigned long)divscale20(xdimen,index);
}
static unsigned long td_occlusion_blood_pixels,td_occlusion_voxel_pixels,td_voxel_mips[5];

static void td_occlusion_report(void)
{
    td_voxel_volume_report();
    printf("Voxel distance: far_rejected=%lu far_reciprocals=%lu\n",td_voxel_far_rejected,td_voxel_far_reciprocals);
    printf("Geometry clipping: columns=%lu queries=%lu interval_hits=%lu blood_hidden=%lu voxel_hidden=%lu checks=%lu floor_checks=%lu errors=%lu mips=%lu,%lu,%lu,%lu,%lu\n",td_occlusion_builds,td_occlusion_queries,td_occlusion_hits,td_occlusion_blood_pixels,td_occlusion_voxel_pixels,td_occlusion_checks,td_floor_checks,td_occlusion_errors,td_voxel_mips[0],td_voxel_mips[1],td_voxel_mips[2],td_voxel_mips[3],td_voxel_mips[4]);
    if(td_occlusion_errors)fputs("Geometry clipping cache audit FAILED\n",stderr);
}

static int td_occlusion_compare(const void *a,const void *b)
{
    double x=((const TDOcclusionStep *)a)->depth,y=((const TDOcclusionStep *)b)->depth;
    return x<y?-1:x>y?1:0;
}
static void td_occlusion_begin(void)
{
    long x;static int registered;
    td_voxel_geometry_update();
    td_voxel_volume_verify();
    if(td_verifying&&!registered){atexit(td_occlusion_report);registered=1;}
    if(!++td_occlusion_view){for(x=0;x<MAXXDIM;x++)td_occlusion_columns[x].view=0;memset(td_floor_view,0,sizeof(td_floor_view));td_occlusion_view=1;}
}
#include "voxel-volume.inc"
static void td_occlusion_bounds(long x,double depth,long *top,long *bottom)
{
    TDOcclusionColumn *c=&td_occlusion_columns[x];TDOcclusionStep *s,*grown;
    long i,j,n,width,at,lo,hi,mid,t,b;double denominator;
    if(td_verifying)td_occlusion_queries++;
    if(c->view==td_occlusion_view&&depth>c->near_depth&&depth<=c->far_depth){
        *top=c->top;*bottom=c->bottom;if(td_verifying)td_occlusion_hits++;return;
    }
    *top=(long)startumost[x+windowx1]-windowy1;
    *bottom=(long)startdmost[x+windowx1]-windowy1;
    if(c->view!=td_occlusion_view){
        n=0;
        for(i=0;i<smostwallcnt;i++){j=smostwall[i];if(x>=xb1[j]&&x<=xb2[j])n++;}
        if(n>c->capacity){
            grown=(TDOcclusionStep *)realloc(c->steps,(n+8)*sizeof(*grown));
            if(!grown){fputs("Afterburn: cannot allocate geometry clipping cache\n",stderr);exit(3);}
            c->steps=grown;c->capacity=n+8;
        }
        c->count=0;c->view=td_occlusion_view;c->near_depth=c->far_depth=-1;
        if(td_verifying)td_occlusion_builds++;
        for(i=0;i<smostwallcnt;i++){
            j=smostwall[i];if(x<xb1[j]||x>xb2[j])continue;
            width=xb2[j]-xb1[j];
            denominator=(double)(xb2[j]-x)*yb2[j]+(double)(x-xb1[j])*yb1[j];
            if(yb1[j]<=0||yb2[j]<=0)continue;
            s=&c->steps[c->count++];
            s->depth=width&&denominator>0?(double)yb1[j]*yb2[j]*width/denominator:(double)min(yb1[j],yb2[j]);
            at=smoststart[i]+x-xb1[j];s->top=*top;s->bottom=*bottom;
            if(smostwalltype[i]==0){s->top=ydimen;s->bottom=0;}
            else if(smostwalltype[i]==1)s->top=max(s->top,smost[at]);
            else if(smostwalltype[i]==2)s->bottom=min(s->bottom,smost[at]);
        }
        if(c->count>1)qsort(c->steps,c->count,sizeof(*c->steps),td_occlusion_compare);
        t=*top;b=*bottom;
        for(i=0;i<c->count;i++){s=&c->steps[i];t=max(t,s->top);b=min(b,s->bottom);s->top=t;s->bottom=b;}
    }
    lo=0;hi=c->count;
    while(lo<hi){mid=(lo+hi)>>1;if(c->steps[mid].depth<depth)lo=mid+1;else hi=mid;}
    if(lo){s=&c->steps[lo-1];*top=s->top;*bottom=s->bottom;}
    c->near_depth=lo?c->steps[lo-1].depth:0;
    c->far_depth=lo<c->count?c->steps[lo].depth:1.0e300;
    c->top=*top;c->bottom=*bottom;
    if(td_verifying&&td_occlusion_checks<4096){
        /* Independent unsorted walk checks cumulative masks and binary lookup
           on actual scene queries, including duplicate wall depths. */
        td_occlusion_checks++;t=(long)startumost[x+windowx1]-windowy1;b=(long)startdmost[x+windowx1]-windowy1;
        for(i=0;i<smostwallcnt;i++){
            double wall_depth;
            j=smostwall[i];if(x<xb1[j]||x>xb2[j]||yb1[j]<=0||yb2[j]<=0)continue;
            width=xb2[j]-xb1[j];denominator=(double)(xb2[j]-x)*yb2[j]+(double)(x-xb1[j])*yb1[j];
            wall_depth=width&&denominator>0?(double)yb1[j]*yb2[j]*width/denominator:(double)min(yb1[j],yb2[j]);
            if(depth<=wall_depth)continue;
            at=smoststart[i]+x-xb1[j];
            if(smostwalltype[i]==0){t=ydimen;b=0;}
            else if(smostwalltype[i]==1)t=max(t,smost[at]);
            else if(smostwalltype[i]==2)b=min(b,smost[at]);
        }
        if(t!=*top||b!=*bottom)td_occlusion_errors++;
    }
}
static void td_voxel_column_bounds(long left,long width,double depth)
{
    long x;for(x=left;x<left+width;x++)td_occlusion_bounds(x,depth,&td_voxel_top[x],&td_voxel_bottom[x]);
}
static int td_control_visible(const spritetype *s)
{
    long x,y,z,cx,cy,cz,dx,dy,hx,hz,ceiling,floor,xoff,yoff;short sect;int i,tile=s->picnum;
    if((s->cstat&48)!=16)return 1;
    if(!((tile>=130&&tile<=149)||(tile>=162&&tile<=171)||tile==712||tile==713||(tile>=860&&tile<=865)||tile==1111||tile==1112||tile==1122||tile==1123||tile==1142||tile==1143||tile==1155||tile==1156))return 1;
    hx=(long)tilesizx[tile]*s->xrepeat/8;hz=(long)tilesizy[tile]*s->yrepeat*2;
    dx=mulscale14(hx,sintable[s->ang&2047]);dy=-mulscale14(hx,sintable[(s->ang+512)&2047]);
    /* Sample the centre and corners on the visible side of small control
       panels. This also handles a notmd ART fallback below a raised counter,
       where the old painter mask leaves a few pixels visible through it. */
    xoff=(long)(signed char)(picanm[tile]>>8)+s->xoffset;yoff=(long)(signed char)(picanm[tile]>>16)+s->yoffset;
    if(s->cstat&4)xoff=-xoff;if(s->cstat&8)yoff=-yoff;
    cx=s->x-mulscale16(s->xrepeat*sintable[s->ang&2047],xoff)+(sintable[(s->ang+512)&2047]>>13);
    cy=s->y+mulscale16(s->xrepeat*sintable[(s->ang+512)&2047],xoff)+(sintable[s->ang&2047]>>13);
    cz=s->z-((s->cstat&128)?0:hz)-yoff*s->yrepeat*4;
    for(i=0;i<5;i++){
        x=cx+(i?((i&1)?dx:-dx):0);y=cy+(i?((i&1)?dy:-dy):0);z=cz+(i?((i&2)?hz:-hz):0);
        sect=s->sectnum;updatesector(x,y,&sect);if(sect<0)continue;
        getzsofslope(sect,x,y,&ceiling,&floor);if(z<=ceiling||z>=floor)continue;
        if(cansee(globalposx,globalposy,globalposz,globalcursectnum,x,y,z,sect))return 1;
    }
    return 0;
}
static long td_floor_depth_y(double numerator,double depth)
{
    double value;long row;
    if(depth<=0)return ydimen;
    value=numerator/depth;
    if(value>=ydimen-globalhoriz)return ydimen;
    row=(long)value;if((double)row<value)row++;
    return max(0,globalhoriz+row);
}
static void td_floor_block_mask(long block)
{
    TDOcclusionColumn *c;long x,end,i,a,b,t,bot,k;
    double numerator=(double)(td_blood_plane_z-globalposz)*xdimenscale/32.0;
    unsigned long *mask=td_floor_mask[block],bits,state=0;
    memset(mask,0,(ydimen+1)*sizeof(*mask));end=min(xdimen,(block+1)<<5);
    for(x=block<<5;x<end;x++){
        c=&td_occlusion_columns[x];td_occlusion_bounds(x,1.0,&t,&bot);bits=1UL<<(x&31);
        for(i=0;i<=c->count;i++){
            a=i<c->count?td_floor_depth_y(numerator,c->steps[i].depth):max(0,globalhoriz+1);
            b=i?td_floor_depth_y(numerator,c->steps[i-1].depth):ydimen;
            t=i?c->steps[i-1].top:(long)startumost[x+windowx1]-windowy1;
            bot=i?c->steps[i-1].bottom:(long)startdmost[x+windowx1]-windowy1;
            a=max(a,max(t,globalhoriz+1));b=min(b,min(bot,ydimen));if(a>=b)continue;
            /* Visible depth intervals become two bit events; a prefix XOR
               fills all 32 columns together without a per-pixel rebuild. */
            mask[a]^=bits;mask[b]^=bits;
        }
    }
    for(k=0;k<ydimen;k++){state^=mask[k];mask[k]=state;}
    td_floor_z[block]=td_blood_plane_z;td_floor_view[block]=td_occlusion_view;
    if(td_verifying&&td_floor_checks<4096){
        /* Compare the bit mask against direct depth queries across the view.
           These calls exercise a different path from interval-to-row filling. */
        for(x=block<<5;x<end&&td_floor_checks<4096;x++)
            for(k=max(0,globalhoriz+1);k<ydimen&&td_floor_checks<4096;k+=max(1,ydimen/128)){
                int visible;
                td_occlusion_bounds(x,numerator/(k-globalhoriz),&t,&bot);
                visible=(mask[k]&(1UL<<(x&31)))!=0;
                if(visible!=(k>=t&&k<bot))td_occlusion_errors++;
                td_floor_checks++;
            }
    }
}
static int td_floor_blood(const spritetype *s)
{
    return s->statnum==99&&(s->cstat&48)==32&&s->picnum>=6040&&s->picnum<=6102;
}
static void td_blood_geometry_hline(long left,long right,long y,unsigned long u,unsigned long v,unsigned long du,unsigned long dv)
{
    long x,run,block,end;unsigned long mask,range;
    if(y<=globalhoriz||td_blood_plane_z<=globalposz)return;
    run=-1;x=left;
    while(x<=right){
        block=x>>5;end=min(right,(block<<5)+31);
        if(td_floor_view[block]!=td_occlusion_view||td_floor_z[block]!=td_blood_plane_z)td_floor_block_mask(block);
        range=(0xffffffffUL<<(x&31))&(0xffffffffUL>>(31-(end&31)));
        mask=td_floor_mask[block][y]&range;
        if(mask==range){if(run<0)run=x;x=end+1;continue;}
        for(;x<=end;x++){
            if(mask&(1UL<<(x&31))){if(run<0)run=x;continue;}
            if(td_verifying)td_occlusion_blood_pixels++;
            if(run>=0){
                td_blood_hline((const unsigned char *)globalbufplc,u+du*(run-left),v+dv*(run-left),du,dv,(int)(x-run),(unsigned char *)(ylookup[y]+run+frameoffset),picsiz[globalpicnum]&15,(picsiz[globalpicnum]>>4)&15,(const unsigned char *)asm3,(globalorientation&2)!=0);
                run=-1;
            }
        }
    }
    if(run>=0)td_blood_hline((const unsigned char *)globalbufplc,u+du*(run-left),v+dv*(run-left),du,dv,(int)(right+1-run),(unsigned char *)(ylookup[y]+run+frameoffset),picsiz[globalpicnum]&15,(picsiz[globalpicnum]>>4)&15,(const unsigned char *)asm3,(globalorientation&2)!=0);
}
