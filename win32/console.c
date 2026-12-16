/* Afterburn Engine in-game console. GPL-2.0-or-later. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ctype.h>
#include "duke3d.h"

int td_console_open,td_notarget;
extern long bytesperline;
static char output[128][80],console_input[78],history[16][78];
static int lines,scroll,cursor,history_count,history_pos=-1,drop_char;
static int saved_menu,saved_mode,saved_ready,initialized;
static const char *commands[]={
    "help                  list commands (also Tab)",
    "god [on/off]          toggle god mode",
    "notarget [on/off]     enemies ignore you",
    "noclip [on/off]       walk through walls",
    "give all              weapons, ammo, health, items, keys",
    "voxels [on/off]       voxel replacements",
    "monsters [on/off]     monster toggle",
    "lights [on/off]       texture lighting",
    "bloom 0..100          bloom strength",
    "bleed 50..200         light bleed reach",
    "colorbleed 0..200     colored light strength",
    "fps 0..1000           frame limit (0 unlimited)",
    "perf [on/off]         CPU/GPU frame timings (Ctrl-F8)",
    "perf dump/reset       save 256 frames / clear timings",
    "renderer cpu/gpu/auto world drawing device",
    "lighting cpu/gpu/auto lighting device",
    "mouselook [on/off]    mouse look",
    "sensitivity 1..32     mouse sensitivity",
    "status                show settings and cheats",
    "clear                 clear console output",
    "close                 return to game"
};
#define TD_COMMANDS (sizeof(commands)/sizeof(commands[0]))
extern short td_original_findplayer(spritetype *,long *);
extern void td_original_shoot(short,short);
short findplayer(spritetype *s,long *distance)
{
    if(td_notarget&&ud.multimode<2&&badguy(s)){*distance=0x3fffffff;return myconnectindex;}
    return td_original_findplayer(s,distance);
}
void shoot(short index,short weapon)
{
    if(td_notarget&&ud.multimode<2&&index>=0&&index<MAXSPRITES&&badguy(&sprite[index]))return;
    td_original_shoot(index,weapon);
}
static void td_console_print(const char *text)
{
    int count;
    do{count=min(76,(int)strlen(text));memcpy(output[lines&127],text,count);output[lines&127][count]=0;lines++;text+=count;}while(*text);
    scroll=0;
}
static int td_console_bool(const char *arg,int old,int *value)
{
    if(!*arg||!strcmp(arg,"toggle"))*value=!old;
    else if(!strcmp(arg,"on")||!strcmp(arg,"1"))*value=1;
    else if(!strcmp(arg,"off")||!strcmp(arg,"0"))*value=0;
    else{td_console_print("Use on, off, 1 or 0; omit the value to toggle.");return 0;}
    return 1;
}
static void td_console_value(const char *name,int value)
{
    char text[80];sprintf(text,"%s: %s",name,value?"ON":"OFF");td_console_print(text);
}
static int td_console_game(void)
{
    if((ps[myconnectindex].gm&MODE_GAME)&&ps[myconnectindex].i>=0&&ps[myconnectindex].i<MAXSPRITES&&ud.multimode<2)return 1;
    td_console_print("This cheat requires a single-player game.");return 0;
}
static void td_console_list(void)
{
    int i,n=(int)strlen(console_input),found=0;char prefix[78];
    strcpy(prefix,console_input);for(i=0;prefix[i];i++)prefix[i]=(char)tolower((unsigned char)prefix[i]);
    for(i=0;i<TD_COMMANDS;i++)if(!n||!strncmp(commands[i],prefix,n)){td_console_print(commands[i]);found++;}
    if(!found)td_console_print("No matching command. Clear input and press Tab for all commands.");
}
void td_console_toggle(void)
{
    if(td_light_loading)return;
    if(!td_console_open&&(!frameplace||!(ps[myconnectindex].gm&(MODE_GAME|MODE_MENU))))return;
    if(td_console_open){
        td_console_open=0;ps[myconnectindex].gm=saved_mode;ready2send=saved_ready;cmenu(saved_menu);totalclock=ototalclock;
    }else{
        saved_menu=current_menu;saved_mode=ps[myconnectindex].gm;saved_ready=ready2send;
        td_console_open=1;ps[myconnectindex].gm|=MODE_MENU;ready2send=0;cmenu(20300);history_pos=-1;
        if(!initialized){initialized=1;td_console_print("AFTERBURN ENGINE CONSOLE");td_console_print("Tab: command list  |  Up/Down: history  |  Esc: close");}
    }
    KB_ClearKeysDown();KB_FlushKeyboardQueue();pub=pus=NUMPAGES;
}
static void td_console_execute(const char *line)
{
    char name[24],arg[78],copy[78],text[160],*end;long number;int i,value,setting=0;struct player_struct *p=&ps[myconnectindex];
    strncpy(copy,line,sizeof(copy)-1);copy[sizeof(copy)-1]=0;
    for(i=0;copy[i];i++)copy[i]=(char)tolower((unsigned char)copy[i]);
    name[0]=arg[0]=0;if(sscanf(copy,"%23s %77[^\n]",name,arg)<1)return;
    for(i=(int)strlen(arg)-1;i>=0&&isspace((unsigned char)arg[i]);i--)arg[i]=0;
    if(!strcmp(name,"help")){char saved[78];strcpy(saved,console_input);console_input[0]=0;td_console_list();strcpy(console_input,saved);return;}
    if(!strcmp(name,"clear")){lines=scroll=0;memset(output,0,sizeof(output));return;}
    if(!strcmp(name,"close")){if(td_console_open)td_console_toggle();return;}
    if(!strcmp(name,"god")){
        if(!td_console_game()||!td_console_bool(arg,ud.god,&value))return;ud.god=value;
        sprite[p->i].extra=max_player_health;p->last_extra=max_player_health;hittype[p->i].extra=0;
        if(value){sprite[p->i].cstat=257;memset(hittype[p->i].temp_data,0,sizeof(hittype[p->i].temp_data));sprite[p->i].hitag=sprite[p->i].lotag=0;sprite[p->i].pal=p->palookup;}
        td_console_value("GOD",value);pub=pus=NUMPAGES;return;
    }
    if(!strcmp(name,"notarget")){
        if(!td_console_game()||!td_console_bool(arg,td_notarget,&value))return;td_notarget=value;td_console_value("NOTARGET",value);return;
    }
    if(!strcmp(name,"noclip")){
        if(!td_console_game()||!td_console_bool(arg,ud.clipping,&value))return;ud.clipping=value;td_console_value("NOCLIP",value);return;
    }
    if(!strcmp(name,"give")){
        if(!td_console_game())return;if(strcmp(arg,"all")){td_console_print("Usage: give all");return;}
        for(i=0;i<MAX_WEAPONS;i++){p->gotweapon[i]=1;p->ammo_amount[i]=max_ammo_amount[i];}
        sprite[p->i].extra=max_player_health;p->last_extra=max_player_health;p->shield_amount=100;
        p->steroids_amount=400;p->heat_amount=1200;p->boot_amount=200;p->scuba_amount=6400;
        p->holoduke_amount=2400;p->jetpack_amount=1600;p->firstaid_amount=max_player_health;p->got_access=7;
        td_console_print("All weapons, ammo, health, armor, inventory and keycards granted.");pub=pus=NUMPAGES;return;
    }
    if(!strcmp(name,"status")){
        sprintf(text,"%ld X %ld  FPS LIMIT %d  WORLD %s  LIGHTING %s",ScreenWidth,ScreenHeight,td_fps_limit,td_gpu_world_mode==2?"AUTO":(td_gpu_world_mode?"GPU":"CPU"),td_gpu_lighting_mode==2?"AUTO":(td_gpu_lighting_mode?"GPU":"CPU"));td_console_print(text);
        sprintf(text,"GOD %d  NOTARGET %d  NOCLIP %d  VOXELS %d",ud.god,td_notarget,ud.clipping,td_voxels_enabled);td_console_print(text);return;
    }
    if(!strcmp(name,"perf")){
        if(!strcmp(arg,"dump")){td_perf_dump();td_console_print("Performance export: performance.csv in the game folder.");return;}
        if(!strcmp(arg,"reset")){td_perf_reset();td_console_print("Frame timings reset.");return;}
        if(!td_console_bool(arg,td_perf_enabled(),&value))return;
        td_show_fps=value?2:1;td_perf_reset();td_settings_save();td_console_value("FRAME TIMINGS",value);return;
    }
    if(!strcmp(name,"voxels")||!strcmp(name,"monsters")||!strcmp(name,"lights")||!strcmp(name,"mouselook")){
        int *target=!strcmp(name,"voxels")?&td_voxels_enabled:(!strcmp(name,"monsters")?&td_monsters_enabled:(!strcmp(name,"lights")?&td_lighting_enabled:&td_mouse_look));
        if(!td_console_bool(arg,*target,&value))return;
        if(!strcmp(name,"voxels")&&value&&!td_voxels_available()){td_console_print("Voxel pack missing.");return;}
        *target=value;if(!strcmp(name,"monsters"))td_monsters_tick();
        if(!strcmp(name,"mouselook")&&!value){p->horiz=p->ohoriz=100;p->horizoff=p->ohorizoff=0;myhoriz=omyhoriz=100;myhorizoff=omyhorizoff=0;}
        td_console_value(name,value);setting=1;
    }else if(!strcmp(name,"renderer")||!strcmp(name,"lighting")){
        if(!strcmp(arg,"cpu"))value=0;else if(!strcmp(arg,"gpu"))value=1;else if(!strcmp(arg,"auto"))value=2;else{td_console_print("Choose cpu, gpu or auto.");return;}
        if(!strcmp(name,"renderer"))td_gpu_world_mode=value;else td_gpu_lighting_mode=value;
        sprintf(text,"%s: %s",name,arg);td_console_print(text);setting=1;
    }else if(!strcmp(name,"bloom")||!strcmp(name,"bleed")||!strcmp(name,"colorbleed")||!strcmp(name,"fps")||!strcmp(name,"sensitivity")){
        int low=0,high=200,*target;
        if(!strcmp(name,"bloom")){target=&td_bloom;high=100;}
        else if(!strcmp(name,"bleed")){target=&td_light_bleed;low=50;}
        else if(!strcmp(name,"colorbleed"))target=&td_color_bleed;
        else if(!strcmp(name,"fps")){target=&td_fps_limit;high=1000;}
        else{target=&td_mouse_sensitivity;low=1;high=32;}
        if(!*arg){sprintf(text,"%s: %d",name,*target);td_console_print(text);return;}
        number=strtol(arg,&end,10);if(*end||number<low||number>high){sprintf(text,"%s requires a number from %d to %d.",name,low,high);td_console_print(text);return;}
        *target=(int)number;sprintf(text,"%s: %d",name,*target);td_console_print(text);setting=1;
    }else{td_console_print("Unknown command. Press Tab for the command list.");return;}
    if(setting){td_settings_save();pub=pus=NUMPAGES;}
}
int td_console_key(unsigned key,long flags)
{
    int n=(int)strlen(console_input),scan=(flags>>16)&255;
    if(scan==41||key==VK_OEM_3){drop_char=1;if(!(flags&(1L<<30)))td_console_toggle();return 1;}
    if(!td_console_open)return 0;
    if(key==VK_ESCAPE){drop_char=1;td_console_toggle();return 1;}
    if(key==VK_TAB){drop_char=1;td_console_list();return 1;}
    if(key==VK_RETURN){
        drop_char=1;if(!n)return 1;
        td_console_print(console_input);strcpy(history[history_count++&15],console_input);td_console_execute(console_input);
        console_input[0]=0;cursor=0;history_pos=-1;return 1;
    }
    if(key==VK_BACK){drop_char=1;if(cursor){memmove(console_input+cursor-1,console_input+cursor,n-cursor+1);cursor--;}return 1;}
    if(key==VK_DELETE){if(cursor<n)memmove(console_input+cursor,console_input+cursor+1,n-cursor);return 1;}
    if(key==VK_LEFT){if(cursor)cursor--;return 1;}if(key==VK_RIGHT){if(cursor<n)cursor++;return 1;}
    if(key==VK_HOME){cursor=0;return 1;}if(key==VK_END){cursor=n;return 1;}
    if(key==VK_PRIOR){scroll=min(max(0,min(lines,128)-19),scroll+10);return 1;}
    if(key==VK_NEXT){scroll=max(0,scroll-10);return 1;}
    if(key==VK_UP||key==VK_DOWN){
        if(key==VK_UP){if(history_pos<min(history_count,16)-1)history_pos++;}
        else if(history_pos>=0)history_pos--;
        if(history_pos<0)console_input[0]=0;else strcpy(console_input,history[(history_count-1-history_pos)&15]);cursor=(int)strlen(console_input);return 1;
    }
    return 1;
}
int td_console_char(unsigned ch)
{
    int n;
    if(drop_char){drop_char=0;return 1;}
    if(ch==0xac){td_console_toggle();return 1;}
    if(!td_console_open)return 0;
    n=(int)strlen(console_input);if(ch>=32&&ch<127&&n<sizeof(console_input)-1){memmove(console_input+cursor+1,console_input+cursor,n-cursor+1);console_input[cursor++]=(char)ch;history_pos=-1;}
    return 1;
}
void td_console_draw(void)
{
    int y,i,first,last,n;char prompt[82];
    if(!td_console_open||!frameplace)return;
    for(y=0;y<ydim*3/4;y++)memset((void *)(frameplace+y*bytesperline),0,xdim);
    minitext(8,5,"AFTERBURN ENGINE CONSOLE",0,26);
    minitext(8,13,"TAB COMMANDS - PGUP/PGDN SCROLL - ESC CLOSE",8,26);
    last=lines-scroll;first=max(max(0,lines-128),last-19);
    for(i=first;i<last;i++)minitext(8,22+(i-first)*6,output[i&127],0,26);
    n=(int)strlen(console_input);strcpy(prompt,"> ");memcpy(prompt+2,console_input,cursor);prompt[2+cursor]=GetTickCount()&512?'|':' ';
    memcpy(prompt+3+cursor,console_input+cursor,n-cursor+1);minitext(8,141,prompt,0,26);
}
static void td_console_test_command(const char *text)
{
    while(*text)td_console_test_message(WM_CHAR,(unsigned char)*text++,0);
    td_console_test_message(WM_KEYDOWN,VK_RETURN,0);td_console_test_message(WM_CHAR,13,0);
}
void td_console_verify(void)
{
    struct player_struct saved=ps[myconnectindex];spritetype player=sprite[saved.i];
    struct weaponhit saved_hit=hittype[saved.i];
    int saved_god=ud.god,saved_clip=ud.clipping,saved_notarget=td_notarget,saved_menu_id=current_menu,saved_ready_state=ready2send;
    int saved_voxels=td_voxels_enabled,saved_bloom=td_bloom,saved_fps=td_fps_limit,saved_mouse=td_mouse_look,saved_timings=td_show_fps;
    int errors=0,i,j,before,index=-1,original_lines;long distance,pause_clock;FILE *f;
    td_console_test_message(WM_KEYDOWN,VK_OEM_3,41L<<16);td_console_test_message(WM_CHAR,0xac,0);
    if(!td_console_open||!(ps[myconnectindex].gm&MODE_MENU)||ready2send)errors++;
    pause_clock=totalclock;Sleep(20);td_pump();if(totalclock!=pause_clock)errors++;
    original_lines=lines;td_console_test_message(WM_KEYDOWN,VK_TAB,0);td_console_test_message(WM_CHAR,9,0);
    if(lines-original_lines!=TD_COMMANDS)errors++;
    td_console_test_command("god on");if(!ud.god||sprite[saved.i].extra!=max_player_health)errors++;
    td_console_test_command("god off");if(ud.god)errors++;
    td_console_test_command("noclip on");if(!ud.clipping)errors++;
    td_console_test_command("noclip off");if(ud.clipping)errors++;
    td_console_test_command("notarget on");if(!td_notarget)errors++;
    for(i=0;i<MAXSPRITES;i++)if(sprite[i].statnum<MAXSTATUS&&badguy(&sprite[i])){index=i;break;}
    if(index>=0){
        findplayer(&sprite[index],&distance);if(distance!=0x3fffffff)errors++;
        before=0;for(j=0;j<MAXSPRITES;j++)if(sprite[j].statnum<MAXSTATUS)before++;
        shoot((short)index,RPG);for(j=0;j<MAXSPRITES;j++)if(sprite[j].statnum<MAXSTATUS)before--;if(before)errors++;
    }else errors++;
    td_console_test_command("notarget off");if(td_notarget)errors++;
    td_console_test_command("give all");
    for(i=0;i<MAX_WEAPONS;i++)if(!ps[myconnectindex].gotweapon[i]||ps[myconnectindex].ammo_amount[i]!=max_ammo_amount[i])errors++;
    if(ps[myconnectindex].got_access!=7||ps[myconnectindex].shield_amount!=100||ps[myconnectindex].firstaid_amount!=max_player_health)errors++;
    td_console_test_message(WM_KEYDOWN,VK_UP,0);if(strcmp(console_input,"give all"))errors++;
    td_console_test_message(WM_KEYDOWN,VK_DOWN,0);if(console_input[0])errors++;
    td_console_test_command("bloom 101");if(td_bloom!=saved_bloom)errors++;
    td_console_test_command("bloom 75");if(td_bloom!=75)errors++;
    td_console_test_command("fps 144");if(td_fps_limit!=144)errors++;
    td_console_test_command("perf on");if(!td_perf_enabled())errors++;
    td_console_test_command("perf off");if(td_perf_enabled())errors++;
    td_console_test_command("perf on");if(!td_perf_enabled())errors++;
    td_show_fps=saved_timings;
    td_console_test_command("mouselook off");if(td_mouse_look)errors++;
    td_console_test_command("voxels on");if(td_voxels_available()&&!td_voxels_enabled)errors++;
    for(i=0;i<100;i++)td_console_test_message(WM_CHAR,'x',0);
    if(strlen(console_input)!=sizeof(console_input)-1)errors++;
    td_console_test_message(WM_KEYDOWN,VK_HOME,0);td_console_test_message(WM_KEYDOWN,VK_DELETE,0);
    if(strlen(console_input)!=sizeof(console_input)-2||cursor)errors++;
    console_input[0]=0;cursor=0;
    td_console_test_message(WM_KEYDOWN,VK_ESCAPE,0);td_console_test_message(WM_CHAR,27,0);
    if(td_console_open||ps[myconnectindex].gm!=saved.gm||current_menu!=saved_menu_id||ready2send!=saved_ready_state)errors++;
    ps[myconnectindex]=saved;sprite[saved.i]=player;hittype[saved.i]=saved_hit;ud.god=saved_god;ud.clipping=saved_clip;td_notarget=saved_notarget;
    td_voxels_enabled=saved_voxels;td_bloom=saved_bloom;td_fps_limit=saved_fps;td_mouse_look=saved_mouse;
    f=fopen("console-check.txt","w");if(f){fprintf(f,"commands_listed=%u\nphysical_key_and_not_sign_checked=1\ngod_noclip_notarget_checked=1\ngive_all_checked=1\nhistory_editing_bounds_checked=1\nworld_clock_pause_checked=1\nenemy_target_and_shoot_gate_checked=%d\nerrors=%d\n",(unsigned)TD_COMMANDS,index>=0,errors);fclose(f);}
    if(errors){fprintf(stderr,"Console verification failed: %d\n",errors);exit(3);}
    if(getenv("TUINDUKE_TEST_CONSOLE_CAPTURE")){td_console_toggle();td_console_test_command("clear");td_console_test_command("help");}
}
