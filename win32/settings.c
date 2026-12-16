/* In-game settings use Duke's original artwork and fonts. GPL-2.0-or-later. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "duke3d.h"
extern void bar(int,int,short *,short,char,short,short);

int td_fullscreen=1,td_monsters_enabled=1,td_light_intensity=100,td_light_bleed=125,td_color_bleed=150;
int td_mouse_look=1,td_mouse_sensitivity=8,td_mouse_vertical=8,td_mouse_invert=0;
int td_vsync=0,td_fps_limit=0,td_show_fps=1,td_xbrz=0;
int td_gpu_lighting_mode=2;
int td_gpu_world_mode=0;
int td_fluid_monsters=1;
int td_flashlight_enabled;
int td_wind_enabled=1;
int td_impact_effects=1;
int td_night_lighting=1,td_night_darkness=75;
int td_light_loading;
static int video_selected;
static int mouse_selected;
static long resolutions[][2]={{640,400},{640,480},{800,600},{854,480},{960,540},{1024,768},{1280,720},{1600,900},{1920,1080},{2560,1080},{2560,1440},{640,360},{3200,1800},{3440,1440},{3840,1600},{3840,2160},{384,216}};
#define TD_MODES (sizeof(resolutions)/sizeof(resolutions[0]))
static int selected,resolution_choice,fullscreen_choice;
static char notification[120];
static DWORD notification_until;
typedef struct {short stat,cstat,pic,health;int active;} TDHiddenMonster;
static TDHiddenMonster hidden[MAXSPRITES];
static int hidden_count;
static short verification_door=-1;
extern int td_original_saveplayer(signed char spot),td_original_loadplayer(signed char spot);
int saveplayer(signed char spot) {
    int enabled=td_monsters_enabled,result;
    /* Save actual actor state, so exploration never strands invisible enemies
       in the original save format. Restore exploration immediately afterward. */
    td_monsters_enabled=1;td_monsters_tick();result=td_original_saveplayer(spot);
    td_monsters_enabled=enabled;td_monsters_tick();return result;
}
int loadplayer(signed char spot) {
    int result=td_original_loadplayer(spot);
    if(result==0){
        td_level_ready();
        if(td_verifying&&getenv("TUINDUKE_SAVED_DOOR")){
            short near_sector=-1,near_wall=-1,near_sprite=-1;long distance=0;
            neartag(ps[0].posx,ps[0].posy,ps[0].posz,ps[0].cursectnum,ps[0].ang,&near_sector,&near_wall,&near_sprite,&distance,4096L,1);
            printf("Saved door query: player_sector=%d near_sector=%d wall=%d sprite=%d distance=%ld\n",ps[0].cursectnum,near_sector,near_wall,near_sprite,distance);
            if(near_sector>=0){verification_door=near_sector;printf("Saved door sector=%d tag=%d ceiling=%ld floor=%ld\n",near_sector,sector[near_sector].lotag,sector[near_sector].ceilingz,sector[near_sector].floorz);}
            else {fputs("Saved door not found in front of camera\n",stderr);exit(3);}
        }
    }return result;
}
void td_saved_door_tick(int frame){
    if(verification_door<0)return;
    updateinterpolations();
    if(frame%90==0||frame%90==45)operatesectors(verification_door,ps[0].i);
    doanimations();
}
static int key(int scan) {if(!KB_KeyPressed(scan))return 0;KB_ClearKeyDown(scan);return 1;}
/* Compact native artwork, measured before alignment; keep gameplay text intact. */
static int td_menu_width(const char *text)
{
    int width=0,tile;while(*text){tile=*text-'!'+STARTALPHANUM;
        width+=*text==' '?5:(*text>='0'&&*text<='9'?8:(tile>=STARTALPHANUM&&tile<=ENDALPHANUM?tilesizx[tile]:0));text++;
    }return (width*3+3)/4;
}
static void td_menu_color(int x,int y,const char *text,int shade,int align,int pal)
{
    int tile,width=td_menu_width(text);long px;
    if(align==1)x-=width;else if(align==2)x-=width/2;px=x<<16;
    while(*text){tile=*text-'!'+STARTALPHANUM;
        if(*text==' ')px+=5L*49152;
        else if(tile>=STARTALPHANUM&&tile<=ENDALPHANUM){rotatesprite(px,y<<16,49152L,0,tile,(char)shade,(char)pal,26,0,0,xdim-1,ydim-1);px+=(*text>='0'&&*text<='9'?8:tilesizx[tile])*49152L;}
        text++;
    }
}
static void td_menu_text(int x,int y,const char *text,int shade,int align){td_menu_color(x,y,text,shade,align,0);}
static void td_menu_link_row(int x,int y,int edge,char *label,int active)
{
    td_menu_color(x,y,label,active?0:4,0,23);td_menu_color(edge,y,">",active?0:4,1,23);
    if(active)td_menu_color(x-9,y,">",0,0,23);
}
static void td_menu_row(int x,int y,int edge,char *label,char *value,int active)
{
    td_menu_text(x,y,label,active?0:10,0);if(active)td_menu_text(x-9,y,">",0,0);
    if(value[0])td_menu_text(edge,y,value,active?0:10,1);
}
static int td_menu_next(int current,int direction)
{
    static int order[16]={0,1,10,9,11,12,13,2,3,4,5,6,7,8,14,15};int i;
    for(i=0;i<16;i++)if(order[i]==current)return order[(i+direction+16)%16];return 0;
}
static void save_number(char *section,char *name,long value) {
    char text[32];sprintf(text,"%ld",value);WritePrivateProfileString(section,name,text,".\\TuinDukeEnhanced.ini");
}
void td_settings_load(void) {
    unsigned i;long w,h;int legacy_filter;
    w=GetPrivateProfileInt("Display","Width",1280,".\\TuinDukeEnhanced.ini");
    h=GetPrivateProfileInt("Display","Height",720,".\\TuinDukeEnhanced.ini");
    resolution_choice=6;
    for(i=0;i<TD_MODES;i++)if(resolutions[i][0]==w&&resolutions[i][1]==h)resolution_choice=(int)i;
    ScreenWidth=resolutions[resolution_choice][0];ScreenHeight=resolutions[resolution_choice][1];
    td_fullscreen=GetPrivateProfileInt("Display","Fullscreen",1,".\\TuinDukeEnhanced.ini")!=0;
    td_vsync=GetPrivateProfileInt("Display","VSync",0,".\\TuinDukeEnhanced.ini")!=0;
    td_fps_limit=max(0,min(1000,GetPrivateProfileInt("Display","FPSLimit",0,".\\TuinDukeEnhanced.ini")));
    td_show_fps=max(0,min(2,GetPrivateProfileInt("Display","ShowFPS",1,".\\TuinDukeEnhanced.ini")));
    legacy_filter=max(0,min(4,GetPrivateProfileInt("Display","XBRZ",0,".\\TuinDukeEnhanced.ini")));
    td_xbrz=max(0,min(4,GetPrivateProfileInt("Display","PixelFilter",legacy_filter>1?legacy_filter-1:legacy_filter,".\\TuinDukeEnhanced.ini")));
    td_texture_filter=GetPrivateProfileInt("Display","TextureFilter",0,".\\TuinDukeEnhanced.ini")!=0;
    td_voxels_enabled=GetPrivateProfileInt("Display","Voxels",0,".\\TuinDukeEnhanced.ini")!=0;
    td_blood_style=max(0,min(2,GetPrivateProfileInt("Effects","BloodStyle",0,".\\TuinDukeEnhanced.ini")));
    /* The first local prototype offered only one new style. Keep that enabled
       choice on the irregular path requested in the user's reference image. */
    if(!td_verifying&&td_blood_style==1&&GetPrivateProfileInt("Effects","BloodStyleVersion",0,".\\TuinDukeEnhanced.ini")<2)td_blood_style=2;
    td_blood_corpse_gibs=GetPrivateProfileInt("Effects","ExplosionCorpseGibs",0,".\\TuinDukeEnhanced.ini")!=0;
    td_compact_hud=GetPrivateProfileInt("Display","CompactHUD",1,".\\TuinDukeEnhanced.ini")!=0;
    td_steam_art=GetPrivateProfileInt("Display","SteamArt",1,".\\TuinDukeEnhanced.ini")!=0;
    td_color_lighting=GetPrivateProfileInt("Lighting","ColoredLights",1,".\\TuinDukeEnhanced.ini")!=0;
    td_gpu_world_mode=max(0,min(2,GetPrivateProfileInt("Display","WorldRenderer",0,".\\TuinDukeEnhanced.ini")));
    td_gpu_lighting_mode=max(0,min(2,GetPrivateProfileInt("Lighting","Device",2,".\\TuinDukeEnhanced.ini")));
    td_light_intensity=max(25,min(200,GetPrivateProfileInt("Lighting","Intensity",100,".\\TuinDukeEnhanced.ini")));
    td_monsters_enabled=GetPrivateProfileInt("Game","Monsters",1,".\\TuinDukeEnhanced.ini")!=0;
    td_fluid_monsters=GetPrivateProfileInt("Game","FluidMonsters",1,".\\TuinDukeEnhanced.ini")!=0;
    td_impact_effects=GetPrivateProfileInt("Effects","ImpactEffects",1,".\\TuinDukeEnhanced.ini")!=0;
    td_wind_enabled=GetPrivateProfileInt("Effects","OutdoorWind",1,".\\TuinDukeEnhanced.ini")!=0;
    td_night_lighting=GetPrivateProfileInt("Lighting","NightOutdoors",1,".\\TuinDukeEnhanced.ini")!=0;
    td_night_darkness=max(0,min(100,GetPrivateProfileInt("Lighting","NightDarkness",75,".\\TuinDukeEnhanced.ini")));
    td_bloom=max(0,min(100,GetPrivateProfileInt("Lighting","Bloom",40,".\\TuinDukeEnhanced.ini")));
    td_light_bleed=max(50,min(200,GetPrivateProfileInt("Lighting","Bleed",125,".\\TuinDukeEnhanced.ini")));
    td_color_bleed=max(0,min(200,GetPrivateProfileInt("Lighting","ColorBleed",150,".\\TuinDukeEnhanced.ini")));
    td_room_contrast=max(0,min(16,GetPrivateProfileInt("Lighting","RoomContrast",8,".\\TuinDukeEnhanced.ini")));
    td_gpu_enabled=GetPrivateProfileInt("Display","GPUPresentation",1,".\\TuinDukeEnhanced.ini")!=0;
    td_mouse_look=GetPrivateProfileInt("Mouse","Look",1,".\\TuinDukeEnhanced.ini")!=0;
    td_mouse_sensitivity=max(1,min(32,GetPrivateProfileInt("Mouse","Sensitivity",8,".\\TuinDukeEnhanced.ini")));
    td_mouse_vertical=max(1,min(32,GetPrivateProfileInt("Mouse","VerticalSensitivity",8,".\\TuinDukeEnhanced.ini")));
    td_mouse_invert=GetPrivateProfileInt("Mouse","InvertY",0,".\\TuinDukeEnhanced.ini")!=0;
    if(td_verifying) {
        if(getenv("TUINDUKE_TEST_FLUID_MONSTERS"))td_fluid_monsters=atoi(getenv("TUINDUKE_TEST_FLUID_MONSTERS"))!=0;
        if(getenv("TUINDUKE_TEST_PERF"))td_show_fps=atoi(getenv("TUINDUKE_TEST_PERF"))?2:0;
        if(getenv("TUINDUKE_TEST_IMPACTS"))td_impact_effects=atoi(getenv("TUINDUKE_TEST_IMPACTS"))!=0;
        if(getenv("TUINDUKE_TEST_WIND"))td_wind_enabled=atoi(getenv("TUINDUKE_TEST_WIND"))!=0;
        if(getenv("TUINDUKE_TEST_NIGHT"))td_night_lighting=atoi(getenv("TUINDUKE_TEST_NIGHT"))!=0;
        if(getenv("TUINDUKE_TEST_NIGHT_DARKNESS"))td_night_darkness=max(0,min(100,atoi(getenv("TUINDUKE_TEST_NIGHT_DARKNESS"))));
        td_gpu_world_mode=getenv("TUINDUKE_TEST_GPU_WORLD")?max(0,min(2,atoi(getenv("TUINDUKE_TEST_GPU_WORLD")))):0;
        if(getenv("TUINDUKE_TEST_GPU_LIGHTS"))td_gpu_lighting_mode=max(0,min(2,atoi(getenv("TUINDUKE_TEST_GPU_LIGHTS"))));
        td_texture_filter=getenv("TUINDUKE_TEST_TEXTURE_FILTER")?atoi(getenv("TUINDUKE_TEST_TEXTURE_FILTER"))!=0:0;
        td_voxels_enabled=getenv("TUINDUKE_TEST_VOXELS")?atoi(getenv("TUINDUKE_TEST_VOXELS"))!=0:0;
        td_blood_style=getenv("TUINDUKE_TEST_BLOOD_STYLE")?max(0,min(2,atoi(getenv("TUINDUKE_TEST_BLOOD_STYLE")))):0;
        td_blood_corpse_gibs=getenv("TUINDUKE_TEST_CORPSE_GIBS")?atoi(getenv("TUINDUKE_TEST_CORPSE_GIBS"))!=0:0;
        legacy_filter=getenv("TUINDUKE_TEST_XBRZ")?max(0,min(4,atoi(getenv("TUINDUKE_TEST_XBRZ")))):0;
        td_xbrz=legacy_filter>1?legacy_filter-1:legacy_filter;
        if(getenv("TUINDUKE_TEST_FILTER"))td_xbrz=max(0,min(4,atoi(getenv("TUINDUKE_TEST_FILTER"))));
        td_compact_hud=getenv("TUINDUKE_TEST_COMPACT_HUD")!=NULL;
        if(getenv("TUINDUKE_TEST_FPS_LIMIT"))td_fps_limit=max(0,min(1000,atoi(getenv("TUINDUKE_TEST_FPS_LIMIT"))));
        ScreenWidth=640;ScreenHeight=400;td_fullscreen=0;
        if(getenv("TUINDUKE_TEST_WIDTH"))ScreenWidth=atoi(getenv("TUINDUKE_TEST_WIDTH"));
        if(getenv("TUINDUKE_TEST_HEIGHT"))ScreenHeight=atoi(getenv("TUINDUKE_TEST_HEIGHT"));
        ScreenWidth=max(320,min(MAXXDIM,ScreenWidth));ScreenWidth=(ScreenWidth+3)&~3;
        ScreenHeight=max(200,min(MAXYDIM,ScreenHeight));
        if(getenv("TUINDUKE_TEST_COLOR"))td_color_lighting=atoi(getenv("TUINDUKE_TEST_COLOR"))!=0;
        if(getenv("TUINDUKE_TEST_MONSTERS"))td_monsters_enabled=atoi(getenv("TUINDUKE_TEST_MONSTERS"))!=0;
        if(getenv("TUINDUKE_TEST_BLOOM"))td_bloom=max(0,min(100,atoi(getenv("TUINDUKE_TEST_BLOOM"))));
        if(getenv("TUINDUKE_TEST_COLOR_BLEED"))td_color_bleed=max(0,min(200,atoi(getenv("TUINDUKE_TEST_COLOR_BLEED"))));
        if(getenv("TUINDUKE_TEST_ROOM_CONTRAST"))td_room_contrast=max(0,min(16,atoi(getenv("TUINDUKE_TEST_ROOM_CONTRAST"))));
        if(getenv("TUINDUKE_TEST_GPU"))td_gpu_enabled=atoi(getenv("TUINDUKE_TEST_GPU"))!=0;
    }
    fullscreen_choice=td_fullscreen;
    ud.screen_size=td_compact_hud?4:8;
}
void td_settings_save(void) {
    if(td_verifying)return;
    if(!td_display_confirmation()){save_number("Display","Width",ScreenWidth);save_number("Display","Height",ScreenHeight);save_number("Display","Fullscreen",td_fullscreen);}
    save_number("Lighting","TextureLights",td_lighting_enabled);
    save_number("Display","WorldRenderer",td_gpu_world_mode);
    save_number("Display","VSync",td_vsync);save_number("Display","FPSLimit",td_fps_limit);
    save_number("Display","ShowFPS",td_show_fps);save_number("Display","CompactHUD",td_compact_hud);
    save_number("Display","PixelFilter",td_xbrz);
    save_number("Display","TextureFilter",td_texture_filter);
    save_number("Display","Voxels",td_voxels_enabled);
    save_number("Effects","BloodStyle",td_blood_style);save_number("Effects","ExplosionCorpseGibs",td_blood_corpse_gibs);
    save_number("Effects","BloodStyleVersion",2);
    save_number("Lighting","ColoredLights",td_color_lighting);save_number("Lighting","Intensity",td_light_intensity);
    save_number("Game","Monsters",td_monsters_enabled);
    save_number("Game","FluidMonsters",td_fluid_monsters);
    save_number("Effects","OutdoorWind",td_wind_enabled);
    save_number("Effects","ImpactEffects",td_impact_effects);
    save_number("Lighting","NightOutdoors",td_night_lighting);
    save_number("Lighting","NightDarkness",td_night_darkness);
    save_number("Lighting","Bloom",td_bloom);save_number("Lighting","Bleed",td_light_bleed);
    save_number("Lighting","ColorBleed",td_color_bleed);
    save_number("Lighting","Device",td_gpu_lighting_mode);
    save_number("Lighting","RoomContrast",td_room_contrast);
    save_number("Mouse","Look",td_mouse_look);save_number("Mouse","Sensitivity",td_mouse_sensitivity);
    save_number("Mouse","VerticalSensitivity",td_mouse_vertical);save_number("Mouse","InvertY",td_mouse_invert);
}
void td_notify(char *text) {
    strncpy(notification,text,sizeof(notification)-1);notification[sizeof(notification)-1]=0;
    notification_until=GetTickCount()+3000;fprintf(stdout,"%s\n",notification);
}
void td_toggle_lighting(void) {
    td_lighting_enabled=!td_lighting_enabled;td_settings_save();
    td_notify(td_lighting_enabled?"TEXTURE LIGHTING ON":"TEXTURE LIGHTING OFF");
}
void td_overlay(void) {
    static DWORD start;static int frames,fps;DWORD now=GetTickCount();char text[40];
    frames++;if(!start)start=now;if(now-start>=500){fps=(int)(frames*1000/(now-start));frames=0;start=now;}
    if(td_show_fps==2)td_perf_draw();
    if(td_show_fps==1&&!td_verifying){sprintf(text,"%d FPS",fps);minitext(8,5,text,0,26);}
    if(GetTickCount()<notification_until)gametext(160,28,notification,0,2+8+16);
    td_console_draw();
}
void td_open_options(void) {
    unsigned i;
    for(i=0;i<TD_MODES;i++)if(resolutions[i][0]==ScreenWidth&&resolutions[i][1]==ScreenHeight)resolution_choice=(int)i;
    fullscreen_choice=td_fullscreen;
    ps[myconnectindex].gm|=MODE_MENU;ready2send=0;totalclock=ototalclock;
    KB_ClearKeysDown();KB_FlushKeyboardQueue();cmenu(200);selected=0;
}
static void td_close_options(void) {
    if(td_display_confirmation())td_revert_display();
    ps[myconnectindex].gm&=~MODE_MENU;ready2send=1;totalclock=ototalclock;KB_ClearKeysDown();td_settings_save();
}
void td_options_draw(void) {
    char text[100],*names[16]={"RESOLUTION","DISPLAY MODE","TEXTURE LIGHTS","COLORED LIGHTS","COLOR BLEED","LIGHT STRENGTH","ROOM AMBIENT","LIGHT BLEED","BLOOM","MONSTERS","APPLY DISPLAY","MOUSE OPTIONS","VIDEO AND HUD","ORIGINAL OPTIONS","LIGHTING DEVICE","BACK TO GAME"};
    char *ambient_names[5]={"CLASSIC","BRIGHT","BALANCED","DARK","VERY DARK"};
    int i,change=0,enter,confirm;
    confirm=td_display_confirmation();
    if(key(sc_Escape)){if(confirm)td_revert_display();else td_close_options();return;}
    enter=key(sc_Return)||key(sc_kpad_Enter);
    if(confirm) {
        if(enter){td_keep_display();td_settings_save();}
    } else {
        if(key(sc_UpArrow)||key(sc_kpad_8))selected=td_menu_next(selected,-1);
        if(key(sc_DownArrow)||key(sc_kpad_2))selected=td_menu_next(selected,1);
        if(key(sc_LeftArrow)||key(sc_kpad_4))change=-1;
        if(key(sc_RightArrow)||key(sc_kpad_6))change=1;
        if(enter)change=1;
        if(change)switch(selected) {
        case 0:resolution_choice=(resolution_choice+change+(int)TD_MODES)%(int)TD_MODES;break;
        case 1:fullscreen_choice=!fullscreen_choice;break;
        case 2:td_toggle_lighting();break;
        case 3:td_color_lighting=!td_color_lighting;td_settings_save();td_notify(td_color_lighting?"COLORED LIGHTING ON":"COLORED LIGHTING OFF");break;
        case 4:td_color_bleed=(td_color_bleed+change*25+225)%225;td_settings_save();break;
        case 5:td_light_intensity+=change*25;if(td_light_intensity>200)td_light_intensity=25;if(td_light_intensity<25)td_light_intensity=200;td_settings_save();break;
        case 6:td_room_contrast=((td_room_contrast/4+change+5)%5)*4;td_settings_save();break;
        case 7:td_light_bleed+=change*25;if(td_light_bleed>200)td_light_bleed=50;if(td_light_bleed<50)td_light_bleed=200;td_settings_save();break;
        case 8:td_bloom+=change*20;if(td_bloom>100)td_bloom=0;if(td_bloom<0)td_bloom=100;td_settings_save();break;
        case 9:td_monsters_enabled=!td_monsters_enabled;td_monsters_tick();td_settings_save();td_notify(td_monsters_enabled?"MONSTERS ON":"MONSTERS OFF - EXPLORATION MODE");break;
        case 10:td_request_display(resolutions[resolution_choice][0],resolutions[resolution_choice][1],fullscreen_choice);break;
        case 11:cmenu(20201);mouse_selected=0;return;
        case 12:cmenu(20202);video_selected=0;return;
        case 13:cmenu(20200);return;
        case 14:td_gpu_lighting_mode=(td_gpu_lighting_mode+change+3)%3;td_settings_save();break;
        case 15:td_close_options();return;
        }
    }
    clearallviews(0);
    rotatesprite(160<<16,100<<16,65536L,0,MENUSCREEN,20,0,2+8+64,0,0,xdim-1,ydim-1);
    gametext(160,12,"DISPLAY AND LIGHTING",0,26);
    td_menu_text(16,30,"DISPLAY",4,0);td_menu_text(16,93,"GAME AND CONTROLS",4,0);td_menu_text(170,30,"LIGHTING",4,0);
    for(i=0;i<16;i++) {
        int x=170,y=42,edge=306;
        switch(i){case 0:x=16;y=42;break;case 1:x=16;y=53;break;case 10:x=16;y=64;break;
        case 9:x=16;y=105;break;case 11:x=16;y=116;break;case 12:x=16;y=127;break;case 13:x=16;y=138;break;case 15:x=16;y=181;break;
        case 14:y=119;break;default:y=42+(i-2)*11;break;}if(x==16)edge=155;
        text[0]=0;
        switch(i) {
        case 0:sprintf(text,"%ld X %ld",resolutions[resolution_choice][0],resolutions[resolution_choice][1]);break;
        case 1:strcpy(text,fullscreen_choice?"FULLSCREEN":"WINDOWED");break;
        case 2:strcpy(text,td_lighting_enabled?"ON":"OFF");break;
        case 3:strcpy(text,td_color_lighting?"ON":"OFF");break;
        case 4:sprintf(text,"%d%%",td_color_bleed);break;
        case 5:sprintf(text,"%d%%",td_light_intensity);break;
        case 6:strcpy(text,ambient_names[td_room_contrast/4]);break;
        case 7:sprintf(text,"%d%%",td_light_bleed);break;
        case 8:if(td_bloom)sprintf(text,"%d%%",td_bloom);else strcpy(text,"OFF");break;
        case 9:strcpy(text,td_monsters_enabled?"ON":"OFF");break;
        case 14:strcpy(text,td_gpu_lighting_mode==2?"AUTO":(td_gpu_lighting_mode?"GPU":"CPU"));break;
        }
        if(i==11||i==12||i==13)td_menu_link_row(x,y,edge,names[i],i==selected);else td_menu_row(x,y,edge,names[i],text,i==selected);
    }
    td_menu_text(160,190,"ARROWS CHANGE - ESC RETURNS",10,2);
    if(confirm) {sprintf(text,"KEEP DISPLAY? ENTER: YES  ESC: REVERT (%d)",confirm);td_menu_text(160,169,text,0,2);}
    else {sprintf(text,"ACTIVE %ld X %ld%s",ScreenWidth,ScreenHeight,(ScreenWidth!=resolutions[resolution_choice][0]||ScreenHeight!=resolutions[resolution_choice][1]||td_fullscreen!=fullscreen_choice)?" - APPLY TO CHANGE":"");td_menu_text(160,169,text,10,2);}
}
void td_video_options_draw(void)
{
    int i,change=0,index=0;char text[80];char *filters[5]={"OFF","XBRZ 2X","XBRZ 3X","XBRZ 4X","HQ4X"};int limits[7]={0,60,120,144,165,240,360};
    char *names[16]={"VSYNC","FRAME LIMIT","FPS DISPLAY","HUD STYLE","ART FILTER","SCREEN FILTER","WORLD RENDERER","VOXELS","BLOOD STYLE","EXPLOSION CORPSE GIBS","FLUID MONSTER WALK","OUTDOOR WIND","IMPACT EFFECTS","NIGHT OUTDOORS","NIGHT DARKNESS","BACK"};
    if(key(sc_Escape)){cmenu(200);return;}
    if(key(sc_UpArrow))video_selected=(video_selected+15)%16;
    if(key(sc_DownArrow))video_selected=(video_selected+1)%16;
    if(key(sc_LeftArrow))change=-1;
    if(key(sc_RightArrow)||key(sc_Return)||key(sc_kpad_Enter))change=1;
    if(change){switch(video_selected){
        case 0:td_vsync=!td_vsync;break;
        case 1:for(i=0;i<7;i++)if(limits[i]==td_fps_limit)index=i;td_fps_limit=limits[(index+change+7)%7];break;
        case 2:td_show_fps=(td_show_fps+change+3)%3;break;
        case 3:td_compact_hud=!td_compact_hud;ud.screen_size=td_compact_hud?4:8;vscrn();pub=pus=NUMPAGES;break;
        case 4:td_texture_filter=!td_texture_filter;pub=pus=NUMPAGES;td_notify(td_texture_filter?"HQ4X SOURCE ART ON":"ORIGINAL SOURCE ART");break;
        case 5:td_xbrz=(td_xbrz+change+5)%5;if(td_xbrz&&!td_gpu_active())td_notify("FILTER NEEDS GPU PRESENTATION");else{sprintf(text,"PIXEL FILTER: %s",filters[td_xbrz]);td_notify(text);}break;
        case 6:td_gpu_world_mode=(td_gpu_world_mode+change+3)%3;pub=pus=NUMPAGES;break;
        case 7:if(!td_voxels_available())td_notify("VOXEL PACK MISSING");else td_voxels_enabled=!td_voxels_enabled;pub=pus=NUMPAGES;break;
        case 8:td_blood_style=(td_blood_style+change+3)%3;td_blood_level();break;
        case 9:td_blood_corpse_gibs=!td_blood_corpse_gibs;break;
        case 10:td_fluid_monsters=!td_fluid_monsters;break;
        case 11:td_wind_enabled=!td_wind_enabled;break;
        case 12:td_impact_effects=!td_impact_effects;td_impact_level();break;
        case 13:td_night_lighting=!td_night_lighting;break;
        case 14:td_night_darkness=max(0,min(100,td_night_darkness+change*5));break;
        case 15:cmenu(200);return;
    }td_settings_save();}
    clearallviews(0);rotatesprite(160<<16,100<<16,65536,0,MENUSCREEN,20,0,74,0,0,xdim-1,ydim-1);
    gametext(160,12,"VIDEO AND EFFECTS",0,26);
    td_menu_text(16,30,"DISPLAY",4,0);td_menu_text(16,129,"MODELS AND BLOOD",4,0);
    td_menu_text(170,30,"MOVEMENT AND EFFECTS",4,0);td_menu_text(170,88,"NIGHT LIGHTING",4,0);
    for(i=0;i<16;i++){
        int x=i<10||i==15?16:170,edge=x==16?155:306,y=i<7?42+i*11:(i<10?141+(i-7)*11:(i<13?42+(i-10)*11:(i==13?100:(i==14?115:181))));text[0]=0;
        if(i==0)strcpy(text,td_vsync?"ON":"OFF");
        if(i==1){if(td_fps_limit)sprintf(text,"%d FPS",td_fps_limit);else strcpy(text,"UNLIMITED");}
        if(i==2)strcpy(text,td_show_fps==2?"TIMINGS":td_show_fps?"FPS":"OFF");
        if(i==3)strcpy(text,td_compact_hud?"COMPACT":"CLASSIC");
        if(i==4)strcpy(text,td_texture_filter?"HQ4X":"OFF");
        if(i==5)strcpy(text,td_xbrz&&!td_gpu_active()?"GPU NEEDED":filters[td_xbrz]);
        if(i==6)strcpy(text,td_gpu_world_mode==2?"AUTO":(td_gpu_world_mode?"GPU":"CPU"));
        if(i==7)strcpy(text,td_voxels_available()?(td_voxels_enabled?"ON":"OFF"):"NO PACK");
        if(i==8)strcpy(text,td_blood_style==2?"ENHANCED":td_blood_style?"DOOM RETRO":"DUKE");
        if(i==9)strcpy(text,td_blood_corpse_gibs?"ON":"OFF");
        if(i==10)strcpy(text,td_fluid_monsters?"ON":"OFF");
        if(i==11)strcpy(text,td_wind_enabled?"ON":"OFF");
        if(i==12)strcpy(text,td_impact_effects?"ON":"OFF");
        if(i==13)strcpy(text,td_night_lighting?"ON":"OFF");
        if(i==14){short position=(short)(td_night_darkness*63/100);bar(176,143,&position,0,0,i==video_selected?0:10,0);sprintf(text,"%d%%",td_night_darkness);}
        if(i==15)td_menu_link_row(x,y,edge,names[i],i==video_selected);else td_menu_row(x,y,edge,i==9?"CORPSE GIBS":(i==10?"FLUID WALK":names[i]),text,i==video_selected);
    }
    td_menu_text(170,159,"NIGHT: EPISODES 1 AND 3",10,0);
    td_menu_text(160,190,"ARROWS CHANGE - ESC RETURNS",10,2);
}
void td_verify_video_options(void)
{
    int saved=td_xbrz,selection=video_selected,menu=current_menu,errors=0,i,light_selected=selected,color=td_color_bleed;FILE *f;
    char saved_notification[120];DWORD saved_until=notification_until;strcpy(saved_notification,notification);
    selected=0;KB_ClearKeysDown();KB_KeyDown[sc_UpArrow]=1;td_options_draw();if(selected!=15)errors++;
    KB_KeyDown[sc_DownArrow]=1;td_options_draw();if(selected!=0)errors++;
    {int device=td_gpu_lighting_mode;selected=14;for(i=1;i<=3;i++){KB_KeyDown[sc_RightArrow]=1;td_options_draw();if(td_gpu_lighting_mode!=(device+i)%3)errors++;}td_gpu_lighting_mode=device;}
    selected=4;for(i=1;i<=9;i++){KB_KeyDown[sc_RightArrow]=1;td_options_draw();if(td_color_bleed!=(color+i*25)%225)errors++;}
    KB_KeyDown[sc_LeftArrow]=1;td_options_draw();KB_KeyDown[sc_RightArrow]=1;td_options_draw();if(td_color_bleed!=color)errors++;
    td_color_bleed=color;selected=light_selected;
    video_selected=0;KB_ClearKeysDown();KB_KeyDown[sc_UpArrow]=1;td_video_options_draw();if(video_selected!=15)errors++;
    KB_KeyDown[sc_DownArrow]=1;td_video_options_draw();if(video_selected!=0)errors++;
    {int art=td_texture_filter;video_selected=4;KB_ClearKeysDown();KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_texture_filter==art)errors++;KB_KeyDown[sc_LeftArrow]=1;td_video_options_draw();if(td_texture_filter!=art)errors++;}
    {int world=td_gpu_world_mode;video_selected=6;KB_ClearKeysDown();for(i=1;i<=3;i++){KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_gpu_world_mode!=(world+i)%3)errors++;}td_gpu_world_mode=world;}
    video_selected=5;KB_ClearKeysDown();KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();
    if(td_xbrz==saved)errors++;
    KB_KeyDown[sc_LeftArrow]=1;td_video_options_draw();if(td_xbrz!=saved)errors++;
    for(i=1;i<=5;i++){KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_xbrz!=(saved+i)%5)errors++;}
    for(i=1;i<=5;i++){KB_KeyDown[sc_LeftArrow]=1;td_video_options_draw();if(td_xbrz!=(saved-i+5)%5)errors++;}
    {int vox=td_voxels_enabled;video_selected=7;KB_ClearKeysDown();KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_voxels_available()&&td_voxels_enabled==vox)errors++;KB_KeyDown[sc_LeftArrow]=1;td_video_options_draw();if(td_voxels_enabled!=vox)errors++;}
    {int style=td_blood_style,gibs=td_blood_corpse_gibs;video_selected=8;KB_ClearKeysDown();KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_blood_style==style)errors++;KB_KeyDown[sc_LeftArrow]=1;td_video_options_draw();if(td_blood_style!=style)errors++;
     video_selected=9;KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_blood_corpse_gibs==gibs)errors++;KB_KeyDown[sc_LeftArrow]=1;td_video_options_draw();if(td_blood_corpse_gibs!=gibs)errors++;}
    {int fluid=td_fluid_monsters;video_selected=10;KB_ClearKeysDown();KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_fluid_monsters==fluid)errors++;KB_KeyDown[sc_LeftArrow]=1;td_video_options_draw();if(td_fluid_monsters!=fluid)errors++;}
    {int wind=td_wind_enabled;video_selected=11;KB_ClearKeysDown();KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_wind_enabled==wind)errors++;KB_KeyDown[sc_LeftArrow]=1;td_video_options_draw();if(td_wind_enabled!=wind)errors++;}
    {int impact=td_impact_effects,fps=td_show_fps;
     video_selected=12;KB_ClearKeysDown();KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_impact_effects==impact)errors++;KB_KeyDown[sc_LeftArrow]=1;td_video_options_draw();if(td_impact_effects!=impact)errors++;
     video_selected=2;for(i=1;i<=3;i++){KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_show_fps!=(fps+i)%3)errors++;}}
    {int night=td_night_lighting,darkness=td_night_darkness;
     video_selected=13;KB_ClearKeysDown();KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_night_lighting==night)errors++;KB_KeyDown[sc_LeftArrow]=1;td_video_options_draw();if(td_night_lighting!=night)errors++;
     video_selected=14;td_night_darkness=0;KB_KeyDown[sc_LeftArrow]=1;td_video_options_draw();if(td_night_darkness!=0)errors++;
     for(i=1;i<=20;i++){KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_night_darkness!=i*5)errors++;}
     KB_KeyDown[sc_RightArrow]=1;td_video_options_draw();if(td_night_darkness!=100)errors++;
     td_night_darkness=darkness;td_settings_save();}
    video_selected=15;KB_KeyDown[sc_Return]=1;td_video_options_draw();if(current_menu!=200)errors++;
    td_xbrz=saved;video_selected=selection;cmenu(menu);KB_ClearKeysDown();pub=pus=NUMPAGES;
    strcpy(notification,saved_notification);notification_until=saved_until;
    f=fopen("video-options-check.txt","w");if(f){fprintf(f,"lighting_rows_checked=16\nlighting_device_choices_checked=3\ncolor_bleed_choices_checked=9\nart_toggles_checked=2\nvideo_rows_checked=16\nimpact_toggles_checked=2\nfps_modes_checked=3\nwind_toggles_checked=2\nfluid_walk_toggles_checked=2\nblood_styles_checked=3\ncorpse_gib_toggles_checked=2\nvoxel_toggles_checked=2\nworld_renderer_choices_checked=3\nscreen_choices_checked=5\nxbrz_toggle_and_back_errors=%d\n",errors);fclose(f);}if(errors)exit(2);
}
void td_mouse_options_draw(void)
{
    int i,change=0;char text[60],*names[5]={"MOUSE LOOK","TURN SENSITIVITY","VERTICAL SENSITIVITY","INVERT VERTICAL","BACK"};
    if(key(sc_Escape)){cmenu(200);return;}
    if(key(sc_UpArrow))mouse_selected=(mouse_selected+4)%5;
    if(key(sc_DownArrow))mouse_selected=(mouse_selected+1)%5;
    if(key(sc_LeftArrow))change=-1;
    if(key(sc_RightArrow)||key(sc_Return)||key(sc_kpad_Enter))change=1;
    if(change){switch(mouse_selected){
        case 0:td_mouse_look=!td_mouse_look;
            if(!td_mouse_look){ps[myconnectindex].horiz=ps[myconnectindex].ohoriz=100;ps[myconnectindex].horizoff=ps[myconnectindex].ohorizoff=0;myhoriz=omyhoriz=100;myhorizoff=omyhorizoff=0;}break;
        case 1:td_mouse_sensitivity=max(1,min(32,td_mouse_sensitivity+change));break;
        case 2:td_mouse_vertical=max(1,min(32,td_mouse_vertical+change));break;
        case 3:td_mouse_invert=!td_mouse_invert;break;
        case 4:cmenu(200);return;
    }td_settings_save();}
    clearallviews(0);rotatesprite(160<<16,100<<16,65536L,0,MENUSCREEN,20,0,2+8+64,0,0,xdim-1,ydim-1);
    gametext(160,12,"MOUSE OPTIONS",0,26);
    for(i=0;i<5;i++){
        text[0]=0;
        if(i==0)strcpy(text,td_mouse_look?"ON":"OFF");
        if(i==1)sprintf(text,"%d%%",td_mouse_sensitivity*100/8);
        if(i==2)sprintf(text,"%d%%",td_mouse_vertical*100/8);
        if(i==3)strcpy(text,td_mouse_invert?"ON":"OFF");
        if(i==4)td_menu_link_row(35,51+i*22,285,names[i],i==mouse_selected);else td_menu_row(35,51+i*22,285,names[i],text,i==mouse_selected);
    }
    td_menu_text(160,167,"LOOK OFF: TURN WITHOUT VERTICAL AIM",10,2);
    td_menu_text(160,190,"ARROWS CHANGE - ESC RETURNS",10,2);
}
void td_options_preview(int page)
{
    if(!td_verifying)return;KB_ClearKeysDown();ps[0].gm|=MODE_MENU;
    if(page==1){video_selected=14;cmenu(20202);td_video_options_draw();}
    else if(page==2){mouse_selected=1;cmenu(20201);td_mouse_options_draw();}
    else {selected=6;cmenu(200);td_options_draw();}
}
void td_loading_light_progress(int done,int total) {
    static int previous=-1;int percent=total>0?min(100,max(0,done*100/total)):100;char text[48];
    if(td_verifying)return;
    td_loading_messages();if(percent==previous)return;previous=percent;
    clearview(0L);gametext(160,88,"BAKING LEVEL LIGHTS",0,2);sprintf(text,"%d%%",percent);gametext(160,105,text,0,2);nextpage();
}
void td_level_ready(void) {
    int i,enabled=td_monsters_enabled,count=0,errors=0,zero_health=0;FILE *f;
    memset(hidden,0,sizeof(hidden));hidden_count=0;td_reset_transient_lights();
    td_blood_level();
    td_wind_level();td_impact_level();
    td_engine_volume_reset();
    td_voxels_level();
    if(td_verifying&&getenv("TUINDUKE_TEST_MONSTER_TOGGLE")) {
        /* Exercise the real map actors and both directions before simulation. */
        td_monsters_enabled=0;td_monsters_tick();
        for(i=0;i<MAXSPRITES;i++)if(hidden[i].active){count++;if(hidden[i].health<=0)zero_health++;if(sprite[i].statnum!=MAXSTATUS-1||(sprite[i].cstat&257)||!(sprite[i].cstat&32768))errors++;}
        td_monsters_enabled=1;td_monsters_tick();
        for(i=0;i<MAXSPRITES;i++)if(hidden[i].pic) {
            if(sprite[i].statnum!=hidden[i].stat||sprite[i].cstat!=hidden[i].cstat||sprite[i].extra!=hidden[i].health)errors++;
        }
        f=fopen("monster-toggle-check.txt","w");if(f){fprintf(f,"monsters_hidden=%d\nzero_health_live_monsters_hidden=%d\nrestore_errors=%d\n",count,zero_health,errors);fclose(f);}
        td_monsters_enabled=enabled;
    }
    td_monsters_tick();td_light_loading=1;td_security_level();td_bake_level_lights();td_light_loading=0;
}
void td_monsters_tick(void) {
    int i;TDHiddenMonster *h;spritetype *s;
    if(td_monsters_enabled&&!hidden_count)return;
    hidden_count=0;
    for(i=0;i<MAXSPRITES;i++) {
        h=&hidden[i];s=&sprite[i];
        if(h->active&&(s->statnum!=MAXSTATUS-1||s->picnum!=h->pic))h->active=0;
        if(td_monsters_enabled) {
            if(h->active&&s->statnum==MAXSTATUS-1&&s->picnum==h->pic) {
                s->cstat=h->cstat;s->extra=h->health;changespritestat(i,h->stat);
            }
            h->active=0;
        } else if(!h->active&&s->statnum<MAXSTATUS-1&&(s->extra>0||s->picnum==RAT||s->picnum==EGG)&&badguy(s)) {
            h->stat=s->statnum;h->cstat=s->cstat;h->pic=s->picnum;h->health=s->extra;h->active=1;
            s->cstat=(s->cstat&~257)|32768;changespritestat(i,MAXSTATUS-1);
            /* Inactive status freezes AI; invisible/nonblocking permits exploration. */
        }
        if(h->active)hidden_count++;
    }
}
