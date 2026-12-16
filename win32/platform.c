/* Native Windows platform for the original 2003 Duke/Build source release.
   Uses Watcom's original 32-bit register ABI so the engine and drawing assembly
   remain the original implementation. New platform code is GPL-2.0-or-later. */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <process.h>
#include "duke3d.h"
#include "mouse.h"

extern long bytesperline,frameplace,xres,yres,maxpages;
extern long validmodecnt,validmodexdim[],validmodeydim[];
extern short globalpicnum,globalshiftval;
extern long vplce[4],vince[4],bufplce[4],palookupoffse[4];
static HWND td_window;
static BITMAPINFO *td_bitmap;
static unsigned char td_palette[1024];
static task td_timer;
static LARGE_INTEGER td_frequency,td_previous;
/* Fractional timer ticks, in QPC-frequency units. The renderer also uses the
   x87 unit; scheduling must not depend on floating-point flags or NaNs. */
static ULONGLONG td_tick_credit;
static int td_timer_resolution;
double td_profile_ms(void){LARGE_INTEGER now;QueryPerformanceCounter(&now);return (double)now.QuadPart*1000.0/td_frequency.QuadPart;}
static long td_slope_min=0x7fffffff,td_slope_max=(-2147483647L-1),td_slope_old_overflows;
void td_slope_bounds_audit(long first,long last)
{
    td_slope_min=min(td_slope_min,first);td_slope_max=max(td_slope_max,last);
    if(first<0||last>=2048)td_slope_old_overflows++;
    if(first< -65536L||last>65535L+MAXYDIM){fputs("Slope lookup range exceeded\n",stderr);exit(3);}
}
static void td_restore_timer_resolution(void){if(td_timer_resolution){timeEndPeriod(1);td_timer_resolution=0;}}
long td_smooth_ratio(long ratio){
    if(td_verifying||ratio>=65536)return ratio;
    return min(65536L,ratio+(long)((td_tick_credit*65536)/(td_frequency.QuadPart*TICSPERFRAME)));
}
static long td_timer_due(LONGLONG elapsed)
{
    ULONGLONG due;
    if(td_frequency.QuadPart<=0||td_timer.rate<=0||td_timer.rate>10000){td_tick_credit=0;return 0;}
    if(elapsed<0)elapsed=0;
    if(elapsed>td_frequency.QuadPart/4)elapsed=td_frequency.QuadPart/4;
    if(td_tick_credit>=(ULONGLONG)td_frequency.QuadPart)td_tick_credit=0;
    td_tick_credit+=(ULONGLONG)elapsed*td_timer.rate;
    /* Most renderer timer polls occur between ticks. Avoid the software 64-bit
       division in this very frequent path; retain integer timing throughout. */
    if(td_tick_credit<(ULONGLONG)td_frequency.QuadPart)return 0;
    due=td_tick_credit/td_frequency.QuadPart;td_tick_credit%=td_frequency.QuadPart;
    return (long)due;
}
static void td_timer_fpu_save(void *);
#pragma aux td_timer_fpu_save = "fnsave [eax]" parm [eax] modify exact [];
static void td_timer_fpu_restore(void *);
#pragma aux td_timer_fpu_restore = "frstor [eax]" parm [eax] modify exact [];
static void td_timer_fpu_full(void);
#pragma aux td_timer_fpu_full = "fldz" "fldz" "fldz" "fldz" "fldz" "fldz" "fldz" "fldz" modify exact [];
static void td_timer_verify(void)
{
    LARGE_INTEGER frequency=td_frequency;ULONGLONG credit=td_tick_credit;long rate=td_timer.rate,ticks=0,errors=0,i;
    unsigned char fpu[108],probe[108];FILE *f;union {unsigned long word[2];double value;} bad;volatile double legacy;int legacy_iterations=0;
    td_timer_fpu_save(fpu);
    bad.word[0]=0;bad.word[1]=0x7ff80000UL;legacy=bad.value;
    /* Bounded reproduction of the old comparison; never run it unbounded. */
    while(legacy>=1.0&&legacy_iterations<4){legacy-=1.0;legacy_iterations++;}
    td_frequency.QuadPart=1000;td_timer.rate=120;td_tick_credit=0;
    if(td_timer_due(8)!=0||td_timer_due(1)!=1||td_tick_credit!=80)errors++;
    if(td_timer_due(100000)!=30||td_timer_due(-1)!=0||td_tick_credit!=80)errors++;
    for(i=0;i<1000;i++)ticks+=td_timer_due(1);if(ticks!=120||td_tick_credit!=80)errors++;
    td_tick_credit=~(ULONGLONG)0;if(td_timer_due(0)!=0||td_tick_credit)errors++;
    td_timer_fpu_save(probe); /* Reset probe state, then fill all x87 slots. */
    td_timer_fpu_full();td_tick_credit=0;
    ticks=td_timer_due(9); /* No x87 arithmetic, even with no free stack slots. */
    td_timer_fpu_restore(fpu);
    if(ticks!=1||td_tick_credit!=80)errors++;
    td_timer.rate=0;if(td_timer_due(100)!=0||td_tick_credit)errors++;
    td_frequency=frequency;td_tick_credit=credit;td_timer.rate=rate;
    f=fopen("integer-timer-check.txt","w");if(f){fprintf(f,"fractional_ticks_checked=1\ncatchup_cap_ticks=30\nnegative_elapsed_checked=1\ninvalid_credit_checked=1\nx87_full_stack_checked=1\nlegacy_nan_iterations=%d\nerrors=%d\n",legacy_iterations,errors);fclose(f);}if(errors)exit(3);
}
static int td_pumping,td_focused=1,td_mouse_x,td_mouse_y;
static int td_mouse_captured;
static int td_keys[64][2],td_buttons[8],td_sensitivity=8;
static int td_keyread,td_keywrite;
static unsigned char td_keyqueue[256];
static int td_framecount;
static volatile DWORD td_progress;
static volatile int td_watch_active;
static HANDLE td_main_thread;
static const char * volatile td_watch_stage="starting";
static void td_watch_stop(void){td_watch_active=0;}
/* A freeze bypasses the exception handler. Capture registers and stack without
   holding the game thread suspended during file IO or CRT allocation. */
static unsigned __stdcall td_watch_worker(void *unused)
{
    DWORD reported=0;CONTEXT context;unsigned long stack[64];SIZE_T bytes;FILE *f;
    char path[180],module[MAX_PATH];SYSTEMTIME time;MEMORY_BASIC_INFORMATION region;
    while(td_watch_active){
        Sleep(1000);
        if(!td_watch_active||!td_progress||GetTickCount()-td_progress<10000||reported==td_progress)continue;
        reported=td_progress;memset(&context,0,sizeof(context));context.ContextFlags=CONTEXT_FULL;bytes=0;
        if(SuspendThread(td_main_thread)==(DWORD)-1)continue;
        if(GetThreadContext(td_main_thread,&context))ReadProcessMemory(GetCurrentProcess(),(void *)context.Esp,stack,sizeof(stack),&bytes);
        ResumeThread(td_main_thread);
        GetLocalTime(&time);
        sprintf(path,td_verifying?"verification-hang.txt":"logs/player-%04u%02u%02u-%02u%02u%02u-%lu.hang.txt",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,GetCurrentProcessId());
        f=fopen(path,"w");if(!f)continue;
        fprintf(f,"No main-thread progress for %lu ms; stage=%s frame=%d\nEIP=%08lx ESP=%08lx EBP=%08lx\n",GetTickCount()-reported,td_watch_stage,td_framecount,context.Eip,context.Esp,context.Ebp);
        if(VirtualQuery((void *)context.Eip,&region,sizeof(region))&&GetModuleFileName((HMODULE)region.AllocationBase,module,sizeof(module)))fprintf(f,"Module=%s offset=%08lx\n",module,context.Eip-(unsigned long)region.AllocationBase);
        fprintf(f,"Episode=%ld Level=%ld Camera=%ld,%ld,%ld Sector=%d Blood=%d\n",(long)ud.volume_number+1,(long)ud.level_number+1,ps[0].posx,ps[0].posy,ps[0].posz,ps[0].cursectnum,td_blood_style);
        {int i;for(i=0;i<bytes/sizeof(stack[0]);i++)fprintf(f,"stack[%d]=%08lx\n",i,stack[i]);}
        td_audio_diagnostics(f);fclose(f);
    }
    CloseHandle(td_main_thread);return 0;
}
static void td_watch_start(void)
{
    HANDLE worker;
    if(td_watch_active||(td_verifying&&!getenv("TUINDUKE_TEST_HANG_DIAGNOSTIC")))return;
    if(!DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&td_main_thread,0,FALSE,DUPLICATE_SAME_ACCESS))return;
    td_progress=GetTickCount();td_watch_active=1;
    worker=(HANDLE)_beginthreadex(NULL,65536,td_watch_worker,NULL,0,NULL);
    if(worker){CloseHandle(worker);atexit(td_watch_stop);}else{td_watch_active=0;CloseHandle(td_main_thread);}
}
static int td_test_frames;
int td_verifying,td_verification_ready;
static int td_capture_pending;
static long td_verify_start_x,td_verify_start_y,td_verify_tick,td_verify_controls;
static int td_verify_start_ammo=-1;
static int td_running;
static char td_grp_environment[2048];
static long td_pending_width,td_pending_height,td_old_width,td_old_height;
static int td_pending_display,td_pending_full,td_old_full,td_reverting;
static DWORD td_confirm_until;
static HDC td_back_dc;
static HBITMAP td_back_bitmap,td_back_original;
static int td_back_width,td_back_height;
static HRESULT (WINAPI *td_dwm_flush)(void);
static LARGE_INTEGER td_render_begin;
static double td_profile_render,td_profile_post;
static long td_profile_frames;
static LARGE_INTEGER td_scope_start[13];
static LONGLONG td_scope_elapsed[13];
static unsigned long td_scope_count[13];

