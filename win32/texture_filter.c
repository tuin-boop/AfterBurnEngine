/* Local HQ4x ART cache. Original tile dimensions/gameplay stay authoritative. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "duke3d.h"
typedef struct {unsigned short w,h;unsigned long hash,wrap,clamp;} TDArtRecord;
static unsigned char *nearest_tiles[MAXTILES],*tile_data[MAXTILES][2];
static TDArtRecord records[MAXTILES];
static unsigned long file_size,record_count,checked_pointer[MAXTILES];
static unsigned long last_use[MAXTILES][2],use_clock,cache_budget=96UL*1024*1024;
static unsigned char state[MAXTILES];
static unsigned long revision[MAXTILES];
unsigned long td_texture_revision(int tile){return tile>=0&&tile<MAXTILES?revision[tile]:0;}
static HANDLE cache_file;
static int tried,available;
static int test_flags_loaded,test_nearest,test_scope;
int td_texture_filter=0;
unsigned long td_texture_uses,td_texture_misses;
unsigned long td_texture_bytes,td_texture_peak,td_texture_evictions,td_texture_clock_resets;
static unsigned long hash_bytes(const unsigned char *p,unsigned long n){unsigned long h=2166136261UL;while(n--)h=(h^*p++)*16777619UL;return h;}
static void close_cache(void){int i,e;if(cache_file&&cache_file!=INVALID_HANDLE_VALUE)CloseHandle(cache_file);cache_file=NULL;available=0;
    for(i=0;i<MAXTILES;i++)for(e=0;e<2;e++)if(tile_data[i][e]){free(tile_data[i][e]);tile_data[i][e]=NULL;}
    td_texture_bytes=0;
}
static int open_cache(void){
    unsigned long high,bytes,header[3],read;int i;const char *name="hq4x-art.bin";if(tried)return available;tried=1;
    if(td_verifying&&getenv("TUINDUKE_TEST_ART_CACHE"))name=getenv("TUINDUKE_TEST_ART_CACHE");
    cache_file=CreateFile(name,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(cache_file==INVALID_HANDLE_VALUE)goto fail;file_size=GetFileSize(cache_file,&high);if(high||file_size<12)goto fail;
    if(!ReadFile(cache_file,header,12,&read,NULL)||read!=12)goto fail;
    record_count=header[1];if(memcmp(header,"TDH4",4)||record_count<MAXTILES||record_count>16384||file_size<12+record_count*sizeof(TDArtRecord))goto fail;
    /* Duke replaces transparent palette entry 255 with black at startup. */
    if(header[2]!=hash_bytes((unsigned char *)palette,765)){printf("HQ4x palette mismatch: %lu / %lu\n",header[2],hash_bytes((unsigned char *)palette,765));goto fail;}
    if(!ReadFile(cache_file,records,sizeof(records),&read,NULL)||read!=sizeof(records))goto fail;
    for(i=0;i<MAXTILES;i++)if(records[i].w&&records[i].h){bytes=(unsigned long)records[i].w*records[i].h*16;
        if(records[i].wrap<12+record_count*sizeof(TDArtRecord)||records[i].wrap>file_size||bytes>file_size-records[i].wrap||records[i].clamp<12+record_count*sizeof(TDArtRecord)||records[i].clamp>file_size||bytes>file_size-records[i].clamp)goto fail;}
    available=1;atexit(close_cache);puts("HQ4x source artwork cache ready (tiles loaded on demand)");return 1;
