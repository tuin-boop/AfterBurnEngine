/* Full-span work stays within one optimized module. Same 8-pixel samples. */
template<int XB,int YB> static int td_modern_flat(const TDFlatSpan *s)
{
    TDFlatSpan unlit;if(s->lit==2&&!td_flashlight_row_possible(s->y)){unlit=*s;unlit.lit=0;s=&unlit;}
    unsigned long u=s->u,v=s->v;unsigned char *destination=s->destination;
    int xb=XB>=0?XB:s->xbits,yb=YB>=0?YB:s->ybits;
    static int disable_preparation=-1;if(disable_preparation<0)disable_preparation=td_verifying&&getenv("TUINDUKE_TEST_NO_FLAT_PREPARED")!=NULL;
    unsigned long flat_view=0;int flat_prepared=!disable_preparation&&s->lit&&gpu_light_stage!=1;
    if(flat_prepared){flat_view=td_sample_view();td_sector_lights(td_render_sector);td_flat_front_begin(flat_view);}
    for(long right=s->right;right>=s->left;){
        long left=!s->lit?s->left:max(s->left,right-7),count=right-left+1;
        if(gpu_light_stage==1)td_defer_reserve(count);
        long light=s->lit?td_flat_light_prepared((left+right)/2,s->y,flat_view,flat_prepared):0;
        if(gpu_light_stage==1){
            unsigned char *row;unsigned short *pixels=td_defer_start(destination,-1,count,s->pal,s->ambient,s->lit?s->shade+(s->visibility>>8):s->ambient,light,s->lit,&row);
            for(long i=0;i<count;i++){
                unsigned long index=((u>>((32-xb)&31))<<yb)|(yb?(v>>(32-yb)):0);unsigned char texel=s->texture[index];
                pixels[i]=row?row[texel]:texel;u-=s->du;v-=s->dv;
            }
            destination-=count;right=left-1;continue;
        }
        long shade=min(max(s->shade-light+(s->visibility>>8),0),numpalookups-1);
        unsigned char *row=s->lit?(unsigned char *)td_color_lookup(s->pal,s->ambient,shade):(unsigned char *)palookup[s->pal]+(s->ambient<<8);
        for(long i=0;i<count;i++){
            unsigned long index=((u>>((32-xb)&31))<<yb)|(yb?(v>>(32-yb)):0);
            *destination--=row[s->texture[index]];u-=s->du;v-=s->dv;
        }
        right=left-1;
    }
    return 1;
}
static int td_modern_draw_flat(const TDFlatSpan *s)
{
    switch((s->xbits<<4)|s->ybits){
#define TD_FLAT_CASE(x,y) case ((x)<<4)|(y):return td_modern_flat<x,y>(s)
        TD_FLAT_CASE(6,6);TD_FLAT_CASE(6,7);TD_FLAT_CASE(6,8);
        TD_FLAT_CASE(7,6);TD_FLAT_CASE(7,7);TD_FLAT_CASE(7,8);
        TD_FLAT_CASE(8,6);TD_FLAT_CASE(8,7);TD_FLAT_CASE(8,8);
        TD_FLAT_CASE(9,9);
#undef TD_FLAT_CASE
        default:return td_modern_flat<-1,-1>(s);
    }
}
template<int SHIFT,int FILTER> static int td_modern_wall(const TDWallColumn *s)
{
    TDWallColumn unlit;if(s->lit==2&&!td_flashlight_column_possible(s->x)){unlit=*s;unlit.lit=0;s=&unlit;}
    unsigned long v=s->v;unsigned char *destination=s->destination;
    int shift=SHIFT>=0?SHIFT:(s->shift&31);
    if(gpu_light_stage==1&&FILTER>=2){td_defer_flush();gpu_light_stage=0;td_light_view();}
    if(s->lit&&FILTER<2&&gpu_light_stage!=1)td_wall_palette_begin(s->x,s->pal,s->ambient,s->shade+(s->visibility>>8));
    for(long y=s->top;y<s->bottom;){
        long length=!s->lit?s->bottom-y:min(8,s->bottom-y);
        if(gpu_light_stage==1)td_defer_reserve(length);
        long light=(!s->lit||FILTER>=2||gpu_light_stage!=1)?0:td_wall_light(s->x,y+length/2);
        if(gpu_light_stage==1){
            unsigned char *row;unsigned short *pixels=td_defer_start(destination,s->stride,length,s->pal,s->ambient,s->shade+(s->visibility>>8),light,s->lit,&row);
            for(long i=0;i<length;i++){
                unsigned long index=v>>shift;if(FILTER&&index>=(unsigned long)s->texture_height)index%=s->texture_height;
                unsigned char texel=s->texture[index];unsigned long palette_index=(FILTER?0:(index&~255UL))|texel;
                pixels[i]=(unsigned short)(row?row[palette_index]:palette_index);v+=s->increment;
            }
            destination+=s->stride*length;y+=length;continue;
        }
        long shade=min(max(s->shade-light+(s->visibility>>8),0),numpalookups-1);
        unsigned char *row=(!s->lit||FILTER>=2)?(unsigned char *)palookup[s->pal]+(shade<<8):td_wall_palette(s->x,y+length/2);
        for(long i=0;i<length;i++){
            unsigned long index=v>>shift;
            if(FILTER&&index>=(unsigned long)s->texture_height){
                if(FILTER>=2){v+=s->increment;destination+=s->stride;continue;}
                index%=s->texture_height;
            }
            /* Match vlineasm1's BL replacement, including its high index bits. */
            unsigned char texel=s->texture[index];
            if(FILTER<2||texel!=255)*destination=row[(FILTER?0:(index&~255UL))|texel];v+=s->increment;destination+=s->stride;
        }
        y+=length;
    }
    return 1;
}
static int td_modern_art_sprite(const TDArtSprite *s)
{
    long bx=s->bx,by=s->by,w=s->width*4,h=s->height*4;
    for(long x=s->x1;x<s->x2;x++){
        bx+=s->xv2;by+=s->yv2;long top=s->top[x],bottom=s->bottom[x];
        if(!(s->flags&8)){top=max(top,s->cliptop[x]);bottom=min(bottom,s->clipbottom[x]);}
        long u=bx+s->xv*top,v=by+s->yv*top;unsigned char *dst=s->destination+top*s->stride+x;
        for(long y=top;y<bottom;y++,dst+=s->stride,u+=s->xv,v+=s->yv){
            long tx=u>>14,ty=v>>14;if(tx<0||tx>=w||ty<0||ty>=h)continue;
            unsigned char value=s->texture[tx*h+ty];if(!(s->flags&64)&&value==255)continue;value=s->lookup[value];
            if(s->flags&1)value=s->translucency[(s->flags&32)?(value<<8)|*dst:(*dst<<8)|value];
            *dst=value;
        }
    }
    return 1;
}
template<int FILTER> static int td_modern_wall_dispatch(const TDWallColumn *s)
{
    switch(s->shift&31){
#define TD_WALL_CASE(bits) case bits:return td_modern_wall<bits,FILTER>(s)
        TD_WALL_CASE(20);TD_WALL_CASE(21);TD_WALL_CASE(22);TD_WALL_CASE(23);
        TD_WALL_CASE(24);TD_WALL_CASE(25);TD_WALL_CASE(26);TD_WALL_CASE(27);TD_WALL_CASE(28);
#undef TD_WALL_CASE
        default:return td_modern_wall<-1,FILTER>(s);
    }
}
static int td_modern_draw_wall(const TDWallColumn *s)
{
    if(!s->filtered)return td_modern_wall_dispatch<0>(s);
    if(s->filtered==1)return td_modern_wall_dispatch<1>(s);
    return td_modern_wall_dispatch<2>(s);
}

