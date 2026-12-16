/* GPU presentation around the original indexed Build renderer.
   New implementation GPL-2.0-or-later. Requires OpenGL 2 shaders and FBOs. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "xbrz_shader.h"
#include "hq4x_shader.h"
#include "lighting_shader.h"
#include "world_shader.h"
#define FRAMEBUFFER 0x8D40
#define COLOR_ATTACHMENT 0x8CE0
#define FRAMEBUFFER_COMPLETE 0x8CD5
#define CLAMP_EDGE 0x812F
#define TEXTURE0 0x84C0
#define FRAGMENT_SHADER 0x8B30
#define VERTEX_SHADER 0x8B31
#define COMPILE_STATUS 0x8B81
#define LINK_STATUS 0x8B82
#define BGRA 0x80E1
#define FN(ret,name,args) static ret (APIENTRY *p##name) args
static int td_gpu_clear_errors(void)
{
    int i;GLenum error=GL_NO_ERROR;static int warned;
    /* A persistent driver/context error must not trap the main thread in an
       unbounded drain loop. Existing callers can replay the original CPU path. */
    for(i=0;i<32;i++){
        error=td_verifying&&getenv("TUINDUKE_TEST_GPU_STICKY_ERROR")?GL_INVALID_OPERATION:glGetError();
        if(error==GL_NO_ERROR)return 1;
    }
    if(!warned){fprintf(stdout,"GPU errors did not clear (0x%x); bounded CPU fallback\n",error);warned=1;}
    return 0;
}
FN(GLuint,CreateShader,(GLenum));
FN(void,ShaderSource,(GLuint,GLsizei,const char **,const GLint *));
FN(void,CompileShader,(GLuint));
FN(void,GetShaderiv,(GLuint,GLenum,GLint *));
FN(void,GetShaderInfoLog,(GLuint,GLsizei,GLsizei *,char *));
FN(void,DeleteShader,(GLuint));
FN(GLuint,CreateProgram,(void));
FN(void,AttachShader,(GLuint,GLuint));
FN(void,LinkProgram,(GLuint));
FN(void,GetProgramiv,(GLuint,GLenum,GLint *));
FN(void,GetProgramInfoLog,(GLuint,GLsizei,GLsizei *,char *));
FN(void,DeleteProgram,(GLuint));
FN(void,UseProgram,(GLuint));
FN(GLint,GetUniformLocation,(GLuint,const char *));
FN(void,Uniform1i,(GLint,GLint));
FN(void,Uniform1f,(GLint,GLfloat));
FN(void,Uniform2f,(GLint,GLfloat,GLfloat));
FN(void,ActiveTexture,(GLenum));
FN(void,GenFramebuffers,(GLsizei,GLuint *));
FN(void,DeleteFramebuffers,(GLsizei,const GLuint *));
FN(void,BindFramebuffer,(GLenum,GLuint));
FN(void,FramebufferTexture2D,(GLenum,GLenum,GLenum,GLuint,GLint));
FN(GLenum,CheckFramebufferStatus,(GLenum));
FN(void,GenBuffers,(GLsizei,GLuint *));
FN(void,DeleteBuffers,(GLsizei,const GLuint *));
FN(void,BindBuffer,(GLenum,GLuint));
FN(void,BufferData,(GLenum,long,const void *,GLenum));
FN(void,BufferStorage,(GLenum,long,const void *,unsigned long));
FN(void,BufferSubData,(GLenum,long,long,const void *));
FN(void,BindBufferBase,(GLenum,GLuint,GLuint));
FN(void,GetBufferSubData,(GLenum,long,long,void *));
FN(void *,MapBufferRange,(GLenum,long,long,unsigned long));
FN(GLboolean,UnmapBuffer,(GLenum));
FN(void *,FenceSync,(GLenum,unsigned long));
FN(GLenum,ClientWaitSync,(void *,unsigned long,unsigned long long));
FN(void,DeleteSync,(void *));
FN(void,DispatchCompute,(GLuint,GLuint,GLuint));
FN(void,DispatchComputeIndirect,(long));
FN(void,GenQueries,(GLsizei,GLuint *));
FN(void,DeleteQueries,(GLsizei,const GLuint *));
FN(void,QueryCounter,(GLuint,GLenum));
FN(void,GetQueryObjectui64v,(GLuint,GLenum,unsigned long long *));
FN(void,GetQueryObjectiv,(GLuint,GLenum,GLint *));
FN(void,MemoryBarrier,(unsigned long));
static GLuint light_program,light_buffers[8];
static long light_capacity[8];
static unsigned long light_cache_tick;
static int light_cache_side,light_cache_old=-1;
static int light_tried;
static unsigned long light_geometry;
static double light_upload_ms,light_compute_ms;static unsigned long light_calls;
static BOOL (WINAPI *swap_interval)(int);
static int current_interval=-1;
static HDC device;
static HGLRC context;
static HWND window;
static GLuint textures[8],fbos[5],programs[7];
static int active,failed,width,height;
static int filter_width,filter_height,filter_scale,filtered,filter_failed;
static int failed_filter_width,failed_filter_height,failed_filter_scale;
static int failed_filter_mode;
static unsigned long *readback;
static unsigned char old_palette[1024];
static int palette_valid,hq_lut_ready;
static int lamp_halo=1;
int td_gpu_enabled=1;

static const char *vertex=
 "#version 120\nvarying vec2 uv;void main(){gl_Position=gl_Vertex;uv=gl_MultiTexCoord0.xy;}";
static const char *decode=
 "uniform sampler2D indexed,palette;varying vec2 uv;"
 "vec3 colorAt(vec2 p){float i=floor(texture2D(indexed,p).r*255.0+0.5);return texture2D(palette,vec2((i+0.5)/256.0,0.5)).rgb;}";
static const char *extract=
 "uniform vec2 pixel;uniform float worldLimit,lampHalo;void main(){vec3 sum=vec3(0.0);"
 "for(int y=0;y<4;y++)for(int x=0;x<4;x++){vec2 p=uv+(vec2(x,y)-1.5)*pixel;"
 "vec3 c=colorAt(p);float hi=max(c.r,max(c.g,c.b)),lo=min(c.r,min(c.g,c.b));"
 "float threshold=mix(0.77,0.44,step(0.25,hi-lo));float knee=smoothstep(threshold,1.0,hi);"
 "float core=1.0+lampHalo*0.20*(1.0-step(0.25,hi-lo))*smoothstep(0.90,1.0,hi);"
 "if(p.y<=worldLimit)sum+=c*knee*core;}gl_FragColor=vec4(sum/16.0,1.0);}";
static const char *blur=
 "uniform sampler2D image;uniform vec2 direction;uniform float lampHalo;varying vec2 uv;"
 "void main(){vec3 c=vec3(0.0);float w=0.0;for(int i=-4;i<=4;i++){float d=float(i*i);float k=mix(exp(-d/8.0),0.70*exp(-d/3.0)+0.30*exp(-d/10.0),lampHalo);"
 "c+=texture2D(image,uv+float(i)*direction).rgb*k;w+=k;}gl_FragColor=vec4(c/w,1.0);}";
static const char *composite=
 "uniform sampler2D glow;uniform float strength,worldLimit;void main(){vec3 c=colorAt(uv);"
 "vec3 g=texture2D(glow,uv).rgb*strength;if(uv.y>worldLimit)g=vec3(0.0);"
 "gl_FragColor=vec4(1.0-(1.0-c)*exp(-g),1.0);}";
