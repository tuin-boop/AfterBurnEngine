/* C calling-convention boundary for the modern lighting module. */
#ifndef TD_LIGHTING_BRIDGE_H
#define TD_LIGHTING_BRIDGE_H
extern FILE *tdms_stdout,*tdms_stderr;
FILE *__cdecl tdms_fopen(const char *,const char *);
int __cdecl tdms_fclose(FILE *);
char *__cdecl tdms_fgets(char *,int,FILE *);
int __cdecl tdms_fprintf(FILE *,const char *,...);
int __cdecl tdms_fputs(const char *,FILE *);
int __cdecl tdms_puts(const char *);
int __cdecl tdms_sscanf(const char *,const char *,...);
void *__cdecl tdms_malloc(unsigned);
void __cdecl tdms_free(void *);
void __cdecl tdms_exit(int);
int __cdecl tdms_atoi(const char *);
char *__cdecl tdms_getenv(const char *);
double __cdecl tdms_ceil(double);
void __cdecl tdms_bake_progress(int,int);
void __cdecl tdms_monsters_tick(void);
void __cdecl tdms_xyzmirror(short,short);
void __cdecl tdms_resettimevars(void);
short __cdecl tdms_spawn(short,short);
void __cdecl tdms_loadtile(short);
int __cdecl tdms_light_circuits(short *,int);
int __cdecl tdms_light_test(int,int);
int __cdecl tdms_episode(void);
int __cdecl tdms_cansee(long,long,long,short,long,long,long,short);
int __cdecl tdms_inside(long,long,short);
void __cdecl tdms_getzsofslope(short,long,long,long *,long *);
int __cdecl tdms_getclosestcol(long,long,long);
long __cdecl tdms_mulscale14(long,long);
int __cdecl tdms_getangle(long,long);
int __cdecl tdms_changespritesect(short,short);
int __cdecl tdms_setsprite(short,long,long,long);
void __cdecl tdms_clearfifo(void);
int __cdecl tdms_checkhitswitch(short,long,char);
int __cdecl tdms_loadplayer(signed char);
long __cdecl tdms_slope_denominator(short);
double __cdecl tdms_time_ms(void);
int __cdecl tdms_gpu_light_available(void);
int __cdecl tdms_gpu_light_mode(void);
void __cdecl tdms_camera_guard_begin(short);
void __cdecl tdms_camera_guard_end(void);
int __cdecl tdms_gpu_light_dispatch(const void *,int,const void *,int,const void *,int,const void *,int,const void *,int,void *,int,int,unsigned long);
int __cdecl tdms_gpu_world_available(void);
int __cdecl tdms_gpu_world_draw(const TDWorldBatch *);
int __cdecl tdms_gpu_world_mode(void);
unsigned long __cdecl tdms_texture_revision(int);
#ifdef TD_LIGHTING_MODERN
#undef stdout
#undef stderr
#define stdout tdms_stdout
#define stderr tdms_stderr
#define fopen tdms_fopen
#define fclose tdms_fclose
#define fgets tdms_fgets
#define fprintf tdms_fprintf
#define fputs tdms_fputs
#define puts tdms_puts
#define sscanf tdms_sscanf
#define malloc tdms_malloc
#define free tdms_free
#define exit tdms_exit
#define atoi tdms_atoi
#define getenv tdms_getenv
#define ceil tdms_ceil
#define sqrt(value) _mm_cvtsd_f64(_mm_sqrt_sd(_mm_setzero_pd(),_mm_set_sd(value)))
#define td_monsters_tick tdms_monsters_tick
#define xyzmirror tdms_xyzmirror
#define resettimevars tdms_resettimevars
#define spawn tdms_spawn
#define loadtile tdms_loadtile
#define cansee tdms_cansee
#define inside tdms_inside
#define getzsofslope tdms_getzsofslope
#define getclosestcol tdms_getclosestcol
#define mulscale14 tdms_mulscale14
#define getangle tdms_getangle
#define changespritesect tdms_changespritesect
#define setsprite tdms_setsprite
#define clearfifo tdms_clearfifo
#define checkhitswitch tdms_checkhitswitch
#define loadplayer tdms_loadplayer
#endif
#endif