#include "performance.inc"
void td_profile_scope(int section,int begin)
{
    LARGE_INTEGER now;static int trace=-1;int verify;
    if(trace<0)trace=td_verifying&&getenv("TUINDUKE_FLASHLIGHT_PROFILE")!=NULL;
    verify=td_verifying&&td_verification_ready&&(trace||td_framecount>10);
    if((!verify&&!td_perf_enabled())||section<0||section>=13)return;
    QueryPerformanceCounter(&now);
    if(begin)td_scope_start[section]=now;
    else {td_perf_scope(section,(double)(now.QuadPart-td_scope_start[section].QuadPart)*1000.0/td_frequency.QuadPart);
        if(verify){td_scope_elapsed[section]+=now.QuadPart-td_scope_start[section].QuadPart;td_scope_count[section]++;}
        if(trace&&(section==0||section==1||section==5)){printf("Flashlight profile frame=%ld section=%d ms=%.4f\n",td_framecount,section,(double)(now.QuadPart-td_scope_start[section].QuadPart)*1000.0/td_frequency.QuadPart);fflush(stdout);}
    }
}
static LARGE_INTEGER td_previous_frame;
static double td_frame_intervals;
static long td_frame_interval_count;
static double td_moving_intervals[4096],td_settled_intervals[4096];
static long td_moving_count,td_settled_count;
static int td_previous_geometry_moving;
static int td_compare_interval(const void *a,const void *b){double x=*(const double *)a,y=*(const double *)b;return x<y?-1:x>y;}
static void td_interval_report(FILE *f,const char *label,double *values,long count){
    long i,rank;double sum=0;if(!count)return;
    for(i=0;i<count;i++)sum+=values[i];qsort(values,count,sizeof(double),td_compare_interval);rank=(count*99+99)/100-1;
    fprintf(f,"%s_frames=%ld\n%s_interval_ms=%.4f\n%s_p99_ms=%.4f\n%s_worst_ms=%.4f\n",label,count,label,sum/count,label,values[rank],label,values[count-1]);
}
/* Enhanced lighting already models attenuation in world space. Build's
   additional camera-depth palette darkening otherwise looks like moving
   shadow bands. Preserve native underwater visibility and the lighting-disabled path. */
static long td_visibility_value(long original,int sect,int enabled,int legacy)
{
    if(sect>=MAXSECTORS)sect-=MAXSECTORS;
    if(!enabled||legacy||sect<0||sect>=numsectors)return original;
    if(sector[sect].lotag==2)return original;
    return 0;
}
long td_world_visibility(long original,int sect)
{
    static int legacy=-1,audited;
    if(legacy<0)legacy=td_verifying&&getenv("TUINDUKE_TEST_LEGACY_DISTANCE_SHADE")!=NULL;
    if(td_verifying&&!audited&&getenv("TUINDUKE_DISTANCE_SHADE_AUDIT")){
        int i,ordinary=0,water=0,density=0,errors=0;FILE *f;audited=1;
        for(i=0;i<numsectors;i++){
            long value=td_visibility_value(512,i,1,0);
            if(sector[i].lotag==2){water++;if(value!=512)errors++;}
            else{ordinary++;if(value!=0)errors++;}
            if(sector[i].visibility)density++;
            if(td_visibility_value(512,i,0,0)!=512||td_visibility_value(512,i,1,1)!=512)errors++;
        }
        if(!ordinary)errors++;
        f=fopen("distance-shading-check.txt","w");if(f){fprintf(f,"ordinary_sectors=%d\nunderwater_sectors=%d\nnative_density_sectors=%d\nclassic_and_disabled_preserved=1\nerrors=%d\n",ordinary,water,density,errors);fclose(f);}
        if(errors)exit(3);
    }
    return td_visibility_value(original,sect,td_lighting_enabled,legacy);
}
static void td_camera_tour_tick(void)
{
    typedef struct {int sect;long x,y,angle,horizon;} TDTourPose;
    static TDTourPose poses[32];static int loaded,count,span,last=-1,step;int index,valid;long cz,fz,z;FILE *f;struct player_struct *p=&ps[0];TDTourPose *v;
    if(!td_verifying||!td_verification_ready||!getenv("TUINDUKE_CAMERA_TOUR"))return;
    if(!loaded){loaded=1;f=fopen(getenv("TUINDUKE_CAMERA_TOUR"),"r");if(!f||fscanf(f,"%d %d",&count,&span)!=2||count<1||count>32||span<4){fputs("Invalid camera tour header\n",stderr);exit(3);}
        for(index=0;index<count;index++)if(fscanf(f,"%d %ld %ld %ld %ld",&poses[index].sect,&poses[index].x,&poses[index].y,&poses[index].angle,&poses[index].horizon)!=5){fputs("Invalid camera tour pose\n",stderr);exit(3);}fclose(f);
    }
    index=step/span;step++;index=min(index,count-1);if(index==last)return;last=index;v=&poses[index];
    valid=v->sect>=0&&v->sect<numsectors&&inside(v->x,v->y,(short)v->sect);
    if(valid){getzsofslope((short)v->sect,v->x,v->y,&cz,&fz);valid=fz-cz>=(40L<<8);}
    if(!valid){printf("Camera tour: pose=%d perf=%lu valid=0 sector=%d\n",index,td_perf_frame_id(),v->sect);return;}
    z=fz-(38L<<8);
    p->posx=p->oposx=myx=omyx=v->x;p->posy=p->oposy=myy=omyy=v->y;p->posz=p->oposz=myz=omyz=z;p->cursectnum=mycursectnum=(short)v->sect;
    p->ang=p->oang=myang=omyang=v->angle&2047;p->horiz=p->ohoriz=myhoriz=omyhoriz=v->horizon;
    p->look_ang=p->rotscrnang=0;p->newowner=-1;p->over_shoulder_on=0;p->horizoff=p->ohorizoff=myhorizoff=omyhorizoff=0;ud.camerasprite=-1;
    p->truecz=cz;p->truefz=fz;hittype[p->i].ceilingz=cz;hittype[p->i].floorz=fz;
    setsprite(p->i,v->x,v->y,z+(38L<<8));changespritesect(p->i,(short)v->sect);
    printf("Camera tour: pose=%d perf=%lu valid=1 sector=%d camera=%ld,%ld,%ld,%ld,%ld\n",index,td_perf_frame_id(),v->sect,v->x,v->y,z,v->angle&2047,v->horizon);
}
void td_verify_weapon_pose(short player)
{
    struct player_struct *p;
    if(!td_verifying||!td_verification_ready||!getenv("TUINDUKE_TEST_STABLE_WEAPON")||player<0||player>=MAXPLAYERS)return;
    p=&ps[player];sprite[p->i].shade=0;p->weapon_sway=p->weapon_ang=p->hard_landing=0;
    p->fist_incs=p->knuckle_incs=p->kickback_pic=p->quick_kick=p->knee_incs=0;p->last_weapon=-1;p->weapon_pos=0;
}
void td_frame_begin(void){
    td_perf_begin();
    td_camera_tour_tick();
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_TEST_WEAPON")){
        /* Spawn/save views return before fixture-view setup. Apply the same
           explicit weapon override here so their timed intro cannot vary with
           renderer speed in image comparisons. */
        static int done;if(!done){struct player_struct *p=&ps[0];int weapon=max(0,min(MAX_WEAPONS-1,atoi(getenv("TUINDUKE_TEST_WEAPON"))));done=1;
            p->curr_weapon=weapon;p->gotweapon[weapon]=1;p->ammo_amount[weapon]=50;p->fist_incs=p->knuckle_incs=p->kickback_pic=0;p->last_weapon=-1;p->weapon_pos=0;
        }
    }
    td_watch_start();td_progress=GetTickCount();td_watch_stage="frame preparation";
    if(td_verifying&&getenv("TUINDUKE_TIMER_AUDIT")){static int done;if(!done){done=1;td_timer_verify();}}
    if(td_verifying&&getenv("TUINDUKE_TEST_HANG_DIAGNOSTIC")&&atoi(getenv("TUINDUKE_TEST_HANG_DIAGNOSTIC"))==1&&td_framecount==4)Sleep(11500);
    if(td_verifying&&td_verification_ready&&td_framecount>=3&&getenv("TUINDUKE_TEST_MENU_EPISODE")){
        static int done;if(!done){extern short probey;int errors=0;FILE *result;done=1;
            printf("Episode menu test: leaving E%dL%d\n",ud.volume_number+1,ud.level_number+1);
            ps[0].gm|=MODE_MENU;ready2send=0;KB_ClearKeysDown();cmenu(100);probey=1;
            KB_KeyDown[sc_Return]=1;menus();if(current_menu!=110||ud.m_volume_number!=1)errors++;
            KB_ClearKeysDown();probey=getenv("TUINDUKE_TEST_MENU_SKILL")?max(0,min(3,atoi(getenv("TUINDUKE_TEST_MENU_SKILL")))):2;KB_KeyDown[sc_Return]=1;menus();
            if(ud.volume_number!=1||ud.level_number!=0||!(ps[0].gm&MODE_GAME))errors++;
            KB_ClearKeysDown();pub=pus=NUMPAGES;
            result=fopen("episode-menu-check.txt","w");if(result){fprintf(result,"original_episode_menu_errors=%d\n",errors);fclose(result);}if(errors)exit(3);
            printf("Episode menu test: entered E%dL%d\n",ud.volume_number+1,ud.level_number+1);
        }
    }
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_TEST_CAMERA")){
        static int placed;long x,y,z,angle,horizon;struct player_struct *p=&ps[0];short sect=p->cursectnum;
        if(!placed&&sscanf(getenv("TUINDUKE_TEST_CAMERA"),"%ld,%ld,%ld,%ld,%ld",&x,&y,&z,&angle,&horizon)==5){
            placed=1;updatesector(x,y,&sect);if(sect<0){fputs("Verification camera outside map\n",stderr);exit(3);}
            p->posx=p->oposx=myx=omyx=x;p->posy=p->oposy=myy=omyy=y;p->posz=p->oposz=myz=omyz=z;p->cursectnum=mycursectnum=sect;
            p->ang=p->oang=myang=omyang=angle&2047;p->horiz=p->ohoriz=myhoriz=omyhoriz=horizon;
            p->look_ang=p->rotscrnang=0;p->newowner=-1;p->over_shoulder_on=0;p->horizoff=p->ohorizoff=myhorizoff=omyhorizoff=0;ud.camerasprite=-1;
            getzsofslope(sect,x,y,&p->truecz,&p->truefz);hittype[p->i].ceilingz=p->truecz;hittype[p->i].floorz=p->truefz;
            setsprite(p->i,x,y,z+(38L<<8));changespritesect(p->i,sect);
        }
    }
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_BENCH_MOVE")){
        static int initialized;static long x,y,z;static short angle,sect;long cx,cy;struct player_struct *p=&ps[0];
        if(!initialized){x=p->posx;y=p->posy;z=p->posz;angle=p->ang;sect=p->cursectnum;initialized=1;}
        cx=x+(sintable[(td_framecount*7)&2047]>>7);cy=y+(sintable[(td_framecount*7+512)&2047]>>7);
        if(inside(cx,cy,sect)){p->posx=p->oposx=myx=omyx=cx;p->posy=p->oposy=myy=omyy=cy;}
        p->ang=p->oang=myang=omyang=(angle+(sintable[(td_framecount*5)&2047]>>8))&2047;
    }
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_TEST_LEDGE_SWEEP")){
        static int started;static long x,y,z;static short angle;struct player_struct *p=&ps[0];long step=min(td_framecount,160L),cx,cy,cz;short sect=p->cursectnum;
        if(!started){x=p->posx;y=p->posy;z=p->posz;angle=p->ang;started=1;}
        cx=x+scale(12519-x,step,160);cy=y+scale(53398-y,step,160);cz=z+scale(-972-z,step,160);updatesector(cx,cy,&sect);
        if(sect>=0){p->posx=p->oposx=myx=omyx=cx;p->posy=p->oposy=myy=omyy=cy;p->posz=p->oposz=myz=omyz=cz;p->cursectnum=mycursectnum=sect;getzsofslope(sect,cx,cy,&p->truecz,&p->truefz);hittype[p->i].ceilingz=p->truecz;hittype[p->i].floorz=p->truefz;}
        p->ang=p->oang=myang=omyang=(angle+(td_framecount>160?(td_framecount-160)*16:0))&2047;
    }
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_BENCH_DOOR")&&ud.level_number==1){
        static int initialized;static long floor;long fraction;
        if(!initialized){floor=sector[7].floorz;initialized=1;}
        fraction=sintable[(td_framecount*16)&2047]+16384;
        sector[7].floorz=sector[7].ceilingz+64+scale(floor-sector[7].ceilingz-64,fraction,32768);
    }
    QueryPerformanceCounter(&td_render_begin);
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_WALK_AUDIT")){static int done;if(!done){done=1;td_verify_monster_walk();}}
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_BLOOD_AUDIT")){static int done;if(!done){done=1;td_blood_verify();}}
    if(td_verifying&&td_verification_ready)td_blood_camera_verify(td_framecount);
    td_blood_combat_verify();td_watch_stage="blood simulation";td_blood_tick();td_wind_tick();td_impact_tick();
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_MODERN_AUDIT")){static int done;if(!done){done=1;td_impact_verify();}}
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_WIND_AUDIT")){static int done;if(!done){done=1;td_wind_verify();}}
    td_watch_stage="security feeds";td_security_update();td_watch_stage="world rendering";
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_TEST_LEDGE_SWEEP")){
        static int original=-1;int bits=(unsigned char)picsiz[815];
        if(original<0){original=bits;printf("Ledge tile 815 initially: %d,%d bits=%u\n",tilesizx[815],tilesizy[815],bits);}
        if(bits!=original){printf("Ledge tile changed: frame=%d bits=%u dims=%d,%d\n",td_framecount,bits,tilesizx[815],tilesizy[815]);original=bits;}
    }
    if(td_verifying&&td_verification_ready)td_saved_door_tick(td_framecount);
    if(td_verifying&&td_verification_ready&&td_framecount>10&&td_previous_frame.QuadPart){
        double interval=(double)(td_render_begin.QuadPart-td_previous_frame.QuadPart)*1000.0/td_frequency.QuadPart;td_frame_intervals+=interval;td_frame_interval_count++;
        if(td_previous_geometry_moving){if(td_moving_count<4096)td_moving_intervals[td_moving_count++]=interval;}
        else if(td_settled_count<4096)td_settled_intervals[td_settled_count++]=interval;
    }
    td_previous_frame=td_render_begin;
}
extern void td_game_main(int argc,char **argv);
void td_record_exit(const char *reason)
{
    FILE *f;SYSTEMTIME time;GetLocalTime(&time);
    printf("Game exit: episode=%ld level=%ld reason=%s\n",(long)ud.volume_number+1,(long)ud.level_number+1,reason?reason:"(none)");
    if(td_verifying||getenv("TUINDUKE_VERIFY"))return;
    f=fopen("native-events.log","a");if(f){fprintf(f,"%04u-%02u-%02u %02u:%02u:%02u pid=%lu episode=%ld level=%ld reason=%s\n",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,GetCurrentProcessId(),(long)ud.volume_number+1,(long)ud.level_number+1,reason?reason:"(none)");fclose(f);}
}
static void td_exit_event(void){td_record_exit("process exit (atexit)");}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR command,int show)
{
    char folder[1024],*slash;
    GetModuleFileName(NULL,folder,sizeof(folder));slash=strrchr(folder,'\\');
    if(slash){*slash=0;SetCurrentDirectory(folder);}
    if(getenv("TUINDUKE_VERIFY")){
        freopen("engine.log","w",stdout);freopen("engine-errors.log","w",stderr);
    }else{
        SYSTEMTIME time;char log[160];GetLocalTime(&time);CreateDirectory("logs",NULL);
        sprintf(log,"logs/player-%04u%02u%02u-%02u%02u%02u-%lu.log",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,GetCurrentProcessId());freopen(log,"w",stdout);
        sprintf(log,"logs/player-%04u%02u%02u-%02u%02u%02u-%lu.errors.log",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,GetCurrentProcessId());freopen(log,"w",stderr);
        atexit(td_exit_event);
    }
    setvbuf(stdout,NULL,_IONBF,0);
    if(!strcmp(command,"--check-player-log")){td_record_exit("logging self-check; no game started");return 0;}
    td_game_main(_argc,_argv);return 0;
}