static const char *copy=
 "uniform sampler2D image;varying vec2 uv;void main(){gl_FragColor=texture2D(image,uv);}";
static const char *resolve=
 "uniform sampler2D image;uniform vec2 pixel;uniform int factor;varying vec2 uv;"
 "void main(){vec3 sum=vec3(0.0);for(int y=0;y<4;y++)for(int x=0;x<4;x++){"
 "if(x<factor&&y<factor)sum+=texture2D(image,uv+(vec2(x,y)-float(factor-1)*0.5)*pixel).rgb;}"
 "gl_FragColor=vec4(sum/float(factor*factor),1.0);}";

static void *entry(char *name,int ext)
{
    PROC p=wglGetProcAddress(name);char other[80];
    if((unsigned long)p<=3||(unsigned long)p==0xffffffffUL)p=NULL;
    if(!p&&ext){sprintf(other,"%sEXT",name);p=wglGetProcAddress(other);}
    return (void *)p;
}
int td_gpu_light_available(void)
{
    GLuint shader;GLint good;char log[4096];
    if(!active)return 0;if(light_tried)return light_program!=0;light_tried=1;
    if(td_verifying&&getenv("TUINDUKE_TEST_GPU_LIGHT_FAIL")){puts("GPU lighting: verification capability fallback");return 0;}
#define LIGHT_LOAD(name) p##name=entry("gl" #name,0);if(!p##name)return 0
    LIGHT_LOAD(GenBuffers);LIGHT_LOAD(DeleteBuffers);LIGHT_LOAD(BindBuffer);LIGHT_LOAD(BufferData);LIGHT_LOAD(BufferSubData);
    LIGHT_LOAD(BindBufferBase);LIGHT_LOAD(GetBufferSubData);LIGHT_LOAD(DispatchCompute);LIGHT_LOAD(MemoryBarrier);
#undef LIGHT_LOAD
    shader=pCreateShader(0x91B9);pShaderSource(shader,1,&td_lighting_compute,NULL);pCompileShader(shader);pGetShaderiv(shader,COMPILE_STATUS,&good);
    if(!good){pGetShaderInfoLog(shader,sizeof(log),NULL,log);fprintf(stdout,"GPU lighting compile: %s\n",log);pDeleteShader(shader);return 0;}
    light_program=pCreateProgram();pAttachShader(light_program,shader);pLinkProgram(light_program);pDeleteShader(shader);pGetProgramiv(light_program,LINK_STATUS,&good);
    if(!good){pGetProgramInfoLog(light_program,sizeof(log),NULL,log);fprintf(stdout,"GPU lighting link: %s\n",log);pDeleteProgram(light_program);light_program=0;return 0;}
    pGenBuffers(8,light_buffers);fprintf(stdout,"GPU lighting: FP64 exact-sample compute available\n");return 1;
}
int td_gpu_light_dispatch(const void *requests,int count,const void *sources,int ns,const void *sectors,int nsec,const void *walls,int nw,const void *candidates,int nc,void *results,int intensity,int old,unsigned long geometry)
{
    int i;const void *data[6];long sizes[6];GLenum error;LARGE_INTEGER begin,uploaded,end,frequency;
    if(!count)return 1;if(!td_gpu_light_available())return 0;
    if(td_verifying&&getenv("TUINDUKE_TEST_GPU_DISPATCH_FAIL")){puts("GPU lighting: verification dispatch fallback");return 0;}
    if(!td_gpu_clear_errors())return 0;
    QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&begin);
    data[0]=requests;sizes[0]=count*64L;data[1]=sources;sizes[1]=ns*128L;
    data[2]=sectors;sizes[2]=nsec*64L;data[3]=walls;sizes[3]=nw*32L;
    data[4]=candidates;sizes[4]=nc*4L;data[5]=NULL;sizes[5]=count*32L;
    for(i=0;i<6;i++){
        pBindBuffer(0x90D2,light_buffers[i]);
        if(light_capacity[i]<sizes[i]){
            long capacity=256;while(capacity<sizes[i])capacity*=2;
            pBufferData(0x90D2,capacity,NULL,0x88E8);light_capacity[i]=capacity;
            if(data[i])pBufferSubData(0x90D2,0,sizes[i],data[i]);
        }else if(data[i]&&(i!=3||geometry!=light_geometry))pBufferSubData(0x90D2,0,sizes[i],data[i]);
        pBindBufferBase(0x90D2,i,light_buffers[i]);
    }
    light_geometry=geometry;pUseProgram(light_program);
    pUniform1i(pGetUniformLocation(light_program,"requestCount"),count);pUniform1i(pGetUniformLocation(light_program,"intensity"),intensity);pUniform1i(pGetUniformLocation(light_program,"oldBleed"),old);
    {
        int side;int clear=light_cache_old!=old;light_cache_old=old;
        for(side=0;side<2;side++){
            pBindBuffer(0x90D2,light_buffers[6+side]);
            if(!light_capacity[6+side]){pBufferData(0x90D2,262144L*32,NULL,0x88E8);light_capacity[6+side]=262144L*32;clear=1;}
        }
        if(clear){pUniform1i(pGetUniformLocation(light_program,"cacheClear"),1);for(side=0;side<2;side++){pBindBufferBase(0x90D2,7,light_buffers[6+side]);pDispatchCompute(4096,1,1);pMemoryBarrier(0x2200);}pUniform1i(pGetUniformLocation(light_program,"cacheClear"),0);}
        pBindBufferBase(0x90D2,6,light_buffers[6+light_cache_side]);pBindBufferBase(0x90D2,7,light_buffers[7-light_cache_side]);if(((const double *)requests)[3]!=0.0)light_cache_side=1-light_cache_side;
        pUniform1i(pGetUniformLocation(light_program,"cacheTick"),++light_cache_tick);
        pUniform1i(pGetUniformLocation(light_program,"nodeCache"),!(td_verifying&&getenv("TUINDUKE_TEST_GPU_NODE_CACHE")&&atoi(getenv("TUINDUKE_TEST_GPU_NODE_CACHE"))==0));
    }
    QueryPerformanceCounter(&uploaded);pDispatchCompute((count+63)/64,1,1);pMemoryBarrier(0x2200);
    pBindBuffer(0x90D2,light_buffers[5]);pGetBufferSubData(0x90D2,0,count*32L,results);pBindBuffer(0x90D2,0);pUseProgram(0);
    QueryPerformanceCounter(&end);light_calls++;light_upload_ms+=(double)(uploaded.QuadPart-begin.QuadPart)*1000.0/frequency.QuadPart;light_compute_ms+=(double)(end.QuadPart-uploaded.QuadPart)*1000.0/frequency.QuadPart;
    if(td_verifying&&light_calls%45==0)fprintf(stdout,"GPU driver phases: upload=%.4f compute_read=%.4f ms/batch\n",light_upload_ms/light_calls,light_compute_ms/light_calls);
    error=glGetError();if(error){fprintf(stdout,"GPU lighting error 0x%x; exact CPU fallback\n",error);return 0;}return 1;
}
static GLuint world_program,world_programs[20],world_buffers[9];
static long world_capacity[9],world_uploaded,world_generation,world_bake_revision=-1;
static void *world_output_map;static int world_output_requested,world_direct_upload;
static GLuint world_queries[13];static int world_query_ready;
static GLuint perf_queries[2];static int perf_query_ready,perf_query_pending;
static unsigned long perf_query_frame;
/* No query result is requested until the driver reports it ready. The world
   renderer already reads its indexed output; these queries add no GPU wait. */
