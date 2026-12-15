#include "td_pcm.h"
#include <stdlib.h>
#include <string.h>
static unsigned td_u16(const unsigned char *p) {return p[0]|((unsigned)p[1]<<8);}
static unsigned long td_u32(const unsigned char *p) {return p[0]|((unsigned long)p[1]<<8)|((unsigned long)p[2]<<16)|((unsigned long)p[3]<<24);}
void td_pcm_free(TDPCM *s) {free(s->samples);memset(s,0,sizeof(*s));}
static int td_append(TDPCM *s,const unsigned char *bytes,unsigned long count,unsigned rate,unsigned bits,unsigned channels)
{
    unsigned long frames,i,total;unsigned framebytes;short *expanded;int left,right;
    if((bits!=8&&bits!=16)||(channels!=1&&channels!=2)||rate<1000||rate>192000)return 0;
    if(s->frames&&s->rate!=rate)return 0;
    framebytes=(bits/8)*channels;if(count%framebytes)return 0;
    frames=count/framebytes;if(frames>8000000UL-s->frames)return 0;
    total=s->frames+frames;if(!frames)return 1;
    expanded=(short *)realloc(s->samples,total*2*sizeof(short));if(!expanded)return 0;
    s->samples=expanded;s->rate=rate;
    for(i=0;i<frames;i++) {
        if(bits==8) {left=((int)bytes[i*framebytes]-128)*256;right=channels==2?((int)bytes[i*framebytes+1]-128)*256:left;}
        else {left=(short)td_u16(bytes+i*framebytes);right=channels==2?(short)td_u16(bytes+i*framebytes+2):left;}
        expanded[(s->frames+i)*2]=(short)left;expanded[(s->frames+i)*2+1]=(short)right;
    }
    s->frames=total;return 1;
}
static int td_wav(const unsigned char *p,unsigned long length,TDPCM *s)
{
    unsigned long at=12,n,end,data_at=0,data_length=0;unsigned format=0,channels=0,bits=0,rate=0;
    if(length<12||memcmp(p,"RIFF",4)||memcmp(p+8,"WAVE",4))return 0;
    if(td_u32(p+4)>length-8)return 0;end=td_u32(p+4)+8;
    while(at<=end&&end-at>=8) {
        n=td_u32(p+at+4);if(n>end-at-8)return 0;
        if(!memcmp(p+at,"fmt ",4)) {
            if(n<16)return 0;format=td_u16(p+at+8);channels=td_u16(p+at+10);
            rate=(unsigned)td_u32(p+at+12);bits=td_u16(p+at+22);
        } else if(!memcmp(p+at,"data",4)){data_at=at+8;data_length=n;}
        at+=8+n+(n&1);
    }
    return format==1&&data_at&&td_append(s,p+data_at,data_length,rate,bits,channels)&&s->frames;
}
static int td_voc(const unsigned char *p,unsigned long length,TDPCM *s)
{
    unsigned long at,n;unsigned type,rate=0,bits=8,channels=1,codec=0,extended=0;
    if(length<26||memcmp(p,"Creative Voice File\032",20))return 0;
    at=td_u16(p+20);if(at<26||at>length)return 0;
    while(at<length) {
        type=p[at++];if(!type)break;if(length-at<3)return 0;
        n=p[at]|((unsigned long)p[at+1]<<8)|((unsigned long)p[at+2]<<16);at+=3;
        if(n>length-at)return 0;
        if(type==1) {
            if(n<2||p[at+1]!=0)return 0;
            if(!extended){rate=1000000U/(256-p[at]);channels=1;bits=8;}
            extended=0;if(!td_append(s,p+at+2,n-2,rate,bits,channels))return 0;
        } else if(type==2) {
            if(!rate||!td_append(s,p+at,n,rate,bits,channels))return 0;
        } else if(type==8) {
            if(n<4||p[at+2]!=0)return 0;channels=(unsigned)p[at+3]+1;bits=8;
            rate=(unsigned)(256000000UL/(65536UL-td_u16(p+at))/channels);extended=1;
        } else if(type==9) {
            if(n<12)return 0;rate=(unsigned)td_u32(p+at);bits=p[at+4];channels=p[at+5];codec=td_u16(p+at+6);
            if(!((bits==8&&codec==0)||(bits==16&&codec==4)))return 0;
            if(!td_append(s,p+at+12,n-12,rate,bits,channels))return 0;
        } else if(type==3) {
            unsigned long frames;unsigned char *silence;
            if(n<3)return 0;frames=td_u16(p+at)+1;rate=1000000U/(256-p[at+2]);bits=8;channels=1;
            silence=(unsigned char *)malloc(frames);if(!silence)return 0;memset(silence,128,frames);
            type=td_append(s,silence,frames,rate,8,1);free(silence);if(!type)return 0;
        } else if(type!=4&&type!=5&&type!=6&&type!=7)return 0;
        at+=n;
    }
    return s->frames>0;
}
int td_pcm_decode(const unsigned char *p,unsigned long length,TDPCM *s)
{
    int ok;memset(s,0,sizeof(*s));if(!p||length<4)return 0;
    ok=!memcmp(p,"RIFF",4)?td_wav(p,length,s):td_voc(p,length,s);
    if(!ok)td_pcm_free(s);return ok;
}
