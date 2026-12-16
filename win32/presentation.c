/* Optional glow over the original indexed renderer. Base pixels stay sharp.
   New code GPL-2.0-or-later. All processing happens before the window blit. */
#include <stdlib.h>
#include <string.h>
#include "duke3d.h"

int td_bloom=40;
static unsigned long *output;
static int *glow,*scratch,*soft;
static long allocated_width,allocated_height;
static int bloom_gain[4097],gain_strength=-1;

static void blur(int *src,int *dst,int w,int h,int radius,int vertical)
{
    int line,c,k,sum,lo,hi,p,base,step,length=vertical?h:w,lines=vertical?w:h;
    step=vertical?w*3:3;
    for(line=0;line<lines;line++)for(c=0;c<3;c++) {
        base=(vertical?line*3:line*w*3)+c;sum=0;
        for(k=0;k<=radius&&k<length;k++)sum+=src[base+k*step];
        for(p=0;p<length;p++) {
            lo=max(0,p-radius);hi=min(length-1,p+radius);
            dst[base+p*step]=sum/(hi-lo+1);
            if(p-radius>=0)sum-=src[base+(p-radius)*step];
            if(p+radius+1<length)sum+=src[base+(p+radius+1)*step];
        }
    }
}
unsigned long *td_process_frame(unsigned char *pixels,unsigned char *pal,long width,long height,int world_bottom,int effects)
{
    int x,y,p,q,c,w=(width+3)/4,h=(height+3)/4,r,g,b,high,low,threshold,weight;
    int lookup[256][3],emission[256][3],fx,fy,ix,iy,nextx,nexty,a,v;
    unsigned long packed[256];
    long count=width*height;unsigned long color;
    if(width!=allocated_width||height!=allocated_height) {
        free(output);free(glow);free(scratch);free(soft);
        output=malloc(count*4);glow=calloc(w*h*3,sizeof(int));scratch=calloc(w*h*3,sizeof(int));soft=calloc(w*h*3,sizeof(int));
        allocated_width=width;allocated_height=height;
    }
    if(!output||!glow||!scratch||!soft)return NULL;
    for(p=0;p<256;p++){
        r=lookup[p][0]=pal[p*4+2]*4;g=lookup[p][1]=pal[p*4+1]*4;b=lookup[p][2]=pal[p*4]*4;
        packed[p]=(r<<16)|(g<<8)|b;
        high=max(r,max(g,b));low=min(r,min(g,b));threshold=(high-low>64)?112:196;
        weight=high>threshold?(high-threshold)*256/(256-threshold):0;
        if(high-low<=64&&high>230)weight=weight*(256+(high-230)*2)/256;
        emission[p][0]=r*weight/(256*16);emission[p][1]=g*weight/(256*16);emission[p][2]=b*weight/(256*16);
    }
    for(p=0;p<count;p++)output[p]=packed[pixels[p]];
    if(!effects||!td_lighting_enabled||td_bloom<=0)return output;
    if(gain_strength!=td_bloom){for(p=0;p<=4096;p++)bloom_gain[p]=p*td_bloom/(16*100);gain_strength=td_bloom;}
    memset(glow,0,w*h*3*sizeof(int));world_bottom=min(height-1,world_bottom);
    for(y=0;y<=world_bottom;y++)for(x=0;x<width;x++) {
        p=pixels[y*width+x];q=((y/4)*w+x/4)*3;
        glow[q]+=emission[p][0];glow[q+1]+=emission[p][1];glow[q+2]+=emission[p][2];
    }
    blur(glow,scratch,w,h,2,0);blur(scratch,soft,w,h,2,1);
    blur(soft,scratch,w,h,4,0);blur(scratch,glow,w,h,4,1);
    for(p=0;p<w*h*3;p++)glow[p]=(soft[p]*7+glow[p]*3)/10;
    for(y=0;y<=world_bottom;y++)for(x=0;x<width;x++) {
        ix=x/4;iy=y/4;fx=x&3;fy=y&3;nextx=min(w-1,ix+1);nexty=min(h-1,iy+1);
        color=0;p=pixels[y*width+x];
        for(c=0;c<3;c++) {
            a=glow[(iy*w+ix)*3+c]*(4-fx)*(4-fy)+glow[(iy*w+nextx)*3+c]*fx*(4-fy)
              +glow[(nexty*w+ix)*3+c]*(4-fx)*fy+glow[(nexty*w+nextx)*3+c]*fx*fy;
            v=lookup[p][c]+bloom_gain[min(4096,a)];color=(color<<8)|min(255,v);
        }
        output[y*width+x]=color;
    }
    return output;
}