static int world_perf_begin(void)
{
    GLint available=0;unsigned long long start,end;
    if(!td_perf_enabled()||!td_perf_frame_id())return 0;
    if(!perf_query_ready){
        pGenQueries=entry("glGenQueries",0);pDeleteQueries=entry("glDeleteQueries",0);pQueryCounter=entry("glQueryCounter",0);
        pGetQueryObjectui64v=entry("glGetQueryObjectui64v",0);pGetQueryObjectiv=entry("glGetQueryObjectiv",0);
        if(!pGenQueries||!pDeleteQueries||!pQueryCounter||!pGetQueryObjectui64v||!pGetQueryObjectiv)return 0;
        pGenQueries(2,perf_queries);perf_query_ready=1;
    }
    if(perf_query_pending){
        pGetQueryObjectiv(perf_queries[1],0x8867,&available);if(!available)return 0;
        pGetQueryObjectui64v(perf_queries[0],0x8866,&start);pGetQueryObjectui64v(perf_queries[1],0x8866,&end);
        if(end>=start)td_perf_gpu_resolve(perf_query_frame,(double)(end-start)/1000000.0);perf_query_pending=0;
    }
    perf_query_frame=td_perf_frame_id();pQueryCounter(perf_queries[0],0x8e28);return 1;
}
static void world_perf_collect(int timed,double wait)
{
    GLint available=0;unsigned long long start,end;double ms=-1;
    if(timed){
        perf_query_pending=1;pGetQueryObjectiv(perf_queries[1],0x8867,&available);
        if(available){pGetQueryObjectui64v(perf_queries[0],0x8866,&start);pGetQueryObjectui64v(perf_queries[1],0x8866,&end);perf_query_pending=0;if(end>=start)ms=(double)(end-start)/1000000.0;}
    }
    td_perf_gpu_sample(ms,wait);
}
static double world_gpu_phase[12];static unsigned long world_gpu_records;
static void world_gpu_stamp(int index,int enabled){if(enabled)pQueryCounter(world_queries[index],0x8e28);}

static int world_tried,world_ready,world_phase;static GLint world_max_bake_block;static unsigned long world_return_audits;
static int world_trace_pixel=-1;
static GLint world_locations[20][16],world_values[20][16];
static const char *world_uniform_names[16]={"tracePixel","fieldMode","lightCount","commandCount","pixelCount","lookupCount","colored","bleed","oldBleed","referenceLighting","dispatchWidth","worldCacheTick","worldCacheSide","worldCacheInit","worldCacheEnabled","tailLight"};
static unsigned char *world_readback;
static long world_readback_size;
static void *world_node_readback;
static long world_node_readback_size;
static int world_cache_side,world_cache_initialized,world_cache_old=-1,world_cache_enabled=1;static unsigned long world_cache_tick;
int td_gpu_world_available(void)
{
    GLuint shader;GLint good;char log[4096],prefix[96];int phase;
    if(world_tried)return world_ready;
    if(!td_gpu_light_available())return 0;world_tried=1;
    if(td_verifying&&getenv("TUINDUKE_WORLD_AUDIT_PIXEL"))world_trace_pixel=atoi(getenv("TUINDUKE_WORLD_AUDIT_PIXEL"));
    {GLint bindings,blocks;glGetIntegerv(0x90DD,&bindings);glGetIntegerv(0x90DB,&blocks);glGetIntegerv(0x90DE,&world_max_bake_block);if(bindings<9||blocks<9){puts("GPU world: level bake requires nine SSBO bindings; original CPU renderer retained");return 0;}}
    if(td_verifying&&getenv("TUINDUKE_TEST_GPU_WORLD_FAIL"))return 0;
    pBufferStorage=entry("glBufferStorage",0);
    pDispatchComputeIndirect=entry("glDispatchComputeIndirect",0);if(!pDispatchComputeIndirect)return 0;
    world_direct_upload=!(td_verifying&&getenv("TUINDUKE_TEST_NO_DIRECT_UPLOAD"));
    if(pBufferStorage&&!(td_verifying&&getenv("TUINDUKE_TEST_NO_MAPPED_OUTPUT"))){
        pMapBufferRange=entry("glMapBufferRange",0);pUnmapBuffer=entry("glUnmapBuffer",0);pFenceSync=entry("glFenceSync",0);pClientWaitSync=entry("glClientWaitSync",0);pDeleteSync=entry("glDeleteSync",0);
        world_output_requested=pMapBufferRange&&pUnmapBuffer&&pFenceSync&&pClientWaitSync&&pDeleteSync;
    }
    world_cache_enabled=!(td_verifying&&getenv("TUINDUKE_TEST_GPU_NODE_CACHE")&&atoi(getenv("TUINDUKE_TEST_GPU_NODE_CACHE"))==0);
    for(phase=0;phase<20;phase++){
        const char *parts[2];shader=pCreateShader(0x91B9);
        sprintf(prefix,"#version 430\n#define WORLD_PHASE %d\n%s%s",phase,td_verifying&&getenv("TUINDUKE_WORLD_AUDIT_PIXEL")?"#define WORLD_AUDIT\n":"",td_verifying&&getenv("TUINDUKE_WORLD_BAKE_STATS")?"#define WORLD_BAKE_STATS\n":"");
        parts[0]=prefix;parts[1]=strchr(td_world_compute,'\n')+1;pShaderSource(shader,2,parts,NULL);pCompileShader(shader);pGetShaderiv(shader,COMPILE_STATUS,&good);
        if(!good){pGetShaderInfoLog(shader,sizeof(log),NULL,log);printf("GPU world phase %d compile: %s\n",phase,log);pDeleteShader(shader);return 0;}
        world_programs[phase]=pCreateProgram();pAttachShader(world_programs[phase],shader);pLinkProgram(world_programs[phase]);pDeleteShader(shader);pGetProgramiv(world_programs[phase],LINK_STATUS,&good);
        if(!good){pGetProgramInfoLog(world_programs[phase],sizeof(log),NULL,log);printf("GPU world phase %d link: %s\n",phase,log);pDeleteProgram(world_programs[phase]);world_programs[phase]=0;return 0;}
    {int k;for(k=0;k<16;k++){world_locations[phase][k]=pGetUniformLocation(world_programs[phase],world_uniform_names[k]);world_values[phase][k]=(-2147483647-1);}}
    }
    if(td_verifying&&getenv("TUINDUKE_WORLD_GPU_TIMERS")){
        pGenQueries=entry("glGenQueries",0);pDeleteQueries=entry("glDeleteQueries",0);pQueryCounter=entry("glQueryCounter",0);pGetQueryObjectui64v=entry("glGetQueryObjectui64v",0);
        if(pGenQueries&&pDeleteQueries&&pQueryCounter&&pGetQueryObjectui64v){pGenQueries(13,world_queries);world_query_ready=1;}
    }
    world_ready=1;world_program=world_programs[9];pGenBuffers(9,world_buffers);puts("GPU world: indexed fixed-point drawing and colored palette shading ready");return 1;
}
static void world_select(int phase){world_phase=phase;world_program=world_programs[phase];pUseProgram(world_program);}
static void world_uniform(int index,int value){if(world_locations[world_phase][index]>=0&&world_values[world_phase][index]!=value){pUniform1i(world_locations[world_phase][index],value);world_values[world_phase][index]=value;}}
static void world_dispatch(long groups)
{
    long x=min(groups,65535L),y=(groups+x-1)/x;
    world_uniform(10,x);pDispatchCompute(x,y,1);pMemoryBarrier(0xffffffffUL);
}
/* Arguments live after ownership/color metadata, in separate slots so later
   producers cannot overwrite a dispatch still queued on the GPU. */
