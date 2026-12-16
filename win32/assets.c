/* Locally owned Megaton artwork on original indexed Build tiles. GPL-2.0-or-later. */
#include "duke3d.h"
#include "weapon-motion.inc"
typedef struct {short w,h,left,top,right,bottom;long flags;unsigned char *pixels;} TDAsset;
static TDAsset assets[MAXTILES];
static void td_hud_fit_audit(void);
int td_steam_art=1,td_compact_hud=1;
int td_asset_tile(int tile)
{
    TDAsset *a;if(tile<0||tile>=MAXTILES||!td_steam_art)return 0;a=&assets[tile];if(!a->pixels)return 0;
    if(!waloff[tile]||tilesizx[tile]!=a->w||tilesizy[tile]!=a->h)allocatepermanenttile(tile,a->w,a->h);
    if(!waloff[tile])return 0;memcpy((void *)waloff[tile],a->pixels,(long)a->w*a->h);picanm[tile]=a->flags;td_texture_invalidate(tile);return 1;
}
void td_assets_load(void)
{
    FILE *f;char magic[4];unsigned long count,tile;unsigned short w,h;long x,y;int i,px,py;TDAsset *a;
    f=fopen("steam-art.bin","rb");if(!f)return;
    if(fread(magic,1,4,f)!=4||memcmp(magic,"TDAS",4)||fread(&count,4,1,f)!=1||count>128){fclose(f);return;}
    for(i=0;i<count;i++){
        if(fread(&tile,4,1,f)!=1||fread(&w,2,1,f)!=1||fread(&h,2,1,f)!=1||fread(&x,4,1,f)!=1||fread(&y,4,1,f)!=1)break;
        if(tile>=MAXTILES||!w||!h||w>2048||h>2048)break;
        a=&assets[tile];a->w=w;a->h=h;a->flags=((x&255)<<8)|((y&255)<<16);a->pixels=malloc((long)w*h);if(!a->pixels)break;
        if(fread(a->pixels,1,(long)w*h,f)!=(long)w*h){free(a->pixels);a->pixels=NULL;break;}
        a->left=a->top=0;a->right=w;a->bottom=h;
        if(tile>=6010&&tile<=6026){
            a->left=w;a->top=h;a->right=a->bottom=0;
            for(px=0;px<w;px++)for(py=0;py<h;py++)if(a->pixels[(long)px*h+py]!=255){
                a->left=min(a->left,px);a->top=min(a->top,py);a->right=max(a->right,px+1);a->bottom=max(a->bottom,py+1);
            }
        }
        td_asset_tile(tile);
    }
    fclose(f);fprintf(stdout,"Local Steam artwork: %d tiles loaded\n",i);
    if(td_verifying&&getenv("TUINDUKE_HUD_FIT_AUDIT"))td_hud_fit_audit();
}
static void td_hud_number(int x,int y,int value)
{
    char text[16];int i;sprintf(text,"%d",max(0,min(999,value)));
    for(i=0;text[i];i++)rotatesprite((x+i*6)<<16,y<<16,13107,0,6010+text[i]-'0',0,0,26,0,0,xdim-1,ydim-1);
}
/* Fixed-point UI coordinates; transparent source padding is not visible size. */
static long td_hud_fit(int tile,long left,long top,long width,long height,long *x,long *y)
{
    TDAsset *a=&assets[tile];long w=a->right-a->left,h=a->bottom-a->top,zoom;
    if(!a->pixels||w<=0||h<=0)return 0;
    zoom=min(width/w,height/h);
    *x=left+(width-w*zoom)/2-a->left*zoom;
    *y=top+(height-h*zoom)/2-a->top*zoom;
    return zoom;
}
static void td_hud_inventory_icon(int left,int item)
{
    long x,y,zoom;int tile=6019+item;
    zoom=td_hud_fit(tile,(left+92L)<<16,186L<<16,8L<<16,11L<<16,&x,&y);
    if(zoom)rotatesprite(x,y,zoom,0,tile,0,0,26,0,0,xdim-1,ydim-1);
}
static void td_hud_inventory_number(int left,int value)
{
    char text[16];int i,tile;long x=(left+119L)<<16,width=0,zoom=11796,gap=32768;
    sprintf(text,"%d",max(0,min(999,value)));
    for(i=0;text[i];i++){TDAsset *a=&assets[6010+text[i]-'0'];width+=(a->right-a->left)*zoom;if(i)width+=gap;}
    x-=width;
    for(i=0;text[i];i++){
        TDAsset *a;tile=6010+text[i]-'0';a=&assets[tile];
        rotatesprite(x-a->left*zoom,(190L<<16)-a->top*zoom,zoom,0,tile,0,0,26,0,0,xdim-1,ydim-1);
        x+=(a->right-a->left)*zoom+gap;
    }
}
static void td_hud_fit_audit(void)
{
    int item,errors=0,i,j,values[]={0,1,9,10,99,100,999};long x,y,z,width;char text[16];FILE *f;
    f=fopen("hud-item-fit-check.txt","w");
    for(item=1;item<=7;item++){
        TDAsset *a=&assets[6019+item];z=td_hud_fit(6019+item,0,0,8L<<16,11L<<16,&x,&y);
        if(!z||x+a->left*z<0||y+a->top*z<0||x+a->right*z>(8L<<16)||y+a->bottom*z>(11L<<16))errors++;
        if(f)fprintf(f,"item=%d source_visible=%dx%d scale=%ld ink_bounds=%ld,%ld,%ld,%ld\n",item,a->right-a->left,a->bottom-a->top,z,x+a->left*z,y+a->top*z,x+a->right*z,y+a->bottom*z);
    }
    for(i=0;i<7;i++){
        width=0;sprintf(text,"%d",values[i]);
        for(j=0;text[j];j++){TDAsset *a=&assets[6010+text[j]-'0'];width+=(a->right-a->left)*11796;if(j)width+=32768;}
        if(width>(17L<<16))errors++;
    }
    if(f){fprintf(f,"icons_checked=7\nnumber_width_cases=7\nerrors=%d\n",errors);fclose(f);}if(errors)exit(3);
}
static void td_hud_keycards(int left,int access)
{
    int i,count=0,pals[]={0,21,23};long x,width,zoom=49152,gap=3L<<16;
    access&=7;if(!access)return;
    for(i=0;i<3;i++)if(access&(1<<i))count++;
    width=(long)tilesizx[ACCESS_ICON]*zoom;
    x=((320L-left)<<16)-count*width-(count-1)*gap;
    for(i=0;i<3;i++)if(access&(1<<i)){
        rotatesprite(x,7L<<16,zoom,0,ACCESS_ICON,0,pals[i],26,0,0,xdim-1,ydim-1);
        x+=width+gap;
    }
}
int td_draw_compact_hud(int snum)
{
    struct player_struct *p=&ps[snum];int left,weapon,armor,amount;
    struct player_struct preview;
    if(!td_compact_hud||!td_steam_art||!assets[6000].pixels)return 0;
    if(td_verifying&&getenv("TUINDUKE_TEST_HUD_ITEM")){
        preview=*p;preview.inven_icon=max(1,min(7,atoi(getenv("TUINDUKE_TEST_HUD_ITEM"))));
        preview.firstaid_amount=100;preview.steroids_amount=400;preview.holoduke_amount=2400;
        preview.jetpack_amount=1600;preview.heat_amount=1200;preview.scuba_amount=6400;preview.boot_amount=200;p=&preview;
    }
    if(td_verifying&&getenv("TUINDUKE_TEST_HUD_KEYS")){
        if(p!=&preview)preview=*p;preview.got_access=atoi(getenv("TUINDUKE_TEST_HUD_KEYS"))&7;p=&preview;
    }
    left=160-scale(xdim,160,td_ui_width(xdim))+6;weapon=p->curr_weapon==HANDREMOTE_WEAPON?HANDBOMB_WEAPON:p->curr_weapon;
    rotatesprite(left<<16,178<<16,13107,0,6000,0,0,26,0,0,xdim-1,ydim-1);
    rotatesprite((left+28)<<16,178<<16,13107,0,6001,0,0,26,0,0,xdim-1,ydim-1);
    td_hud_number(left+3,186,p->last_extra);td_hud_number(left+31,186,p->ammo_amount[weapon]);
    armor=p->shield_amount;minitext(left+59,180,"ARMOR",0,26);td_hud_number(left+60,187,armor);
    if(p->inven_icon>=1&&p->inven_icon<=7){
        rotatesprite((left+89)<<16,178<<16,13107,0,6002,0,0,26,0,0,xdim-1,ydim-1);
        td_hud_inventory_icon(left,p->inven_icon);
        amount=0;switch(p->inven_icon){case 1:amount=p->firstaid_amount;break;case 2:amount=(p->steroids_amount+3)/4;break;case 3:amount=(p->holoduke_amount+15)/24;break;case 4:amount=(p->jetpack_amount+15)/16;break;case 5:amount=p->heat_amount/12;break;case 6:amount=(p->scuba_amount+63)/64;break;case 7:amount=p->boot_amount/2;break;}
        td_hud_inventory_number(left,amount);
    }
    td_hud_keycards(left,p->got_access);
    return 1;
}
