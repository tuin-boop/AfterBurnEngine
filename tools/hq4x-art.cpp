// HQ4x pattern/LUT asset reconstruction. Original implementation GPL-2.0-or-later.
// Algorithm and LUT: Stepin/Zemek/Blok, LGPL-2.1-or-later; see win32/shaders.
#include <cstdio>
#include <cstdint>
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>
#include <cstring>
struct Color { double r,g,b,y,u,v; };
struct Record { uint16_t w,h;uint32_t hash,wrap,clamp; };
static Color colors[256];static unsigned char nearest[64*64*64],lut[256*256*4];
static uint32_t hash_bytes(const unsigned char *p,size_t n){uint32_t h=2166136261u;while(n--)h=(h^*p++)*16777619u;return h;}
static bool diff(int a,int b){if(a==255||b==255)return a!=b;auto &x=colors[a];auto &y=colors[b];return fabs(x.y-y.y)>.188232422||fabs(x.u-y.u)>.0274505615||fabs(x.v-y.v)>.0235290527;}
static std::vector<unsigned char> upscale(const std::vector<unsigned char>&src,int w,int h,bool wrap){
 std::vector<unsigned char> out(size_t(w)*h*16);
 auto at=[&](int x,int y){if(wrap){x=(x+w)%w;y=(y+h)%h;}else{x=std::max(0,std::min(w-1,x));y=std::max(0,std::min(h-1,y));}return int(src[x*h+y]);};
 for(int x=0;x<w;x++)for(int y=0;y<h;y++){
  int p[9],n=0;for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++)p[n++]=at(x+dx,y+dy);
  int pattern=0,cross=0,neighbors[]={0,1,2,3,5,6,7,8},a[]={3,1,7,5},b[]={1,5,3,7};
  for(int k=0;k<8;k++)if(diff(p[4],p[neighbors[k]]))pattern|=1<<k;
  for(int k=0;k<4;k++)if(diff(p[a[k]],p[b[k]]))cross|=1<<k;
  for(int sy=0;sy<4;sy++)for(int sx=0;sx<4;sx++){
   int qx=sx<2?-1:1,qy=sy<2?-1:1,c[]={p[4],at(x+qx,y+qy),at(x+qx,y),at(x,y+qy)};
   const auto *weights=lut+((cross*16+sy*4+sx)*256+pattern)*4;
   int total=0,opaque=0,first=-1;double r=0,g=0,blue=0;bool same=true;
   for(int k=0;k<4;k++){int weight=weights[k];total+=weight;if(!weight||c[k]==255)continue;opaque+=weight;
    if(first<0)first=c[k];else if(first!=c[k])same=false;r+=colors[c[k]].r*weight;g+=colors[c[k]].g*weight;blue+=colors[c[k]].b*weight;}
   int result=255;
   if(opaque&&opaque*2>=total){if(same)result=first;else{
    int rr=std::max(0,std::min(63,int(r/opaque/4+.5))),gg=std::max(0,std::min(63,int(g/opaque/4+.5))),bb=std::max(0,std::min(63,int(blue/opaque/4+.5)));
    result=nearest[(rr<<12)|(gg<<6)|bb];}}
   out[(x*4+sx)*(h*4)+y*4+sy]=(unsigned char)result;
  }
 }
 return out;
}
int main(int argc,char **argv){
 if(argc!=4)return 2;FILE *in=fopen(argv[1],"rb"),*lookup=fopen(argv[2],"rb"),*out=fopen(argv[3],"wb+");if(!in||!lookup||!out)return 3;
 unsigned char palette[768];uint32_t count;if(fread(palette,1,768,in)!=768||fread(&count,4,1,in)!=1||fread(lut,1,sizeof(lut),lookup)!=sizeof(lut))return 4;fclose(lookup);
 for(int i=0;i<256;i++){double r=palette[i*3]*4.0,g=palette[i*3+1]*4.0,b=palette[i*3+2]*4.0;colors[i]={r,g,b,(.299072266*r+.586914062*g+.114013672*b)/255,(-.168945312*r-.331054688*g+.5*b)/255,(.5*r-.418945312*g-.0809936523*b)/255};}
 for(int r=0;r<64;r++)for(int g=0;g<64;g++)for(int b=0;b<64;b++){
  int best=0;double distance=1e30;for(int c=0;c<255;c++){double dr=r*4-colors[c].r,dg=g*4-colors[c].g,db=b*4-colors[c].b,d=dr*dr+dg*dg+db*db;if(d<distance){distance=d;best=c;}}
  nearest[(r<<12)|(g<<6)|b]=(unsigned char)best;
 }
 std::vector<Record> directory(9216);uint32_t palhash=hash_bytes(palette,765),slots=9216;fwrite("TDH4",1,4,out);fwrite(&slots,4,1,out);fwrite(&palhash,4,1,out);fwrite(directory.data(),sizeof(Record),slots,out);
 for(uint32_t n=0;n<count;n++){
  uint32_t tile;uint16_t w,h;if(fread(&tile,4,1,in)!=1||fread(&w,2,1,in)!=1||fread(&h,2,1,in)!=1||tile>=slots||!w||!h)return 5;
  std::vector<unsigned char> pixels(size_t(w)*h);if(fread(pixels.data(),1,pixels.size(),in)!=pixels.size())return 6;
  auto &record=directory[tile];record.w=w;record.h=h;record.hash=hash_bytes(pixels.data(),pixels.size());
  for(int edge=0;edge<2;edge++){auto filtered=upscale(pixels,w,h,edge==0);uint32_t position=(uint32_t)ftell(out);if(edge==0)record.wrap=position;else record.clamp=position;fwrite(filtered.data(),1,filtered.size(),out);}
 }
 fseek(out,12,SEEK_SET);fwrite(directory.data(),sizeof(Record),slots,out);fclose(in);fclose(out);printf("HQ4x source artwork: %u tiles, wrapping and clamped edges\n",count);return 0;
}