static void world_indirect(const TDWorldBatch *b,int phase,int slot)
{
    world_select(phase);pBindBuffer(0x90EE,world_buffers[3]);
    pDispatchComputeIndirect((b->pitch*b->height+b->light_count*12L+slot*3L)*4L);
    pMemoryBarrier(0xffffffffUL);pBindBuffer(0x90EE,0);
}
static unsigned long world_end_views,world_end_nodes,world_end_exact,world_end_baked,world_node_collisions;
static double world_clock(void){LARGE_INTEGER t,f;QueryPerformanceCounter(&t);QueryPerformanceFrequency(&f);return (double)t.QuadPart*1000.0/f.QuadPart;}
static double world_phase_ms[5],world_read_detail[4],world_upload_parts[11];static unsigned long world_upload_records;static unsigned long world_driver_calls;
int td_gpu_world_draw(const TDWorldBatch *b)
{
    const void *data[8];long size[8],pixels=b->pitch*b->height,i,capacity,read_bytes=((pixels+3)&~3L)+312;GLenum error;
    double clock=world_clock(),stamp,final_start,part_start,upload_parts[11]={0};int timed,perf_timed=0;const unsigned char *read_data;
    if(!td_gpu_world_available())return 0;
    timed=world_query_ready&&b->field_mode>=2&&b->light_count>0&&!b->audit;
    if(td_verifying&&getenv("TUINDUKE_TEST_GPU_WORLD_DISPATCH_FAIL"))return 0;
    if(b->field_mode&&b->tail_light>=b->light_count)return 0;
    if(world_readback_size<read_bytes){free(world_readback);world_readback=malloc(read_bytes);world_readback_size=world_readback?read_bytes:0;if(!world_readback)return 0;}
    read_data=world_readback;
    if(!td_gpu_clear_errors())return 0;
    data[0]=b->commands;size[0]=b->command_count*192L;
    data[1]=b->textures;size[1]=b->texture_bytes;
    data[2]=NULL;size[2]=128+b->light_count*(b->field_mode?72L:24L);
    data[3]=NULL;size[3]=pixels*4+b->light_count*48L+48;
    data[4]=b->palettes;size[4]=b->palette_bytes;
    data[5]=b->frame;size[5]=pixels;
    data[6]=b->raw;size[6]=b->raw_bytes;
    data[7]=NULL;size[7]=(6815760L+2097152L*2+262144L*20*2)*4L;
    for(i=0;i<8;i++){
        int allocated=0;part_start=world_clock();pBindBuffer(0x90D2,world_buffers[i]);
        if(world_capacity[i]<max(16L,size[i]+(i==5?315:0))){
            capacity=16;while(capacity<size[i]+(i==5?315:0))capacity*=2;
            if(pBufferStorage){
                if(i==5&&world_output_map){pUnmapBuffer(0x90D2);world_output_map=NULL;}
                pDeleteBuffers(1,&world_buffers[i]);pGenBuffers(1,&world_buffers[i]);pBindBuffer(0x90D2,world_buffers[i]);pBufferStorage(0x90D2,capacity,NULL,i==5&&world_output_requested?0x03c3:0x0100);
                if(i==5&&world_output_requested){world_output_map=pMapBufferRange(0x90D2,0,capacity,0x00c3);if(!world_output_map){puts("Persistent GPU output map unavailable; packed readback retained");world_output_requested=0;}else puts("Persistent GPU indexed output active");}
            }else pBufferData(0x90D2,capacity,NULL,0x88E4);
            world_capacity[i]=capacity;allocated=1;
        }
        if(data[i]&&size[i]){
            if(i==5&&world_output_map&&world_direct_upload)memcpy(world_output_map,data[i],size[i]);
            else if(i==1){
                long start=allocated||world_generation!=b->texture_generation?0:world_uploaded;
                if(size[i]>start)pBufferSubData(0x90D2,start,size[i]-start,(unsigned char *)data[i]+start);
                if(b->scene_bytes&&start)pBufferSubData(0x90D2,0,b->scene_bytes,data[i]);
            }else pBufferSubData(0x90D2,0,size[i],data[i]);
        }
        if(i==7&&allocated)world_cache_initialized=0;
        pBindBufferBase(0x90D2,i,world_buffers[i]);upload_parts[i]=world_clock()-part_start;
    }
    part_start=world_clock();
    /* Immutable level bake uploads once, independently of per-view scene data. */
    {
        unsigned long empty[4]={0,0,0,0};const void *baked=b->baked;long bytes=baked?b->bake_bytes:16;int allocated=0,refresh=world_bake_revision!=b->bake_generation||!world_capacity[8];
        if(bytes>world_max_bake_block){baked=NULL;bytes=16;}
        pBindBuffer(0x90D2,world_buffers[8]);
        if(refresh&&world_capacity[8]<bytes){
            if(pBufferStorage){pDeleteBuffers(1,&world_buffers[8]);pGenBuffers(1,&world_buffers[8]);pBindBuffer(0x90D2,world_buffers[8]);pBufferStorage(0x90D2,bytes,NULL,0x0100);}else pBufferData(0x90D2,bytes,NULL,0x88E4);
            world_capacity[8]=bytes;allocated=1;
        }
        if(refresh){pBufferSubData(0x90D2,0,bytes,baked?baked:empty);world_bake_revision=b->bake_generation;}
        pBindBufferBase(0x90D2,8,world_buffers[8]);
    }
    upload_parts[8]=world_clock()-part_start;part_start=world_clock();
    pBindBuffer(0x90D2,world_buffers[2]);pBufferSubData(0x90D2,0,128,b->camera);
    if(!b->field_mode&&b->light_count)pBufferSubData(0x90D2,128,b->light_count*24L,b->lights);
    world_uploaded=b->texture_bytes;world_generation=b->texture_generation;
    if(b->field_mode>=2)world_cache_tick++;
    upload_parts[9]=world_clock()-part_start;part_start=world_clock();
    for(i=0;i<20;i++){if(!world_programs[i])continue;world_select(i);
#define WORLD_UNIFORM(index,value) world_uniform(index,value)
    WORLD_UNIFORM(0,world_trace_pixel);
    WORLD_UNIFORM(11,world_cache_tick);WORLD_UNIFORM(12,world_cache_side);WORLD_UNIFORM(13,!world_cache_initialized||world_cache_old!=b->old_bleed);WORLD_UNIFORM(14,world_cache_enabled);
    WORLD_UNIFORM(1,b->field_mode);WORLD_UNIFORM(2,b->light_count);
    WORLD_UNIFORM(3,b->command_count);WORLD_UNIFORM(4,pixels);WORLD_UNIFORM(5,b->lookup_count);
    WORLD_UNIFORM(15,b->tail_light);WORLD_UNIFORM(6,b->color_lighting);WORLD_UNIFORM(7,b->color_bleed);WORLD_UNIFORM(8,b->old_bleed);WORLD_UNIFORM(9,b->reference);
    }
    upload_parts[10]=world_clock()-part_start;
    if(world_driver_calls>10){world_upload_records++;for(i=0;i<11;i++)world_upload_parts[i]+=upload_parts[i];}
    stamp=world_clock();world_phase_ms[0]+=stamp-clock;clock=stamp;
    if(world_output_map&&world_direct_upload)pMemoryBarrier(0x4000);
    perf_timed=world_perf_begin();
    world_gpu_stamp(0,timed);
    world_select(0);world_dispatch((max(pixels,b->field_mode?262144:0)+63)/64);
    world_select(1);world_dispatch(b->command_count);world_gpu_stamp(1,timed);
    if(b->field_mode>=2&&b->light_count){
        world_select(2);world_dispatch((b->light_count+63)/64);
        world_select(3);world_dispatch((b->light_count+63)/64);
        world_gpu_stamp(2,timed);world_select(16);world_dispatch(1);
        world_indirect(b,4,0);world_gpu_stamp(3,timed);
        stamp=world_clock();world_phase_ms[1]+=stamp-clock;clock=stamp;
        world_indirect(b,14,1);world_gpu_stamp(4,timed);
        if(b->audit){
            unsigned long header[14];long bytes;
            pBindBuffer(0x90D2,world_buffers[7]);pGetBufferSubData(0x90D2,0,56,header);bytes=min(header[0],131072UL)*64L;
            if(!header[1]&&!header[3]&&bytes){
                if(world_node_readback_size<bytes){free(world_node_readback);world_node_readback=malloc(bytes);world_node_readback_size=world_node_readback?bytes:0;if(!world_node_readback){pUseProgram(0);return 0;}}
                pGetBufferSubData(0x90D2,524304L*4,bytes,world_node_readback);td_world_validate(world_node_readback,bytes/64);
            }
        }
        stamp=world_clock();world_phase_ms[2]+=stamp-clock;clock=stamp;
        world_select(5);world_dispatch((b->light_count+63)/64);world_gpu_stamp(5,timed);
        world_select(17);world_dispatch(1);world_indirect(b,15,2);world_gpu_stamp(6,timed);
        world_select(8);world_dispatch((b->light_count+63)/64);world_gpu_stamp(7,timed);
    }else
    if(b->field_mode&&b->light_count){
        unsigned long header[2];long bytes;
        world_select(2);world_dispatch((b->light_count+63)/64);
        world_select(3);world_dispatch((b->light_count+63)/64);
        pBindBuffer(0x90D2,world_buffers[7]);pGetBufferSubData(0x90D2,0,8,header);
        if(header[1]||header[0]>131072){printf("GPU world node table exhausted; exact CPU replay\n");pUseProgram(0);return 0;}
        stamp=world_clock();world_phase_ms[1]+=stamp-clock;clock=stamp;
        bytes=header[0]*64L;
        if(world_node_readback_size<bytes){free(world_node_readback);world_node_readback=malloc(bytes);world_node_readback_size=world_node_readback?bytes:0;if(!world_node_readback){pUseProgram(0);return 0;}}
        if(bytes){
            world_select(4);world_dispatch((header[0]+63)/64);
            pBindBuffer(0x90D2,world_buffers[7]);pGetBufferSubData(0x90D2,524304L*4,bytes,world_node_readback);
            td_world_nodes(world_node_readback,header[0]);
            for(i=0;i<8;i++)pBindBufferBase(0x90D2,i,world_buffers[i]);pUseProgram(world_program);
            pBindBuffer(0x90D2,world_buffers[7]);pBufferSubData(0x90D2,524304L*4,bytes,world_node_readback);
        }
        stamp=world_clock();world_phase_ms[2]+=stamp-clock;clock=stamp;
        world_select(5);world_dispatch((b->light_count+63)/64);
        pBindBuffer(0x90D2,world_buffers[7]);pGetBufferSubData(0x90D2,8,8,header);
        if(header[1]||header[0]>131072){printf("GPU world exact request overflow/collision; CPU replay\n");pUseProgram(0);return 0;}
        bytes=header[0]*80L;
        if(bytes){
            if(world_node_readback_size<bytes){free(world_node_readback);world_node_readback=malloc(bytes);world_node_readback_size=world_node_readback?bytes:0;if(!world_node_readback){pUseProgram(0);return 0;}}
            pGetBufferSubData(0x90D2,4194320L*4,bytes,world_node_readback);td_world_exact(world_node_readback,header[0]);
            for(i=0;i<8;i++)pBindBufferBase(0x90D2,i,world_buffers[i]);pUseProgram(world_program);
            pBindBuffer(0x90D2,world_buffers[7]);pBufferSubData(0x90D2,4194320L*4,bytes,world_node_readback);
            world_select(10);world_dispatch((header[0]+63)/64);
        }
        world_select(8);world_dispatch((b->light_count+63)/64);
    }
    stamp=world_clock();world_phase_ms[3]+=stamp-clock;clock=stamp;final_start=stamp;
    world_select(11);world_dispatch(1024);
    world_select(6);world_dispatch(b->command_count);world_gpu_stamp(8,timed);
    world_select(18);world_dispatch(1);world_indirect(b,12,3);world_gpu_stamp(9,timed);
    world_select(13);world_dispatch(b->command_count);world_gpu_stamp(10,timed);
    world_select(7);world_dispatch((b->command_count+63)/64);world_gpu_stamp(11,timed);
    world_select(9);world_dispatch(((pixels+3)/4+63)/64);world_gpu_stamp(12,timed);
    world_select(19);world_dispatch(1);
    if(perf_timed)pQueryCounter(perf_queries[1],0x8e28);
#undef WORLD_UNIFORM
    stamp=world_clock();world_read_detail[0]+=stamp-clock;clock=stamp;
    if(world_output_map){
        void *fence;GLenum result;int waits=0;pMemoryBarrier(0x4000);fence=pFenceSync(0x9117,0);
        if(!fence)return 0;result=pClientWaitSync(fence,1,1000000ULL);
        while(result==0x911b&&waits++<1000)result=pClientWaitSync(fence,0,1000000ULL);
        pDeleteSync(fence);if(result!=0x911a&&result!=0x911c){puts("GPU mapped output fence failed; original CPU replay");return 0;}
        read_data=(const unsigned char *)world_output_map;pBindBuffer(0x90D2,0);pUseProgram(0);
    }else{
        pBindBuffer(0x90D2,world_buffers[5]);pGetBufferSubData(0x90D2,0,read_bytes,world_readback);pBindBuffer(0x90D2,0);pUseProgram(0);
    }
    stamp=world_clock();world_read_detail[1]+=stamp-clock;if(td_perf_enabled())world_perf_collect(perf_timed,stamp-clock);clock=stamp;
    if(td_verifying&&getenv("TUINDUKE_WORLD_AUDIT_PIXEL")){
        unsigned long trace[64];memcpy(trace,read_data+((pixels+3)&~3L),256);
        printf("World pixel trace:");for(i=0;i<64;i++)printf(" %lu",trace[i]);printf("\n");
    }
    if(b->field_mode>=2){unsigned long guard[8];memcpy(guard,read_data+((pixels+3)&~3L)+256,32);world_end_views++;world_end_nodes+=guard[5];world_end_exact+=guard[2];world_end_baked+=guard[6];world_node_collisions+=guard[7];if(guard[1]||guard[3]){printf("GPU world scene requires original CPU replay (flags %lu/%lu)\n",guard[1],guard[3]);pBindBuffer(0x90D2,0);return -1;}}
    if(b->field_mode&&b->tail_light>=0)memcpy(b->tail_rgb,read_data+((pixels+3)&~3L)+288,24);
    if(td_verifying&&getenv("TUINDUKE_VERIFY_PACKED_READBACK")){
        unsigned long original[8];double rgb[3];
        if(b->field_mode>=2){pBindBuffer(0x90D2,world_buffers[7]);pGetBufferSubData(0x90D2,0,32,original);if(memcmp(original,read_data+((pixels+3)&~3L)+256,32)){fputs("Packed GPU status mismatch\n",stderr);exit(3);}}
        if(b->field_mode&&b->tail_light>=0){pBindBuffer(0x90D2,world_buffers[2]);pGetBufferSubData(0x90D2,128+b->tail_light*24L,24,rgb);if(memcmp(rgb,b->tail_rgb,24)){fputs("Packed GPU sampler RGB mismatch\n",stderr);exit(3);}}
        pBindBuffer(0x90D2,0);world_return_audits++;
    }
    stamp=world_clock();world_read_detail[2]+=stamp-clock;clock=stamp;
    error=glGetError();if(error){printf("GPU world dispatch error 0x%x; CPU replay\n",error);return 0;}
    if(b->field_mode>=2){world_cache_initialized=1;world_cache_old=b->old_bleed;world_cache_side=1-world_cache_side;}
    memcpy(b->frame,read_data,pixels);world_read_detail[3]+=world_clock()-clock;world_phase_ms[4]+=world_clock()-final_start;world_driver_calls++;
    if(timed){
        unsigned long long ticks[13];int q;for(q=0;q<13;q++)pGetQueryObjectui64v(world_queries[q],0x8866,&ticks[q]);
        if(world_driver_calls>10){world_gpu_records++;for(q=0;q<12;q++)world_gpu_phase[q]+=(double)(ticks[q+1]-ticks[q])/1000000.0;}
        if(world_gpu_records&&world_driver_calls%30==0){printf("GPU timestamps (%lu samples):",world_gpu_records);for(q=0;q<12;q++)printf(" p%d=%.4f",q,world_gpu_phase[q]/world_gpu_records);puts(" ms");}
    }
    if(td_verifying&&world_driver_calls%45==0)printf("GPU world end-to-end: views=%lu nodes=%lu exact_rays=%lu baked_nodes=%lu node_hash_collisions=%lu\n",world_end_views,world_end_nodes,world_end_exact,world_end_baked,world_node_collisions);
    if(td_verifying&&world_driver_calls%45==0&&world_upload_records){printf("GPU CPU upload parts (%lu samples):",world_upload_records);for(i=0;i<11;i++)printf(" u%ld=%.4f",i,world_upload_parts[i]/world_upload_records);puts(" ms");}
    if(td_verifying&&world_driver_calls%45==0)printf("GPU packed return audits=%lu\n",world_return_audits);
    if(td_verifying&&world_driver_calls%45==0)printf("GPU world CPU detail: final_queue=%.4f frame_read=%.4f guard_tail=%.4f finish_copy=%.4f ms/draw\n",world_read_detail[0]/world_driver_calls,world_read_detail[1]/world_driver_calls,world_read_detail[2]/world_driver_calls,world_read_detail[3]/world_driver_calls);
    if(td_verifying&&world_driver_calls%45==0)printf("GPU world driver: upload=%.4f gather=%.4f nodes=%.4f interpolate=%.4f palette_read=%.4f ms/draw\n",world_phase_ms[0]/world_driver_calls,world_phase_ms[1]/world_driver_calls,world_phase_ms[2]/world_driver_calls,world_phase_ms[3]/world_driver_calls,world_phase_ms[4]/world_driver_calls);
    return 1;
}
static GLuint shader(GLenum type,const char *a,const char *b)
{
    const char *parts[3];GLuint s;GLint good;char log[2048];
    parts[0]="#version 120\n";parts[1]=a;parts[2]=b?b:"";
    s=pCreateShader(type);
    if(type==VERTEX_SHADER)pShaderSource(s,1,&vertex,NULL);else pShaderSource(s,3,parts,NULL);
    pCompileShader(s);pGetShaderiv(s,COMPILE_STATUS,&good);
    if(!good){pGetShaderInfoLog(s,sizeof(log),NULL,log);fprintf(stdout,"GPU shader: %s\n",log);pDeleteShader(s);return 0;}
    return s;
}
static GLuint program(const char *a,const char *b)
{
    GLuint v=shader(VERTEX_SHADER,NULL,NULL),f=shader(FRAGMENT_SHADER,a,b),p;GLint good;char log[2048];
    if(!v||!f){if(v)pDeleteShader(v);if(f)pDeleteShader(f);return 0;}
    p=pCreateProgram();pAttachShader(p,v);pAttachShader(p,f);pLinkProgram(p);
    pDeleteShader(v);pDeleteShader(f);pGetProgramiv(p,LINK_STATUS,&good);
    if(!good){pGetProgramInfoLog(p,sizeof(log),NULL,log);fprintf(stdout,"GPU link: %s\n",log);pDeleteProgram(p);return 0;}
    return p;
}
void td_gpu_shutdown(void)
{
    int i;active=0;
    if(context){wglMakeCurrent(device,context);
        if(world_output_map&&pUnmapBuffer){pBindBuffer(0x90D2,world_buffers[5]);pUnmapBuffer(0x90D2);}world_output_map=NULL;world_output_requested=0;
        if(perf_query_ready&&pDeleteQueries)pDeleteQueries(2,perf_queries);perf_query_ready=perf_query_pending=0;
        if(world_query_ready&&pDeleteQueries)pDeleteQueries(13,world_queries);memset(world_queries,0,sizeof(world_queries));world_query_ready=0;world_gpu_records=0;memset(world_gpu_phase,0,sizeof(world_gpu_phase));world_bake_revision=-1;
        for(i=0;i<20;i++)if(world_programs[i])pDeleteProgram(world_programs[i]);memset(world_programs,0,sizeof(world_programs));if(pDeleteBuffers)pDeleteBuffers(9,world_buffers);
        world_cache_initialized=world_cache_side=world_cache_tick=0;world_cache_old=-1;world_program=world_ready=world_tried=world_uploaded=world_generation=0;memset(world_buffers,0,sizeof(world_buffers));memset(world_capacity,0,sizeof(world_capacity));
        free(world_readback);world_readback=NULL;world_readback_size=0;free(world_node_readback);world_node_readback=NULL;world_node_readback_size=0;
        if(light_program)pDeleteProgram(light_program);if(pDeleteBuffers)pDeleteBuffers(8,light_buffers);
        light_program=light_tried=light_geometry=light_cache_tick=light_cache_side=0;light_cache_old=-1;memset(light_buffers,0,sizeof(light_buffers));memset(light_capacity,0,sizeof(light_capacity));
        if(pDeleteFramebuffers)pDeleteFramebuffers(5,fbos);
        glDeleteTextures(8,textures);
        if(pDeleteProgram)for(i=0;i<7;i++)if(programs[i])pDeleteProgram(programs[i]);
        wglMakeCurrent(NULL,NULL);wglDeleteContext(context);context=NULL;}
    if(device){ReleaseDC(window,device);device=NULL;}free(readback);readback=NULL;width=height=0;
    hq_lut_ready=0;filter_width=filter_height=filter_scale=filtered=filter_failed=0;memset(programs,0,sizeof(programs));
}
int td_gpu_active(void){return active;}
int td_gpu_attach(void *handle)
{
    PIXELFORMATDESCRIPTOR pf;int format,i;const char *renderer;
    if(active)return 1;if(failed||!td_gpu_enabled)return 0;
    window=(HWND)handle;device=GetDC(window);memset(&pf,0,sizeof(pf));pf.nSize=sizeof(pf);pf.nVersion=1;
    pf.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;pf.iPixelType=PFD_TYPE_RGBA;pf.cColorBits=32;
    format=ChoosePixelFormat(device,&pf);
    if(!format||!SetPixelFormat(device,format,&pf))goto fail;
    context=wglCreateContext(device);if(!context||!wglMakeCurrent(device,context))goto fail;
    renderer=(const char *)glGetString(GL_RENDERER);fprintf(stdout,"GPU renderer: %s (%s)\n",renderer,glGetString(GL_VERSION));
    if(!renderer||strstr(renderer,"GDI Generic"))goto fail;
#define LOAD(name,ext) p##name=entry("gl" #name,ext);if(!p##name)goto fail
    LOAD(CreateShader,0);LOAD(ShaderSource,0);LOAD(CompileShader,0);LOAD(GetShaderiv,0);LOAD(GetShaderInfoLog,0);LOAD(DeleteShader,0);
    LOAD(CreateProgram,0);LOAD(AttachShader,0);LOAD(LinkProgram,0);LOAD(GetProgramiv,0);LOAD(GetProgramInfoLog,0);LOAD(DeleteProgram,0);
    LOAD(UseProgram,0);LOAD(GetUniformLocation,0);LOAD(Uniform1i,0);LOAD(Uniform1f,0);LOAD(Uniform2f,0);LOAD(ActiveTexture,0);
    LOAD(GenFramebuffers,1);LOAD(DeleteFramebuffers,1);LOAD(BindFramebuffer,1);LOAD(FramebufferTexture2D,1);LOAD(CheckFramebufferStatus,1);
#undef LOAD
    if(td_verifying&&getenv("TUINDUKE_TEST_GPU_FAIL"))goto fail;
    lamp_halo=!(td_verifying&&getenv("TUINDUKE_TEST_LEGACY_LAMP_VISUALS"));programs[0]=program(decode,extract);programs[1]=program(blur,NULL);programs[2]=program(decode,composite);programs[3]=program(copy,NULL);
    for(i=0;i<4;i++)if(!programs[i])goto fail;
    glDisable(GL_DITHER);glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ALIGNMENT,1);
    glGenTextures(8,textures);pGenFramebuffers(5,fbos);
    swap_interval=(void *)wglGetProcAddress("wglSwapIntervalEXT");current_interval=-1;
    active=1;atexit(td_gpu_shutdown);puts("GPU presentation and bloom enabled");return 1;