fail:close_cache();puts("HQ4x source cache unavailable; using original ART");if(!td_verifying)td_notify("HQ4X ART CACHE UNAVAILABLE");return 0;
}
int td_texture_active(void){return td_texture_filter&&(!tried||available);}
void td_texture_invalidate(int tile){if(tile>=0&&tile<MAXTILES){state[tile]=0;if(!++revision[tile])revision[tile]=1;}}
unsigned char *td_texture_get(int tile,int wrap){
    TDArtRecord *r;unsigned char *p;long x,y,xx,yy,w,h;
    if(!td_texture_filter||tile<0||tile>=MAXTILES||tile==VIEWSCREEN||tile==VIEWSCREEN2||!waloff[tile])return NULL;
    if(!test_flags_loaded){test_flags_loaded=1;if(td_verifying){
        test_nearest=getenv("TUINDUKE_TEST_TEXTURE_NEAREST")!=NULL;
        if(getenv("TUINDUKE_TEST_ART_SCOPE"))test_scope=atoi(getenv("TUINDUKE_TEST_ART_SCOPE"));
        if(getenv("TUINDUKE_TEST_ART_BUDGET_MB"))cache_budget=max(2,min(96,atoi(getenv("TUINDUKE_TEST_ART_BUDGET_MB"))))*1024UL*1024;
        if(getenv("TUINDUKE_TEST_ART_CLOCK_WRAP"))use_clock=0xfffffffeUL;
    }}
    if((test_scope==1&&wrap!=1)||(test_scope==2&&wrap!=2)||(test_scope==3&&wrap!=0))return NULL;
    wrap=wrap==1;
    w=tilesizx[tile];h=tilesizy[tile];if(w<=0||h<=0)return NULL;
    if(test_nearest){
        if(!nearest_tiles[tile]){p=malloc(w*h*16);if(!p)return NULL;for(x=0;x<w;x++)for(y=0;y<h;y++)for(xx=0;xx<4;xx++)for(yy=0;yy<4;yy++)p[(x*4+xx)*(h*4)+y*4+yy]=((unsigned char *)waloff[tile])[x*h+y];nearest_tiles[tile]=p;}
        td_texture_uses++;return nearest_tiles[tile];
    }
    if(!open_cache()){td_texture_misses++;return NULL;}r=&records[tile];if(r->w!=w||r->h!=h){td_texture_misses++;return NULL;}
    if(checked_pointer[tile]!=(unsigned long)waloff[tile])state[tile]=0;
    if(!state[tile]){state[tile]=hash_bytes((unsigned char *)waloff[tile],w*h)==r->hash?1:2;checked_pointer[tile]=waloff[tile];}
    if(state[tile]!=1){td_texture_misses++;return NULL;}
    if(!tile_data[tile][wrap!=0]){
        unsigned long bytes=w*h*16,read,position=wrap?r->wrap:r->clamp;
        if(bytes>cache_budget){td_texture_misses++;return NULL;}
        while(td_texture_bytes+bytes>cache_budget){
            int i,e,old_tile=-1,old_edge=0;unsigned long oldest=0xffffffffUL;
            for(i=0;i<MAXTILES;i++)for(e=0;e<2;e++)if(tile_data[i][e]&&last_use[i][e]<oldest){oldest=last_use[i][e];old_tile=i;old_edge=e;}
            if(old_tile<0)break;
            free(tile_data[old_tile][old_edge]);tile_data[old_tile][old_edge]=NULL;
            td_texture_bytes-=(unsigned long)records[old_tile].w*records[old_tile].h*16;td_texture_evictions++;
        }
        p=malloc(bytes);if(!p)return NULL;
        SetFilePointer(cache_file,position,NULL,FILE_BEGIN);
        if(!ReadFile(cache_file,p,bytes,&read,NULL)||read!=bytes){free(p);return NULL;}
        tile_data[tile][wrap!=0]=p;td_texture_bytes+=bytes;if(td_texture_bytes>td_texture_peak)td_texture_peak=td_texture_bytes;
    }
    if(++use_clock==0){
        int i,e;for(i=0;i<MAXTILES;i++)for(e=0;e<2;e++)last_use[i][e]>>=1;
        use_clock=0x80000000UL;td_texture_clock_resets++;
    }
    last_use[tile][wrap!=0]=use_clock;td_texture_uses++;return tile_data[tile][wrap!=0];
}
