/* Optional live frame diagnostics. GPL-2.0-or-later.
   GPU timestamps are collected by gpu.c without a new blocking wait. */
typedef struct {double frame,render,present,gpu,wait,scope[9];int gpu_samples,gpu_missing;unsigned long id;} TDPerfFrame;
static TDPerfFrame perf_current,perf_average,perf_history[256];
static unsigned long perf_count;
static unsigned long perf_serial,perf_gpu_records;
static int perf_frame_active;
static LARGE_INTEGER perf_previous;
int td_perf_enabled(void){return td_show_fps==2;}
void td_perf_reset(void){memset(&perf_current,0,sizeof(perf_current));memset(&perf_average,0,sizeof(perf_average));memset(perf_history,0,sizeof(perf_history));perf_count=perf_gpu_records=0;perf_frame_active=0;perf_previous.QuadPart=0;}
unsigned long td_perf_frame_id(void){return perf_frame_active?perf_current.id:0;}
void td_perf_gpu_resolve(unsigned long id,double ms)
{
    TDPerfFrame *p;if(!td_perf_enabled())return;
    p=perf_frame_active&&perf_current.id==id?&perf_current:&perf_history[id&255];if(!id||p->id!=id)return;
    if(p->gpu_missing>0)p->gpu_missing--;p->gpu+=ms;p->gpu_samples++;
    if(!p->gpu_missing){perf_average.gpu+=(p->gpu-perf_average.gpu)*(perf_gpu_records?0.12:1.0);perf_gpu_records++;}
}
void td_perf_begin(void)
{
    LARGE_INTEGER now;perf_frame_active=0;if(!td_perf_enabled()){perf_previous.QuadPart=0;return;}perf_frame_active=1;
    QueryPerformanceCounter(&now);memset(&perf_current,0,sizeof(perf_current));
    perf_current.id=++perf_serial;
    if(perf_previous.QuadPart)perf_current.frame=(double)(now.QuadPart-perf_previous.QuadPart)*1000.0/td_frequency.QuadPart;
    perf_previous=now;
}
void td_perf_scope(int section,double ms){if(td_perf_enabled()&&perf_frame_active&&section>=0&&section<9)perf_current.scope[section]+=ms;}
void td_perf_gpu_sample(double ms,double wait)
{
    if(!td_perf_enabled()||!perf_frame_active)return;perf_current.wait+=wait;
    perf_current.gpu_missing++;if(ms>=0)td_perf_gpu_resolve(perf_current.id,ms);
}
void td_perf_finish(double render,double present)
{
    int i;double blend=perf_count?0.12:1.0;if(!td_perf_enabled())return;
    if(!perf_frame_active){perf_previous.QuadPart=0;return;}perf_frame_active=0;
    perf_current.render=render;perf_current.present=present;
    if(!perf_current.frame)perf_current.frame=render+present;
    perf_history[perf_serial&255]=perf_current;perf_count++;
#define TD_PERF_BLEND(member) perf_average.member+=(perf_current.member-perf_average.member)*blend
    TD_PERF_BLEND(frame);TD_PERF_BLEND(render);TD_PERF_BLEND(present);TD_PERF_BLEND(wait);
    for(i=0;i<9;i++)TD_PERF_BLEND(scope[i]);
#undef TD_PERF_BLEND
    perf_average.gpu_samples=perf_current.gpu_samples+perf_current.gpu_missing;
}
void td_perf_dump(void)
{
    FILE *f;unsigned long i,last=perf_serial-(perf_frame_active?1:0),start=last-min(perf_count,256UL)+1;TDPerfFrame *p;
    f=fopen("performance.csv","w");if(!f){td_notify("COULD NOT WRITE PERFORMANCE.CSV");return;}
    fputs("frame,frame_ms,render_ms,present_ms,gpu_world_ms,gpu_wait_ms,world_record_ms,world_flush_ms,actors_ms,voxels_ms,light_prepare_ms,masks_ms,rest_ms,weapon_ms,hud_ms\n",f);
    for(i=start;i<=last&&perf_count;i++){
        int j;p=&perf_history[i&255];fprintf(f,"%lu,%.4f,%.4f,%.4f,",i,p->frame,p->render,p->present);
        if(p->gpu_samples&&!p->gpu_missing)fprintf(f,"%.4f",p->gpu);
        fprintf(f,",%.4f",p->wait);for(j=0;j<9;j++)fprintf(f,",%.4f",p->scope[j]);fputc('\n',f);
    }
    fclose(f);td_notify("SAVED PERFORMANCE.CSV");
}
static void td_perf_line(int y,char *text){gametext(9,y+1,text,31,26);gametext(8,y,text,0,26);}
void td_perf_draw(void)
{
    char text[100],gpu[24];TDPerfFrame *p=&perf_average;if(!td_perf_enabled())return;
    sprintf(text,"FRAME %.2f MS  %.0f FPS",p->frame,p->frame>0?1000.0/p->frame:0.0);td_perf_line(5,text);
    if(p->gpu_samples&&perf_gpu_records)sprintf(gpu,"%.2f",p->gpu);else strcpy(gpu,"N/A");
    sprintf(text,"CPU WORK %.2f  GPU WORLD %s MS",max(0.0,p->render-p->wait),gpu);td_perf_line(14,text);
    sprintf(text,"WORLD %.2f  GPU WAIT %.2f MS",p->scope[0]+p->scope[1],p->wait);td_perf_line(23,text);
    sprintf(text,"ACTORS %.2f  LIGHT PREP %.2f MS",p->scope[2],p->scope[4]);td_perf_line(32,text);
    sprintf(text,"WEAPON/HUD %.2f  PRESENT %.2f MS",p->scope[7]+p->scope[8],p->present);td_perf_line(41,text);
    td_perf_line(50,"144 FPS BUDGET 6.94 MS  CTRL-F8 TO HIDE");
}