fail:
    puts("GPU unavailable; using CPU presentation and bloom");td_gpu_shutdown();failed=1;return 0;
}
static void texture(int unit,GLuint id)
{
    pActiveTexture(TEXTURE0+unit);glBindTexture(GL_TEXTURE_2D,id);
}
static void quad(int flip)
{
    glBegin(GL_QUADS);glTexCoord2f(0,flip?1:0);glVertex2f(-1,-1);glTexCoord2f(1,flip?1:0);glVertex2f(1,-1);
    glTexCoord2f(1,flip?0:1);glVertex2f(1,1);glTexCoord2f(0,flip?0:1);glVertex2f(-1,1);glEnd();
}
static void use(GLuint p)
{
    pUseProgram(p);pUniform1i(pGetUniformLocation(p,"indexed"),0);pUniform1i(pGetUniformLocation(p,"palette"),1);
    pUniform1i(pGetUniformLocation(p,"LUT"),3);pUniform1i(pGetUniformLocation(p,"glow"),2);pUniform1i(pGetUniformLocation(p,"image"),0);
    pUniform1f(pGetUniformLocation(p,"lampHalo"),(float)lamp_halo);
}
static int resize(int w,int h)
{
    int i,tw,th;
    if(width==w&&height==h)return 1;
    for(i=0;i<5;i++){
        texture(0,textures[i]);tw=i==1?256:(i==2||i==3?(w+3)/4:w);th=i==1?1:(i==2||i==3?(h+3)/4:h);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,(i==2||i==3)?GL_LINEAR:GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,(i==2||i==3)?GL_LINEAR:GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,CLAMP_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,CLAMP_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,i==0?GL_LUMINANCE8:GL_RGBA8,tw,th,0,i==0?GL_LUMINANCE:GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    }
    for(i=0;i<3;i++){pBindFramebuffer(FRAMEBUFFER,fbos[i]);pFramebufferTexture2D(FRAMEBUFFER,COLOR_ATTACHMENT,GL_TEXTURE_2D,textures[i+2],0);
        if(pCheckFramebufferStatus(FRAMEBUFFER)!=FRAMEBUFFER_COMPLETE)return 0;}
    width=w;height=h;palette_valid=0;free(readback);readback=NULL;
    fprintf(stdout,"GPU targets: %d x %d\n",w,h);return glGetError()==GL_NO_ERROR;
}
/* A real 2x-4x xBRZ pass followed by an area resolve also smooths native-size
   output. Internal world rendering and lighting stay at the selected resolution.
   Allocate and compile only when requested, preserving the Off path's cost. */