/* Draw each opaque column in its original lighting order into local storage,
   then write adjacent pixels together. Staging holds only resolved indices. */
static int td_modern_draw_walls(const TDWallColumn *columns,int count)
{
    static unsigned char scratch[8][MAXYDIM+64];
    unsigned char *base;int c;long top=0,bottom=MAXYDIM;
    if(count<1||count>8)return 0;
    td_wall_batch_size();wall_batch_calls++;
    if(gpu_light_stage==1){
        for(c=0;c<count;c++)td_modern_draw_wall(&columns[c]);
        wall_gpu_columns+=count;return 1;
    }
    bool staged=wall_batch_mode>=2&&count==8;
    base=columns[0].destination-columns[0].top*columns[0].stride;
    for(c=0;c<count&&staged;c++){
        const TDWallColumn *s=&columns[c];
        staged=s->filtered<2&&s->top>=0&&s->bottom<=MAXYDIM&&s->bottom>s->top&&
            s->stride==columns[0].stride&&s->stride>0&&s->destination-s->top*s->stride==base+c;
        top=max(top,s->top);bottom=min(bottom,s->bottom);
    }
    if(!staged||bottom-top<128){
        for(c=0;c<count;c++)td_modern_draw_wall(&columns[c]);
        wall_scalar_columns+=count;return 1;
    }
    for(c=0;c<8;c++){
        TDWallColumn s=columns[c];s.destination=&scratch[c][s.top];s.stride=1;
        td_modern_draw_wall(&s);
    }
    /* Partial top/bottom edges retain exactly the original clip intervals. */
    for(c=0;c<8;c++){
        const TDWallColumn *s=&columns[c];unsigned char *dst=s->destination;
        for(long y=s->top;y<top;y++,dst+=s->stride)*dst=scratch[c][y];
        dst=s->destination+(bottom-s->top)*s->stride;
        for(long y=bottom;y<s->bottom;y++,dst+=s->stride)*dst=scratch[c][y];
    }
    unsigned char *dst=base+top*columns[0].stride;
    long y=top;
    if(wall_batch_mode>=3)for(;y+8<=bottom;y+=8){
        /* Transpose eight column strips into eight adjacent-pixel rows. */
        __m128i t0=_mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)&scratch[0][y]),_mm_loadl_epi64((const __m128i *)&scratch[1][y]));
        __m128i t1=_mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)&scratch[2][y]),_mm_loadl_epi64((const __m128i *)&scratch[3][y]));
        __m128i t2=_mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)&scratch[4][y]),_mm_loadl_epi64((const __m128i *)&scratch[5][y]));
        __m128i t3=_mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)&scratch[6][y]),_mm_loadl_epi64((const __m128i *)&scratch[7][y]));
        __m128i u0=_mm_unpacklo_epi16(t0,t1),u1=_mm_unpackhi_epi16(t0,t1);
        __m128i u2=_mm_unpacklo_epi16(t2,t3),u3=_mm_unpackhi_epi16(t2,t3);
        __m128i v0=_mm_unpacklo_epi32(u0,u2),v1=_mm_unpackhi_epi32(u0,u2);
        __m128i v2=_mm_unpacklo_epi32(u1,u3),v3=_mm_unpackhi_epi32(u1,u3);
#define TD_STORE_WALL_PAIR(v) _mm_storel_epi64((__m128i *)dst,v);dst+=columns[0].stride;_mm_storeh_pd((double *)dst,_mm_castsi128_pd(v));dst+=columns[0].stride
        TD_STORE_WALL_PAIR(v0);TD_STORE_WALL_PAIR(v1);TD_STORE_WALL_PAIR(v2);TD_STORE_WALL_PAIR(v3);
#undef TD_STORE_WALL_PAIR
    }
    for(;y<bottom;y++,dst+=columns[0].stride){
        unsigned long lo=(unsigned long)scratch[0][y]|((unsigned long)scratch[1][y]<<8)|((unsigned long)scratch[2][y]<<16)|((unsigned long)scratch[3][y]<<24);
        unsigned long hi=(unsigned long)scratch[4][y]|((unsigned long)scratch[5][y]<<8)|((unsigned long)scratch[6][y]<<16)|((unsigned long)scratch[7][y]<<24);
        memcpy(dst,&lo,4);memcpy(dst+4,&hi,4);
    }
    wall_staged_columns+=8;return 1;
}