volatile byte KB_KeyDown[MAXKEYBOARDSCAN];
volatile kb_scancode KB_LastScan;
boolean CONTROL_RudderEnabled,CONTROL_MousePresent=1,CONTROL_JoysPresent[2];
boolean CONTROL_MouseEnabled=1,CONTROL_JoystickEnabled;
byte CONTROL_JoystickPort;
uint32 CONTROL_ButtonState1,CONTROL_ButtonHeldState1,CONTROL_ButtonState2,CONTROL_ButtonHeldState2;
volatile int TS_InInterrupt;

static LONG WINAPI td_exception(EXCEPTION_POINTERS *info)
{
    FILE *f=fopen(td_verifying?"verification-crash.txt":"native-crash.txt","w");
    if(f) { fprintf(f,"Exception %08lx at %p; EIP=%08lx ESP=%08lx\n",
        info->ExceptionRecord->ExceptionCode,info->ExceptionRecord->ExceptionAddress,
        info->ContextRecord->Eip,info->ContextRecord->Esp);
        fprintf(f,"EAX=%08lx EBX=%08lx ECX=%08lx EDX=%08lx ESI=%08lx EDI=%08lx EBP=%08lx\nAccess=%lu Address=%08lx\n",
          info->ContextRecord->Eax,info->ContextRecord->Ebx,info->ContextRecord->Ecx,info->ContextRecord->Edx,
          info->ContextRecord->Esi,info->ContextRecord->Edi,info->ContextRecord->Ebp,
          info->ExceptionRecord->ExceptionInformation[0],info->ExceptionRecord->ExceptionInformation[1]);
        fprintf(f,"ImageBase=%p preferred-map-address=%08lx\n",GetModuleHandle(NULL),
          (unsigned long)info->ExceptionRecord->ExceptionAddress-(unsigned long)GetModuleHandle(NULL)+0x400000UL);
        {MEMORY_BASIC_INFORMATION region;char module[MAX_PATH];
         if(VirtualQuery(info->ExceptionRecord->ExceptionAddress,&region,sizeof(region))&&GetModuleFileName((HMODULE)region.AllocationBase,module,sizeof(module)))
          fprintf(f,"FaultModule=%s module-offset=%08lx\n",module,(unsigned long)info->ExceptionRecord->ExceptionAddress-(unsigned long)region.AllocationBase);
            fprintf(f,"Episode=%ld Level=%ld Camera=%ld,%ld,%ld Sector=%d Wall=%ld\n",(long)ud.volume_number+1,(long)ud.level_number+1,ps[0].posx,ps[0].posy,ps[0].posz,ps[0].cursectnum,td_render_wall);
            fprintf(f,"Angle=%d Frame=%d Tile=%d Shift=%d Size=%d,%d Picsiz=%u Voxels=%d\n",ps[0].ang,td_framecount,globalpicnum,globalshiftval,globalpicnum>=0&&globalpicnum<MAXTILES?tilesizx[globalpicnum]:-1,globalpicnum>=0&&globalpicnum<MAXTILES?tilesizy[globalpicnum]:-1,globalpicnum>=0&&globalpicnum<MAXTILES?(unsigned char)picsiz[globalpicnum]:0,td_voxels_enabled);}
        {unsigned long *stack=(unsigned long *)info->ContextRecord->Esp;int i;for(i=0;i<24;i++)fprintf(f,"stack[%d]=%08lx\n",i,stack[i]);}
        fclose(f);
        if(!td_verifying){SYSTEMTIME time;char path[160];GetLocalTime(&time);
            sprintf(path,"logs/player-%04u%02u%02u-%02u%02u%02u-%lu.crash.txt",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,GetCurrentProcessId());CopyFile("native-crash.txt",path,FALSE);
            td_record_exit("unhandled native exception; see native-crash.txt");
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
static int td_scan(WPARAM vk,LPARAM flags)
{
    switch(vk) {
    case VK_UP:return sc_UpArrow;case VK_DOWN:return sc_DownArrow;
    case VK_LEFT:return sc_LeftArrow;case VK_RIGHT:return sc_RightArrow;
    case VK_INSERT:return sc_Insert;case VK_DELETE:return sc_Delete;
    case VK_HOME:return sc_Home;case VK_END:return sc_End;
    case VK_PRIOR:return sc_PgUp;case VK_NEXT:return sc_PgDn;
    case VK_PAUSE:return sc_Pause;
    case VK_CONTROL:if(flags&(1L<<24))return sc_RightControl;break;
    case VK_MENU:if(flags&(1L<<24))return sc_RightAlt;break;
    }
    return (flags>>16)&127;
}
static void td_capture(int capture)
{
    RECT rect;POINT a,b;
    if(td_verifying)return;
    capture=capture&&td_focused&&td_window!=NULL;
    if(capture==td_mouse_captured)return;
    td_mouse_captured=capture;
    if(capture&&td_focused&&td_window) {
        GetClientRect(td_window,&rect);a.x=rect.left;a.y=rect.top;b.x=rect.right;b.y=rect.bottom;
        ClientToScreen(td_window,&a);ClientToScreen(td_window,&b);
        rect.left=a.x;rect.top=a.y;rect.right=b.x;rect.bottom=b.y;ClipCursor(&rect);
        while(ShowCursor(FALSE)>=0) {}
    } else {ClipCursor(NULL);while(ShowCursor(TRUE)<0) {}}
}
static LRESULT CALLBACK td_proc(HWND hwnd,UINT message,WPARAM wp,LPARAM lp)
{
    switch(message) {
    case WM_CLOSE:gamequit=1;td_capture(0);if(td_running)ShutDown();exit(0);return 0;
    case WM_ACTIVATEAPP:
        td_focused=(wp!=0);KB_ClearKeysDown();td_mouse_x=td_mouse_y=0;td_capture(td_focused);return 0;
    case WM_KEYDOWN:case WM_SYSKEYDOWN:
        /* Keep bake inputs fixed while native messages remain responsive. */
        if(td_light_loading&&(wp==VK_F9||wp==VK_F10||(wp=='L'&&(GetKeyState(VK_CONTROL)&0x8000))))return 0;
        if(wp==VK_F4&&(lp&(1L<<29))){SendMessage(hwnd,WM_CLOSE,0,0);return 0;}
        if(td_console_key((unsigned)wp,(long)lp))return 0;
        if(wp==VK_F8&&(GetKeyState(VK_CONTROL)&0x8000)&&!td_light_loading){
            if(!(lp&(1L<<30))){td_show_fps=td_show_fps==2?1:2;td_perf_reset();td_settings_save();}
            return 0;
        }
        if(wp=='F'&&!td_light_loading&&(ps[0].gm&MODE_GAME)&&!(ps[0].gm&(MODE_MENU|MODE_TYPE))){
            if(!(lp&(1L<<30))){td_flashlight_enabled=!td_flashlight_enabled;td_notify(td_flashlight_enabled?"FLASHLIGHT ON":"FLASHLIGHT OFF");}
            return 0;
        }
        if(wp==VK_RETURN&&(lp&(1L<<29))&&!(lp&(1L<<30))){td_request_display(ScreenWidth,ScreenHeight,!td_fullscreen);return 0;}
        if(wp==VK_F10&&!(lp&(1L<<30))){td_open_options();return 0;}
        if(wp==VK_F9&&!(lp&(1L<<30))){td_toggle_lighting();return 0;}
        if(wp=='L'&&(GetKeyState(VK_CONTROL)&0x8000)&&!(lp&(1L<<30))) {
            td_toggle_lighting();return 0;
        }
        if(wp==VK_F12){td_capture_pending=1;return 0;}
        KB_KeyEvent(td_scan(wp,lp),true);return 0;
    case WM_KEYUP:case WM_SYSKEYUP:KB_KeyEvent(td_scan(wp,lp),false);return 0;
    case WM_CHAR:if(!td_console_char((unsigned)wp))KB_Addch((char)wp);return 0;
    case WM_INPUT: {
        RAWINPUT input;UINT size=sizeof(input);
        if(GetRawInputData((HRAWINPUT)lp,RID_INPUT,&input,&size,sizeof(RAWINPUTHEADER))==(UINT)-1) return 0;
        if(input.header.dwType==RIM_TYPEMOUSE&&td_focused&&td_mouse_captured&&!(ps[0].gm&MODE_MENU)) {
            td_mouse_x+=input.data.mouse.lLastX;td_mouse_y+=input.data.mouse.lLastY;
        }
        return 0;
    }
    case WM_ERASEBKGND:return 1;
    case WM_PAINT: {PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);
        if(!td_gpu_active()&&td_back_dc)BitBlt(dc,0,0,td_back_width,td_back_height,td_back_dc,0,0,SRCCOPY);
        EndPaint(hwnd,&ps);return 0;}
    }
    return DefWindowProc(hwnd,message,wp,lp);
}
void td_console_test_message(unsigned message,unsigned key,long flags)
{
    if(td_verifying&&td_window)SendMessage(td_window,message,key,flags);
}
static void td_flashlight_key_verify(void)
{
    int saved=td_flashlight_enabled,gm=ps[0].gm,loading=td_light_loading,errors=0;FILE *f;
    ps[0].gm=MODE_GAME;td_light_loading=0;KB_ClearKeysDown();
    SendMessage(td_window,WM_KEYDOWN,'F',0);
    if(td_flashlight_enabled==saved||KB_KeyDown[sc_F])errors++;
    SendMessage(td_window,WM_KEYDOWN,'F',1L<<30);
    if(td_flashlight_enabled==saved||KB_KeyDown[sc_F])errors++;
    SendMessage(td_window,WM_KEYUP,'F',0);
    SendMessage(td_window,WM_KEYDOWN,'F',0);
    if(td_flashlight_enabled!=saved||KB_KeyDown[sc_F])errors++;
    SendMessage(td_window,WM_KEYUP,'F',0);
    ps[0].gm=MODE_GAME|MODE_MENU;
    SendMessage(td_window,WM_KEYDOWN,'F',0);SendMessage(td_window,WM_KEYUP,'F',0);
    if(td_flashlight_enabled!=saved)errors++;
    ps[0].gm=MODE_GAME;td_light_loading=1;
    SendMessage(td_window,WM_KEYDOWN,'F',0);SendMessage(td_window,WM_KEYUP,'F',0);
    if(td_flashlight_enabled!=saved)errors++;
    td_flashlight_enabled=saved;ps[0].gm=gm;td_light_loading=loading;KB_ClearKeysDown();
    f=fopen("flashlight-key-check.txt","w");if(f){fprintf(f,"toggle_repeat_menu_loading_errors=%d\n",errors);fclose(f);}
    if(errors)exit(3);
}
static void td_autoload_voxels(void)
{
    STARTUPINFO startup;PROCESS_INFORMATION process;char command[2048];DWORD status,result;
    if(GetFileAttributes("AfterburnVoxelAutoload.exe")==INVALID_FILE_ATTRIBUTES)return;
    memset(&startup,0,sizeof(startup));memset(&process,0,sizeof(process));startup.cb=sizeof(startup);
    startup.dwFlags=STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;
    sprintf(command,"\".\\AfterburnVoxelAutoload.exe\" \"%s\"",getenv("TUINDUKE_GRP"));
    if(!CreateProcess(NULL,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&startup,&process)){printf("Voxel autoload helper could not start: %lu\n",GetLastError());return;}
    status=WaitForSingleObject(process.hProcess,30000);
    if(status==WAIT_TIMEOUT){TerminateProcess(process.hProcess,2);printf("Voxel autoload import timed out; retaining original sprites\n");DeleteFile("autoload/active-voxels.txt");}
    else {GetExitCodeProcess(process.hProcess,&result);printf("Voxel autoload scan: result=%lu\n",result);if(result>1)DeleteFile("autoload/active-voxels.txt");}
    CloseHandle(process.hThread);CloseHandle(process.hProcess);
}
static int td_voxel_offer(int enabled,int available,const char *ini,int answer)
{
    if(!available||GetPrivateProfileInt("Autoload","VoxelPrompted",0,ini))return enabled;
    if(answer<0)answer=MessageBox(NULL,"Voxel pack detected.\n\nEnable voxels?\n\nYou can change this later in F10 > Video and HUD > Voxels.","Afterburn Engine",MB_YESNO|MB_ICONQUESTION|MB_SETFOREGROUND)==IDYES;
    WritePrivateProfileString("Display","Voxels",answer?"1":"0",ini);
    WritePrivateProfileString("Autoload","VoxelPrompted","1",ini);return answer!=0;
}
void td_boot(void)
{
    unsigned char *base=(unsigned char *)GetModuleHandle(NULL);
    IMAGE_DOS_HEADER *dos=(IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS *pe=(IMAGE_NT_HEADERS *)(base+dos->e_lfanew);
    IMAGE_SECTION_HEADER *section=(IMAGE_SECTION_HEADER *)((unsigned char *)&pe->OptionalHeader+pe->FileHeader.SizeOfOptionalHeader);
    DWORD old;int i;FILE *cfg;
    SetUnhandledExceptionFilter(td_exception);
    /* A.ASM patches its own immediate operands. Retain the original drawing
       routines; make only this executable's code sections writable/executable. */
    for(i=0;i<pe->FileHeader.NumberOfSections;i++,section++)
        if(section->Characteristics&(IMAGE_SCN_CNT_CODE|IMAGE_SCN_CNT_INITIALIZED_DATA))
            VirtualProtect(base+section->VirtualAddress,section->Misc.VirtualSize,PAGE_EXECUTE_READWRITE,&old);
    SetProcessDPIAware();QueryPerformanceFrequency(&td_frequency);QueryPerformanceCounter(&td_previous);atexit(td_restore_timer_resolution);
    {HMODULE dwm=LoadLibrary("dwmapi.dll");if(dwm)td_dwm_flush=(void *)GetProcAddress(dwm,"DwmFlush");}
    td_verifying=getenv("TUINDUKE_VERIFY")!=NULL;
    td_test_frames=td_verifying?90:0;
    if(td_verifying&&getenv("TUINDUKE_TEST_FRAMES"))td_test_frames=atoi(getenv("TUINDUKE_TEST_FRAMES"));
    if(td_verifying&&!strcmp(getenv("TUINDUKE_VERIFY"),"lighting"))putenv("TUINDUKE_LIGHT_TEST=1");
    td_lighting_enabled=GetPrivateProfileInt("Lighting","TextureLights",1,".\\TuinDukeEnhanced.ini");
    if(td_verifying&&getenv("TUINDUKE_TEST_LIGHTS"))td_lighting_enabled=atoi(getenv("TUINDUKE_TEST_LIGHTS"))!=0;
    if(td_verifying&&getenv("TUINDUKE_TEST_FLASHLIGHT"))td_flashlight_enabled=atoi(getenv("TUINDUKE_TEST_FLASHLIGHT"))!=0;
    atexit((void (*)(void))MUSIC_Shutdown);atexit((void (*)(void))FX_Shutdown);
    if(!getenv("TUINDUKE_GRP")) {
        strcpy(td_grp_environment,"TUINDUKE_GRP=");
        GetPrivateProfileString("Data","GRP","",td_grp_environment+13,sizeof(td_grp_environment)-13,".\\TuinDukeEnhanced.ini");
        if(td_grp_environment[13])putenv(td_grp_environment);
    }
    if(!getenv("TUINDUKE_GRP")) {fprintf(stderr,"TUINDUKE_GRP must point to your Duke Nukem 3D archive.\n");exit(1);}
    td_autoload_voxels();
    cfg=fopen("duke3d.cfg","r");
    if(cfg) fclose(cfg);
    else {
        cfg=fopen("duke3d.cfg","w");
        if(cfg) {fputs("[Screen Setup]\nScreenMode=1\nScreenWidth=640\nScreenHeight=400\nScreenSize=8\nShadows=1\nDetail=1\nTilt=1\nMessages=1\n"
            "[Sound Setup]\nFXDevice=4\nMusicDevice=4\nSoundToggle=1\nMusicToggle=1\nFXVolume=192\nMusicVolume=128\n"
            "[Controls]\nControllerType=1\nMouseSensitivity=8\nMouseAiming=0\nAimingFlag=1\nGameMouseAiming=1\n"
            "[Misc]\nRunMode=1\nCrosshairs=1\n[Comm Setup]\nPlayerName=\"Duke\"\nRTSName=\"DUKE.RTS\"\n",cfg);fclose(cfg);}
    }
}
void td_configure(void)
{
    ScreenMode=1;td_settings_load();
    if(!td_verifying)td_voxels_enabled=td_voxel_offer(td_voxels_enabled,td_voxels_available(),".\\TuinDukeEnhanced.ini",-1);
    if(td_verifying&&getenv("TUINDUKE_AUTOLOAD_AUDIT")){
        const char *test_ini=".\\autoload-prompt-check.ini";int errors=0;FILE *check;
        DeleteFile(test_ini);
        if(td_voxel_offer(0,0,test_ini,1)!=0||GetPrivateProfileInt("Autoload","VoxelPrompted",0,test_ini))errors++;
        if(td_voxel_offer(0,1,test_ini,1)!=1||GetPrivateProfileInt("Display","Voxels",0,test_ini)!=1)errors++;
        if(td_voxel_offer(1,1,test_ini,0)!=1)errors++;
        DeleteFile(test_ini);
        if(td_voxel_offer(1,1,test_ini,0)!=0||GetPrivateProfileInt("Display","Voxels",1,test_ini)!=0)errors++;
        if(td_voxel_offer(0,1,test_ini,1)!=0)errors++;
        DeleteFile(test_ini);check=fopen("autoload-prompt-check.txt","w");if(check){fprintf(check,"no_pack_no_prompt=1\nyes_remembered=1\nno_remembered=1\nrepeat_prompt_suppressed=1\nerrors=%d\n",errors);fclose(check);}if(errors)exit(3);
    }
    if(td_verifying){
        int look=td_mouse_look,sens=td_mouse_sensitivity,vertical=td_mouse_vertical,invert=td_mouse_invert,errors=0;long x,y,a,b;FILE *f;
        td_mouse_look=1;td_mouse_invert=0;td_mouse_sensitivity=td_mouse_vertical=8;td_mouse_axes(10,10,&x,&y);
        td_mouse_sensitivity=td_mouse_vertical=16;td_mouse_axes(10,10,&a,&b);if(a!=x*2||b!=y*2)errors++;
        td_mouse_invert=1;td_mouse_axes(10,10,&a,&b);if(b!=-y*2)errors++;
        td_mouse_look=0;td_mouse_axes(10,10,&a,&b);if(a!=x*2||b!=0)errors++;
        td_mouse_look=look;td_mouse_sensitivity=sens;td_mouse_vertical=vertical;td_mouse_invert=invert;
        f=fopen("mouse-options-check.txt","w");if(f){fprintf(f,"sensitivity_invert_disable_errors=%d\n",errors);fclose(f);}if(errors)exit(2);
    }
    /* Migrate the first silent prototype. Subsequent volume/toggle choices
       remain the original game's saved settings. */
    if(FXDevice==NumSoundCards){FXDevice=GenMidi;SoundToggle=1;WritePrivateProfileString("Sound Setup","FXDevice","4",".\\duke3d.cfg");WritePrivateProfileString("Sound Setup","SoundToggle","1",".\\duke3d.cfg");}
    if(MusicDevice==NumSoundCards){MusicDevice=GenMidi;MusicToggle=1;WritePrivateProfileString("Sound Setup","MusicDevice","4",".\\duke3d.cfg");WritePrivateProfileString("Sound Setup","MusicToggle","1",".\\duke3d.cfg");}
    NumVoices=64;NumChannels=2;NumBits=16;MixRate=44100;
    CONTROL_ClearAssignments();
    CONTROL_MapKey(gamefunc_Move_Forward,sc_W,sc_UpArrow);
    CONTROL_MapKey(gamefunc_Move_Backward,sc_S,sc_DownArrow);
    CONTROL_MapKey(gamefunc_Strafe_Left,sc_A,sc_Comma);
    CONTROL_MapKey(gamefunc_Strafe_Right,sc_D,sc_Period);
    CONTROL_MapKey(gamefunc_Turn_Left,sc_LeftArrow,sc_None);
    CONTROL_MapKey(gamefunc_Turn_Right,sc_RightArrow,sc_None);
    CONTROL_MapKey(gamefunc_Open,sc_E,sc_None);
    CONTROL_MapKey(gamefunc_Jump,sc_Space,sc_None);
    CONTROL_MapKey(gamefunc_Crouch,sc_LeftControl,sc_C);
    CONTROL_MapKey(gamefunc_Run,sc_LeftShift,sc_RightShift);
    CONTROL_MapKey(gamefunc_Map,sc_Tab,sc_None);
    CONTROL_MapKey(gamefunc_Inventory,sc_Return,sc_None);
    CONTROL_MapKey(gamefunc_Quick_Kick,sc_Q,sc_None);
    CONTROL_MapKey(gamefunc_Jetpack,sc_J,sc_None);
    CONTROL_MapKey(gamefunc_NightVision,sc_N,sc_None);
    CONTROL_MapKey(gamefunc_MedKit,sc_M,sc_None);
    CONTROL_MapKey(gamefunc_Holo_Duke,sc_H,sc_None);
    CONTROL_MapKey(gamefunc_Inventory_Left,sc_OpenBracket,sc_None);
    CONTROL_MapKey(gamefunc_Inventory_Right,sc_CloseBracket,sc_None);
    for(td_running=0;td_running<10;td_running++) CONTROL_MapKey(gamefunc_Weapon_1+td_running,td_running==9?sc_0:sc_1+td_running,sc_None);
    CONTROL_MapButton(gamefunc_Fire,0,false);CONTROL_MapButton(gamefunc_Open,1,false);
    td_running=1;MouseAiming=0;myaimmode=1;ps[0].aim_mode=1;ud.crosshair=1;
    ud.warp_on=1;ud.m_volume_number=0;ud.m_level_number=0;ud.m_player_skill=2;
    if(td_verifying&&getenv("TUINDUKE_TEST_SCENE")&&(!strcmp(getenv("TUINDUKE_TEST_SCENE"),"bookstore")||!strcmp(getenv("TUINDUKE_TEST_SCENE"),"redlight")))ud.m_level_number=1;
    if(td_verifying&&getenv("TUINDUKE_TEST_EPISODE"))ud.m_volume_number=max(0,min(3,atoi(getenv("TUINDUKE_TEST_EPISODE"))-1));
    if(td_verifying&&getenv("TUINDUKE_TEST_LEVEL"))ud.m_level_number=max(0,min(10,atoi(getenv("TUINDUKE_TEST_LEVEL"))-1));
}
int setvmode(long mode) {return 0;}
int koutp(long port,long value) {return 0;}
int koutpw(long port,long value) {return 0;}
int kinp(long port) {return 0;}
int limitrate(void) {return 0;}
int int5(void) {return 0;}
int setupmouse(void) {return 1;}
int readmousexy(short *x,short *y) {*x=*y=0;return 0;}
int readmousebstatus(short *buttons) {*buttons=0;return 0;}

static void td_apply_window_mode(void)
{
    MONITORINFO monitor;RECT r;long w,h;DWORD style;
    if(!td_window||td_verifying)return;
    td_capture(0);monitor.cbSize=sizeof(monitor);
    GetMonitorInfo(MonitorFromWindow(td_window,MONITOR_DEFAULTTONEAREST),&monitor);
    if(td_fullscreen){r=monitor.rcMonitor;style=WS_POPUP|WS_VISIBLE;}
    else {
        w=min(xres,monitor.rcWork.right-monitor.rcWork.left-80);
        h=(xres==640&&yres==400)?w*3/4:w*yres/xres;
        if(h>monitor.rcWork.bottom-monitor.rcWork.top-100){h=monitor.rcWork.bottom-monitor.rcWork.top-100;w=(xres==640&&yres==400)?h*4/3:h*xres/yres;}
        r.left=r.top=0;r.right=w;r.bottom=h;style=WS_OVERLAPPEDWINDOW|WS_VISIBLE;AdjustWindowRect(&r,style,FALSE);
        w=r.right-r.left;h=r.bottom-r.top;
        r.left=monitor.rcWork.left+(monitor.rcWork.right-monitor.rcWork.left-w)/2;
        r.top=monitor.rcWork.top+(monitor.rcWork.bottom-monitor.rcWork.top-h)/2;r.right=r.left+w;r.bottom=r.top+h;
    }
    SetWindowLong(td_window,GWL_STYLE,style);
    SetWindowPos(td_window,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED|SWP_SHOWWINDOW);
}
void td_request_display(long width,long height,int full)
{
    if(width<320||width>MAXXDIM||height<200||height>MAXYDIM)return;
    td_pending_width=width;td_pending_height=height;td_pending_full=full;td_pending_display=1;
}
int td_display_confirmation(void)
{
    long remaining;
    if(!td_confirm_until)return 0;
    remaining=(long)(td_confirm_until-GetTickCount());
    if(remaining<=0){td_revert_display();return 0;}
    return (remaining+999)/1000;
}
void td_keep_display(void){td_confirm_until=0;td_settings_save();td_notify("DISPLAY SETTINGS SAVED");}
void td_revert_display(void)
{
    if(!td_confirm_until)return;
    td_confirm_until=0;td_reverting=1;td_request_display(td_old_width,td_old_height,td_old_full);
}
void td_video_update(void)
{
    long w,h;int full,reverting;
    td_display_confirmation();if(!td_pending_display)return;
    w=td_pending_width;h=td_pending_height;full=td_pending_full;reverting=td_reverting;
    td_pending_display=td_reverting=0;
    if(!reverting){td_old_width=ScreenWidth;td_old_height=ScreenHeight;td_old_full=td_fullscreen;}
    td_fullscreen=full;
    if(setgamemode(1,w,h)<0){td_fullscreen=td_old_full;td_notify("DISPLAY CHANGE FAILED");return;}
    ScreenWidth=w;ScreenHeight=h;td_apply_window_mode();vscrn();pub=pus=NUMPAGES;
    if(!reverting&&!td_verifying){td_confirm_until=GetTickCount()+15000;td_open_options();}
    else {td_confirm_until=0;td_settings_save();}
}
void td_widescreen_aspect(void)
{
    if(xdim==640&&ydim==400)return;
    setaspect(scale(65536,xdim*3,ydim*4),78643);
}
long td_view_range(void){return (xdim==640&&ydim==400)?65536:scale(65536,xdim*3,ydim*4);}
long td_ui_width(long width){if(xdim==640&&ydim==400)return width;return scale(width,ydim*4,xdim*3);}
long td_ui_scale(long width){if(xdim==640&&ydim==400)return scale(width,yxaspect,320);return scale(width,ydim<<16,xdim*200);}
void td_hud_gutters(void)
{
    long y,left=(xdim-td_ui_width(xdim))/2;
    if(left<=0||!frameplace)return;
    for(y=windowy2+1;y<ydim;y++){
        memset((void *)(frameplace+y*bytesperline),0,left);
        memset((void *)(frameplace+y*bytesperline+xdim-left),0,left);
    }
}

int setvesa(long width,long height)
{
    WNDCLASS wc;RECT rect;RAWINPUTDEVICE raw;
    bytesperline=width;xres=width;yres=height;maxpages=1;
    if(!td_window&&(!td_verifying||(getenv("TUINDUKE_TEST_GPU")&&atoi(getenv("TUINDUKE_TEST_GPU"))))) {
        memset(&wc,0,sizeof(wc));wc.lpfnWndProc=td_proc;wc.hInstance=GetModuleHandle(NULL);
        wc.lpszClassName="TuinDukeOriginal";wc.style=CS_OWNDC;wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.hIcon=LoadIcon(GetModuleHandle(NULL),MAKEINTRESOURCE(1));RegisterClass(&wc);
        rect.left=rect.top=0;rect.right=min(width,1280);rect.bottom=min(height,800);AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
        td_window=CreateWindow(wc.lpszClassName,"TuinDuke Enhanced - Afterburn Engine",WS_OVERLAPPEDWINDOW|(td_verifying?0:WS_VISIBLE),
            CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,NULL,NULL,wc.hInstance,NULL);
        raw.usUsagePage=1;raw.usUsage=2;raw.dwFlags=0;raw.hwndTarget=td_window;
        RegisterRawInputDevices(&raw,1,sizeof(raw));td_capture(1);
    }
    if(td_bitmap)free(td_bitmap);td_bitmap=calloc(1,sizeof(BITMAPINFOHEADER)+256*sizeof(RGBQUAD));
    td_bitmap->bmiHeader.biSize=sizeof(BITMAPINFOHEADER);td_bitmap->bmiHeader.biWidth=width;
    td_bitmap->bmiHeader.biHeight=-height;td_bitmap->bmiHeader.biPlanes=1;td_bitmap->bmiHeader.biBitCount=8;
    td_bitmap->bmiHeader.biCompression=BI_RGB;td_bitmap->bmiHeader.biClrUsed=256;
    td_apply_window_mode();
    if(td_window)td_gpu_attach(td_window);
    fprintf(stdout,"Native video %ld x %ld framebuffer=%08lx\n",width,height,frameplace);
    return td_window||td_verifying?0:-1;
}
int uninitvesa(void) {td_capture(0);return 0;}
int setactivepage(long page) {return 0;}
int setvisualpage(long page) {td_present();return 0;}
int getvalidvesamodes(void) {
    validmodecnt=3;validmodexdim[0]=640;validmodeydim[0]=400;validmodexdim[1]=800;validmodeydim[1]=600;
    validmodexdim[2]=1280;validmodeydim[2]=720;return 0;
}
int VBE_setPalette(long start,long count,char *colors) {
    memcpy(td_palette+start*4,colors,count*4);return 1;
}
int VBE_getPalette(long start,long count,char *colors) {memcpy(colors,td_palette+start*4,count*4);return 1;}
void td_present(void)
{
    HDC dc;RECT rect;int i,dw,dh,dx,dy;double aspect;FILE *f;BITMAPFILEHEADER header;
    BITMAPINFO rgb_info;unsigned long *rgb=NULL;int gpu=0,effects;
    LARGE_INTEGER render_end,post_end;
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_TEST_GPU_RESIZE")){
        if(td_framecount==2)td_request_display(960,540,0);
        if(td_framecount==4)td_request_display(1280,720,0);
    }
    td_video_update();
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_TEST_GPU_FILTER_CYCLE")){
        if(td_framecount==2)td_xbrz=2;
        if(td_framecount==3)td_xbrz=3;
        if(td_framecount==4)td_xbrz=4;
        if(td_framecount==5)td_xbrz=1;
        if(td_framecount==6)td_xbrz=0;
    }
    if(!frameplace||!td_bitmap)return;
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_FLASHLIGHT_AUDIT")){
        static int checked;if(!checked){checked=1;td_flashlight_key_verify();}
    }
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_CONSOLE_AUDIT")){
        static int checked;if(!checked){checked=1;td_console_verify();td_console_draw();}
    }
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_VIDEO_AUDIT")){
        static int checked;if(!checked){checked=1;td_verify_video_options();}
    }
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_TEST_OPTIONS_PAGE"))td_options_preview(atoi(getenv("TUINDUKE_TEST_OPTIONS_PAGE")));
    if(td_window){td_capture(!(ps[0].gm&MODE_MENU));if(ps[0].gm&MODE_MENU)td_mouse_x=td_mouse_y=0;}
    for(i=0;i<256;i++) {
        td_bitmap->bmiColors[i].rgbBlue=(unsigned char)td_palette[i*4]*4;
        td_bitmap->bmiColors[i].rgbGreen=(unsigned char)td_palette[i*4+1]*4;
        td_bitmap->bmiColors[i].rgbRed=(unsigned char)td_palette[i*4+2]*4;
    }
    QueryPerformanceCounter(&render_end);
    effects=(ps[0].gm&MODE_GAME)&&!(ps[0].gm&MODE_MENU)&&!td_light_loading;
    if(td_window&&td_gpu_active()) {
        GetClientRect(td_window,&rect);if(td_verifying){rect.right=xres;rect.bottom=yres;}
        aspect=(xres==640&&yres==400)?4.0/3.0:(double)xres/yres;
        dw=rect.right;dh=(int)(dw/aspect+0.5);if(dh>rect.bottom){dh=rect.bottom;dw=(int)(dh*aspect+0.5);}
        dx=(rect.right-dw)/2;dy=(rect.bottom-dh)/2;
        gpu=td_gpu_frame((unsigned char *)frameplace,td_palette,xres,yres,td_compact_hud?scale(yres,178,200)-1:windowy2,effects,rect.right,rect.bottom,dx,dy,dw,dh);
    }
    if(!gpu)rgb=td_process_frame((unsigned char *)frameplace,td_palette,xres,yres,td_compact_hud?scale(yres,178,200)-1:windowy2,effects);
    QueryPerformanceCounter(&post_end);
    if(td_verifying)td_previous_geometry_moving=td_light_geometry_moving();
    if(td_verifying&&td_verification_ready&&td_framecount>10&&td_render_begin.QuadPart){
        td_profile_frames++;
        td_profile_render+=(double)(render_end.QuadPart-td_render_begin.QuadPart)*1000.0/td_frequency.QuadPart;
        td_profile_post+=(double)(post_end.QuadPart-render_end.QuadPart)*1000.0/td_frequency.QuadPart;
    }
    memset(&rgb_info,0,sizeof(rgb_info));rgb_info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    rgb_info.bmiHeader.biWidth=xres;rgb_info.bmiHeader.biHeight=-yres;
    rgb_info.bmiHeader.biPlanes=1;rgb_info.bmiHeader.biBitCount=32;rgb_info.bmiHeader.biCompression=BI_RGB;
    if(td_window&&!gpu) {
        dc=GetDC(td_window);GetClientRect(td_window,&rect);
        if(!td_back_dc)td_back_dc=CreateCompatibleDC(dc);
        if(td_back_width!=rect.right||td_back_height!=rect.bottom) {
            if(td_back_bitmap){SelectObject(td_back_dc,td_back_original);DeleteObject(td_back_bitmap);}
            td_back_width=max(1,rect.right);td_back_height=max(1,rect.bottom);
            td_back_bitmap=CreateCompatibleBitmap(dc,td_back_width,td_back_height);
            td_back_original=SelectObject(td_back_dc,td_back_bitmap);
        }
        SetStretchBltMode(td_back_dc,COLORONCOLOR);
        aspect=(xres==640&&yres==400)?4.0/3.0:(double)xres/yres;
        dw=rect.right;dh=(int)(dw/aspect+0.5);if(dh>rect.bottom){dh=rect.bottom;dw=(int)(dh*aspect+0.5);}
        dx=(rect.right-dw)/2;dy=(rect.bottom-dh)/2;
        /* Compose bars and the complete frame off screen. Never expose a black
           clear between frames, which caused the visible fullscreen flicker. */
        PatBlt(td_back_dc,0,0,rect.right,rect.bottom,BLACKNESS);
        StretchDIBits(td_back_dc,dx,dy,dw,dh,0,0,xres,yres,rgb?(void *)rgb:(void *)frameplace,rgb?&rgb_info:td_bitmap,DIB_RGB_COLORS,SRCCOPY);
        BitBlt(dc,0,0,rect.right,rect.bottom,td_back_dc,0,0,SRCCOPY);ReleaseDC(td_window,dc);
        if(td_vsync&&td_dwm_flush&&td_focused&&!td_verifying)td_dwm_flush();
    }
    if(td_perf_enabled()&&td_render_begin.QuadPart){LARGE_INTEGER finished;QueryPerformanceCounter(&finished);td_perf_finish((double)(render_end.QuadPart-td_render_begin.QuadPart)*1000.0/td_frequency.QuadPart,(double)(finished.QuadPart-render_end.QuadPart)*1000.0/td_frequency.QuadPart);}
    if(ps[0].gm&MODE_GAME)td_framecount++;
    if(td_verifying&&td_verification_ready&&getenv("TUINDUKE_TEST_FRAME_HASH")){
        static FILE *hashes;unsigned long hash=2166136261UL;long offset;
        if(!hashes)hashes=fopen("frame-hashes.txt","w");
        for(offset=0;offset<xres*yres;offset++)hash=(hash^((unsigned char *)frameplace)[offset])*16777619UL;
        if(hashes){fprintf(hashes,"%d %08lx\n",td_framecount,hash);fflush(hashes);}
    }
    if(td_capture_pending||(td_test_frames&&td_framecount>=td_test_frames)) {
        if(gpu)rgb=td_gpu_readback();
        f=fopen("original-engine-frame.bmp","wb");
        if(f) {memset(&header,0,sizeof(header));header.bfType=0x4d42;header.bfOffBits=sizeof(header)+sizeof(BITMAPINFOHEADER)+1024;
            header.bfSize=header.bfOffBits+xres*yres;fwrite(&header,sizeof(header),1,f);
            fwrite(td_bitmap,sizeof(BITMAPINFOHEADER)+1024,1,f);fwrite((void *)frameplace,xres*yres,1,f);fclose(f);}
        if(rgb){f=fopen("presented-frame.bmp","wb");if(f){header.bfOffBits=sizeof(header)+sizeof(BITMAPINFOHEADER);header.bfSize=header.bfOffBits+xres*yres*4;
            fwrite(&header,sizeof(header),1,f);fwrite(&rgb_info.bmiHeader,sizeof(BITMAPINFOHEADER),1,f);fwrite(rgb,xres*yres*4,1,f);fclose(f);}}
        td_light_batch_report();
        td_voxels_report();
        td_security_report();
        td_blood_report();
        td_wind_report();td_impact_report();
        if(td_perf_enabled())td_perf_dump();
        {int section;for(section=0;section<13;section++)printf("Render section %d: calls=%lu ms_per_frame=%.4f\n",section,td_scope_count[section],(double)td_scope_elapsed[section]*1000.0/td_frequency.QuadPart/max(1L,td_profile_frames));}
        printf("Slope lookup bounds: min=%ld max=%ld formerly_outside_2048=%ld\n",td_slope_min,td_slope_max,td_slope_old_overflows);
        f=fopen("playable-smoke.txt","w");if(f){fprintf(f,"Presented %d original engine frames; mode %ld x %ld; player mode %ld\n",td_framecount,xres,yres,(long)ps[0].gm);
            if(td_profile_frames)fprintf(f,"profile_frames=%ld\nrender_ms=%.4f\npresentation_ms=%.4f\n",td_profile_frames,td_profile_render/td_profile_frames,td_profile_post/td_profile_frames);
            if(td_frame_interval_count)fprintf(f,"frame_interval_ms=%.4f\n",td_frame_intervals/td_frame_interval_count);
            td_interval_report(f,"moving_geometry",td_moving_intervals,td_moving_count);td_interval_report(f,"settled_geometry",td_settled_intervals,td_settled_count);
            fprintf(f,"transient_lights=%d\n",td_transient_count());
            fprintf(f,"gpu_presentation=%d\n",gpu);
            fprintf(f,"episode=%ld\nlevel=%ld\n",(long)ud.volume_number+1,(long)ud.level_number+1);
            {extern unsigned long td_color_cache_hits,td_color_cache_misses;fprintf(f,"color_cache_hits=%lu\ncolor_cache_misses=%lu\n",td_color_cache_hits,td_color_cache_misses);}
            fprintf(f,"art_filter_uses=%lu\nart_filter_misses=%lu\n",td_texture_uses,td_texture_misses);
            fprintf(f,"art_cache_bytes=%lu\nart_cache_peak=%lu\nart_cache_evictions=%lu\nart_clock_resets=%lu\n",td_texture_bytes,td_texture_peak,td_texture_evictions,td_texture_clock_resets);
            {extern unsigned long td_visibility_hits,td_visibility_misses;fprintf(f,"visibility_cache_hits=%lu\nvisibility_cache_misses=%lu\n",td_visibility_hits,td_visibility_misses);}
            {extern unsigned long td_field_hits,td_field_misses;fprintf(f,"light_field_hits=%lu\nlight_field_misses=%lu\n",td_field_hits,td_field_misses);}
            {extern long globalposx,globalposy,globalposz;extern short globalang;fprintf(f,"camera=%ld,%ld,%ld angle=%d\n",globalposx,globalposy,globalposz,globalang);}
            fprintf(f,"texture_lights=%d\ncontrol_updates=%ld\nstart_x=%ld\nstart_y=%ld\nend_x=%ld\nend_y=%ld\nstart_ammo=%d\nend_ammo=%d\n",
                td_lighting_enabled,td_verify_controls,td_verify_start_x,td_verify_start_y,ps[0].posx,ps[0].posy,td_verify_start_ammo,ps[0].ammo_amount[PISTOL_WEAPON]);fclose(f);}
        td_capture_pending=0;
        if(td_test_frames){td_capture(0);exit(0);}
    }
    if(!td_verifying||getenv("TUINDUKE_TEST_PACING")){
        static LARGE_INTEGER previous;LARGE_INTEGER now;LONGLONG remaining;DWORD delay;LONGLONG deadline;
        if(td_fps_limit>0&&!td_timer_resolution){if(timeBeginPeriod(1)==TIMERR_NOERROR)td_timer_resolution=1;}
        if(!td_fps_limit)td_restore_timer_resolution();
        QueryPerformanceCounter(&now);
        if(td_fps_limit>0&&previous.QuadPart&&td_focused){
            deadline=previous.QuadPart+td_frequency.QuadPart/td_fps_limit;
            for(;;){remaining=deadline-now.QuadPart;if(remaining<=0)break;
                delay=(DWORD)(remaining*1000/td_frequency.QuadPart);if(delay>1)Sleep(delay-1);else if(remaining>td_frequency.QuadPart/5000)SwitchToThread();QueryPerformanceCounter(&now);
            }
            previous.QuadPart=now.QuadPart-deadline>td_frequency.QuadPart/td_fps_limit?now.QuadPart:deadline;
        }else previous=now;
        if(!td_focused)Sleep(20);
    }
}
void td_loading_messages(void)
{
    MSG msg;while(PeekMessage(&msg,NULL,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessage(&msg);}
    td_mouse_x=td_mouse_y=0;td_audio_pump();td_music_pump();QueryPerformanceCounter(&td_previous);td_tick_credit=0;
}
void td_pump(void)
{
    MSG msg;LARGE_INTEGER now;LONGLONG elapsed;long ticks;
    if(td_pumping)return;
    QueryPerformanceCounter(&now);elapsed=now.QuadPart-td_previous.QuadPart;
    /* Build polls once per sprite column as well as during world drawing.
       Service Windows/audio at most every half millisecond, accumulating the
       exact elapsed time for the integer 120 Hz clock on the next service. */
    if(elapsed>=0&&elapsed<td_frequency.QuadPart/2000)return;
    td_pumping=1;
    while(PeekMessage(&msg,NULL,0,0,PM_REMOVE)) {TranslateMessage(&msg);DispatchMessage(&msg);}
    QueryPerformanceCounter(&now);elapsed=now.QuadPart-td_previous.QuadPart;td_previous=now;
    td_watch_stage="audio completions";td_audio_pump();td_watch_stage="music pump";td_music_pump();td_progress=GetTickCount();td_watch_stage="game simulation / drawing";
    if(td_timer.active&&!td_console_open&&!(td_verifying&&td_verification_ready&&getenv("TUINDUKE_LIGHT_TEST"))) {
        ticks=td_timer_due(elapsed);
        while(ticks-->0&&td_timer.active)td_timer.TaskService(&td_timer);
    }
    td_pumping=0;
}
/* Dispatch native audio completions/window messages during original DOS waits. */
void td_wait_tick(void){td_pump();Sleep(1);}
task *TS_ScheduleTask(void (*fn)(task *),int rate,int priority,void *data) {
    td_timer.TaskService=fn;td_timer.rate=rate;td_timer.data=data;td_timer.active=0;return &td_timer;
}
void TS_Dispatch(void) {td_timer.active=1;QueryPerformanceCounter(&td_previous);}
int TS_Terminate(task *t) {t->active=0;return 0;}
void TS_Shutdown(void) {td_timer.active=0;}
void TS_SetTaskRate(task *t,int rate) {t->rate=rate;}
void TS_UnlockMemory(void) {}
int TS_LockMemory(void) {return 0;}

void KB_KeyEvent(int scan,boolean pressed) {if(scan<0||scan>=128)return;KB_KeyDown[scan]=pressed;if(pressed)KB_LastScan=scan;}
boolean KB_KeyWaiting(void) {td_pump();return td_keyread!=td_keywrite;}
char KB_Getch(void) {td_pump();if(td_keyread==td_keywrite)return 0;return td_keyqueue[(td_keyread++)&255];}
void KB_Addch(char ch) {if(td_keywrite-td_keyread<255)td_keyqueue[(td_keywrite++)&255]=ch;}
void KB_FlushKeyboardQueue(void) {td_keyread=td_keywrite;}
void KB_ClearKeysDown(void) {memset((void *)KB_KeyDown,0,sizeof(KB_KeyDown));KB_LastScan=sc_None;}
char *KB_ScanCodeToString(kb_scancode scan) {static char name[32];sprintf(name,"Scan%d",scan);return name;}
kb_scancode KB_StringToScanCode(char *name) {return sc_None;}
void KB_TurnKeypadOn(void) {}
void KB_TurnKeypadOff(void) {}
boolean KB_KeypadActive(void) {return 1;}
void KB_Startup(void) {KB_ClearKeysDown();}
void KB_Shutdown(void) {td_capture(0);}

void CONTROL_MapKey(int32 fn,kb_scancode a,kb_scancode b) {if(fn>=0&&fn<64){td_keys[fn][0]=a;td_keys[fn][1]=b;}}
void CONTROL_MapButton(int32 fn,int32 button,boolean twice) {if(button>=0&&button<8)td_buttons[button]=fn;}
void CONTROL_DefineFlag(int32 fn,boolean toggle) {}
boolean CONTROL_FlagActive(int32 fn) {return BUTTON(fn);}
void CONTROL_ClearAssignments(void) {memset(td_keys,0,sizeof(td_keys));memset(td_buttons,255,sizeof(td_buttons));}
void CONTROL_GetInput(ControlInfo *info) {
    int i,active;td_pump();memset(info,0,sizeof(*info));
    CONTROL_ButtonHeldState1=CONTROL_ButtonState1;CONTROL_ButtonHeldState2=CONTROL_ButtonState2;
    CONTROL_ButtonState1=CONTROL_ButtonState2=0;
    if(!td_focused||td_console_open)return;
    for(i=0;i<64;i++) {
        active=(td_keys[i][0]&&KB_KeyDown[td_keys[i][0]])||(td_keys[i][1]&&KB_KeyDown[td_keys[i][1]]);
        if(td_buttons[0]==i&&(GetAsyncKeyState(VK_LBUTTON)&0x8000))active=1;
        if(td_buttons[1]==i&&(GetAsyncKeyState(VK_RBUTTON)&0x8000))active=1;
        if(active){if(i<32)CONTROL_ButtonState1|=1UL<<i;else CONTROL_ButtonState2|=1UL<<(i-32);}
    }
    if(td_verifying&&td_verification_ready&&!getenv("TUINDUKE_LIGHT_TEST")&&!getenv("TUINDUKE_BENCH_IDLE")) {
        if(td_verify_start_ammo<0) {
            td_verify_start_x=ps[0].posx;td_verify_start_y=ps[0].posy;td_verify_start_ammo=ps[0].ammo_amount[PISTOL_WEAPON];td_verify_tick=totalclock;
        }
        td_verify_controls++;
        if(getenv("TUINDUKE_BENCH_WALK")){
            long phase=(totalclock-td_verify_tick)%480;
            CONTROL_ButtonState1|=1UL<<(phase<240?gamefunc_Move_Forward:gamefunc_Move_Backward);
            if(phase>=180&&phase<240)CONTROL_ButtonState1|=1UL<<gamefunc_Turn_Right;
        }else{
            if(totalclock-td_verify_tick<60)CONTROL_ButtonState1|=1UL<<gamefunc_Move_Backward;
            if(totalclock-td_verify_tick>70&&totalclock-td_verify_tick<330)CONTROL_ButtonState1|=1UL<<gamefunc_Fire;
        }
    }
    td_mouse_axes(td_mouse_x,td_mouse_y,&info->dyaw,&info->dz);
    td_mouse_x=td_mouse_y=0;
}
void td_mouse_axes(long dx,long dy,long *turn,long *look)
{
    *turn=dx*td_mouse_sensitivity*12;
    *look=td_mouse_look?dy*td_mouse_vertical*24*(td_mouse_invert?-1:1):0;
}
void CONTROL_GetUserInput(UserInput *info) {
    td_pump();info->button0=KB_KeyDown[sc_Return];info->button1=KB_KeyDown[sc_Escape];info->dir=dir_None;
    if(KB_KeyDown[sc_UpArrow]||KB_KeyDown[sc_kpad_8])info->dir=dir_North;
    if(KB_KeyDown[sc_DownArrow]||KB_KeyDown[sc_kpad_2])info->dir=dir_South;
    if(KB_KeyDown[sc_LeftArrow]||KB_KeyDown[sc_kpad_4])info->dir=dir_West;
    if(KB_KeyDown[sc_RightArrow]||KB_KeyDown[sc_kpad_6])info->dir=dir_East;
}
void CONTROL_ClearButton(int32 fn) {if(fn<32)CONTROL_ButtonState1&=~(1UL<<fn);else CONTROL_ButtonState2&=~(1UL<<(fn-32));}
void CONTROL_ClearUserInput(UserInput *info) {KB_ClearKeysDown();}
void CONTROL_WaitRelease(void) {KB_ClearKeysDown();}
void CONTROL_Ack(void) {while(!KB_KeyWaiting())td_pump();KB_FlushKeyboardQueue();}
void CONTROL_CenterJoystick(void (*a)(void),void (*b)(void),void (*c)(void),void (*d)(void),void (*e)(void)) {}
int32 CONTROL_GetMouseSensitivity(void) {return td_sensitivity;}
void CONTROL_SetMouseSensitivity(int32 value) {td_sensitivity=max(1,min(value,32));}
void CONTROL_Startup(controltype type,int32 (*timefn)(void),int32 rate) {}
void CONTROL_Shutdown(void) {td_capture(0);}
void CONTROL_MapAnalogAxis(int32 axis,int32 fn) {}
void CONTROL_MapDigitalAxis(int32 axis,int32 fn,int32 dir) {}
void CONTROL_SetAnalogAxisScale(int32 axis,int32 scale) {}
void CONTROL_PrintAxes(void) {}
boolean MOUSE_Init(void) {return true;}
void MOUSE_Shutdown(void) {}
void MOUSE_ShowCursor(void) {}
void MOUSE_HideCursor(void) {}
int32 MOUSE_GetButtons(void) {return 0;}
void MOUSE_GetPosition(int32 *x,int32 *y) {*x=*y=0;}
void MOUSE_GetDelta(int32 *x,int32 *y) {*x=*y=0;}
long Z_AvailHeap(void) {return 128L*1024*1024;}
int int386(int number,const union REGS *in,union REGS *out) {Error("Unsupported DOS interrupt %x in native build",number);return -1;}
int int386x(int number,const union REGS *in,union REGS *out,struct SREGS *seg) {return int386(number,in,out);}