static int filter_resize(int w,int h,int factor)
{
    int i,tw,th;GLint maximum;
    if(filter_failed&&failed_filter_width==w&&failed_filter_height==h&&failed_filter_scale==factor&&failed_filter_mode==td_xbrz)return 0;
    filter_failed=0;
    if(td_xbrz==4){
        if(!programs[5])programs[5]=program(td_hq4x_shader,NULL);
        if(!programs[5])goto fail;
        if(!hq_lut_ready){
            FILE *f=fopen("hq4x-lut.rgba","rb");unsigned char *lut;int good;
            if(!f)goto fail;lut=malloc(256UL*256*4);if(!lut){fclose(f);goto fail;}
            good=fread(lut,1,256UL*256*4,f)==256UL*256*4&&fgetc(f)==EOF;fclose(f);
            if(!good){free(lut);goto fail;}
            texture(3,textures[7]);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,CLAMP_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,CLAMP_EDGE);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,256,256,0,GL_RGBA,GL_UNSIGNED_BYTE,lut);free(lut);hq_lut_ready=1;
        }
    }else if(!programs[4])programs[4]=program(td_xbrz_shader,NULL);
    if(!programs[6])programs[6]=program(resolve,NULL);
    if(!(td_xbrz==4?programs[5]:programs[4])||!programs[6])goto fail;
    if(filter_width==w&&filter_height==h&&filter_scale==factor)return 1;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maximum);if(w*factor>maximum||h*factor>maximum)goto fail;
    for(i=5;i<7;i++){
        tw=i==5?w*factor:w;th=i==5?h*factor:h;texture(0,textures[i]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,CLAMP_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,CLAMP_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,tw,th,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
        pBindFramebuffer(FRAMEBUFFER,fbos[i-2]);
        pFramebufferTexture2D(FRAMEBUFFER,COLOR_ATTACHMENT,GL_TEXTURE_2D,textures[i],0);
        if(pCheckFramebufferStatus(FRAMEBUFFER)!=FRAMEBUFFER_COMPLETE)goto fail;
    }
    if(glGetError()!=GL_NO_ERROR)goto fail;
    filter_width=w;filter_height=h;filter_scale=factor;fprintf(stdout,"GPU %s targets: %d x %d -> %d x %d (%dx)\n",td_xbrz==4?"HQ4x":"xBRZ",w*factor,h*factor,w,h,factor);return 1;
fail:
    td_gpu_clear_errors();
    failed_filter_width=w;failed_filter_height=h;failed_filter_scale=factor;failed_filter_mode=td_xbrz;
    filter_width=filter_height=filter_scale=0;
    filter_failed=1;puts("GPU pixel filter unavailable; keeping original pixel presentation");
    if(!td_verifying)td_notify("PIXEL FILTER UNAVAILABLE");return 0;
}
int td_gpu_frame(unsigned char *pixels,unsigned char *pal,int w,int h,int bottom,int effects,int cw,int ch,int dx,int dy,int dw,int dh)
{
    unsigned char rgba[1024];int i,qw=(w+3)/4,qh=(h+3)/4,factor=td_xbrz==4?4:td_xbrz+1;float limit=(bottom+1.0f)/h,strength,spread=(float)h/720.0f;
    if(!active)return 0;
    if(spread<1.0f)spread=1.0f;if(spread>3.0f)spread=3.0f;
    if(current_interval!=(td_verifying?0:td_vsync)){current_interval=td_verifying?0:td_vsync;if(swap_interval)swap_interval(current_interval);}
    if(!resize(w,h))goto fail;
    texture(0,textures[0]);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_LUMINANCE,GL_UNSIGNED_BYTE,pixels);
    if(!palette_valid||memcmp(old_palette,pal,1024)){
        for(i=0;i<256;i++){rgba[i*4]=pal[i*4+2]*4;rgba[i*4+1]=pal[i*4+1]*4;rgba[i*4+2]=pal[i*4]*4;rgba[i*4+3]=255;}
        texture(1,textures[1]);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,256,1,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
        memcpy(old_palette,pal,1024);palette_valid=1;
    }
    strength=effects&&td_lighting_enabled?td_bloom/100.0f:0.0f;
    if(strength>0){
        texture(0,textures[0]);texture(1,textures[1]);pActiveTexture(TEXTURE0);
        pBindFramebuffer(FRAMEBUFFER,fbos[0]);glViewport(0,0,qw,qh);use(programs[0]);
        pUniform2f(pGetUniformLocation(programs[0],"pixel"),1.0f/w,1.0f/h);pUniform1f(pGetUniformLocation(programs[0],"worldLimit"),limit);quad(0);
        use(programs[1]);pBindFramebuffer(FRAMEBUFFER,fbos[1]);texture(0,textures[2]);
        pUniform2f(pGetUniformLocation(programs[1],"direction"),spread/qw,0);quad(0);
        pBindFramebuffer(FRAMEBUFFER,fbos[0]);texture(0,textures[3]);pUniform2f(pGetUniformLocation(programs[1],"direction"),0,spread/qh);quad(0);
    }
    pBindFramebuffer(FRAMEBUFFER,fbos[2]);glViewport(0,0,w,h);use(programs[2]);
    texture(0,textures[0]);texture(1,textures[1]);texture(2,textures[2]);pActiveTexture(TEXTURE0);
    pUniform1f(pGetUniformLocation(programs[2],"strength"),strength*0.8f);pUniform1f(pGetUniformLocation(programs[2],"worldLimit"),limit);quad(0);
    filtered=0;
    if(td_xbrz&&filter_resize(w,h,factor)){
        GLuint filter_program=td_xbrz==4?programs[5]:programs[4];
        pBindFramebuffer(FRAMEBUFFER,fbos[3]);glViewport(0,0,w*factor,h*factor);use(filter_program);texture(0,textures[4]);
        if(td_xbrz==4)texture(3,textures[7]);pActiveTexture(TEXTURE0);
        pUniform2f(pGetUniformLocation(filter_program,"TextureSize"),(float)w,(float)h);
        pUniform2f(pGetUniformLocation(filter_program,"OutputSize"),(float)w*factor,(float)h*factor);quad(0);
        pBindFramebuffer(FRAMEBUFFER,fbos[4]);glViewport(0,0,w,h);use(programs[6]);texture(0,textures[5]);
        pUniform2f(pGetUniformLocation(programs[6],"pixel"),1.0f/(w*factor),1.0f/(h*factor));
        pUniform1i(pGetUniformLocation(programs[6],"factor"),factor);quad(0);
        filtered=1;
        if(td_verifying&&getenv("TUINDUKE_FILTER_CAPTURE"))fprintf(stdout,"Pixel filter: %s, direct upscale target %dx\n",td_xbrz==4?"HQ4x":"xBRZ",factor);
    }
    pBindFramebuffer(FRAMEBUFFER,0);glViewport(0,0,cw,ch);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
    glViewport(dx,ch-dy-dh,dw,dh);use(programs[3]);texture(0,textures[filtered?((dw>w||dh>h)?5:6):4]);quad(1);
    if(glGetError()!=GL_NO_ERROR)goto fail;
    if(!td_verifying)SwapBuffers(device);else if(getenv("TUINDUKE_GPU_FENCE"))glFinish();else glFlush();return 1;
fail:
    puts("GPU frame failed; falling back to CPU");td_gpu_shutdown();failed=1;return 0;
}
unsigned long *td_gpu_readback(void)
{
    if(!active)return NULL;
    if(!readback)readback=malloc(width*height*4);if(!readback)return NULL;
    if(filtered&&td_verifying&&getenv("TUINDUKE_FILTER_CAPTURE")){
        int w=width*filter_scale,h=height*filter_scale;unsigned long bytes=(unsigned long)w*h*4;
        unsigned char *data=malloc(bytes);FILE *f;BITMAPFILEHEADER header;BITMAPINFOHEADER info;
        if(data){
            pBindFramebuffer(FRAMEBUFFER,fbos[3]);glReadPixels(0,0,w,h,BGRA,GL_UNSIGNED_BYTE,data);
            memset(&header,0,sizeof(header));memset(&info,0,sizeof(info));header.bfType=0x4d42;
            header.bfOffBits=sizeof(header)+sizeof(info);header.bfSize=header.bfOffBits+bytes;
            info.biSize=sizeof(info);info.biWidth=w;info.biHeight=-h;info.biPlanes=1;info.biBitCount=32;info.biCompression=BI_RGB;info.biSizeImage=bytes;
            f=fopen("filter-upscaled-frame.bmp","wb");if(f){fwrite(&header,sizeof(header),1,f);fwrite(&info,sizeof(info),1,f);fwrite(data,1,bytes,f);fclose(f);}free(data);
        }
    }
    pBindFramebuffer(FRAMEBUFFER,fbos[filtered?4:2]);glReadPixels(0,0,width,height,BGRA,GL_UNSIGNED_BYTE,readback);pBindFramebuffer(FRAMEBUFFER,0);
    return readback;
}
