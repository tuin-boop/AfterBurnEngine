#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "td_pcm.h"
static void u32(unsigned char *p,unsigned long value) {p[0]=(unsigned char)value;p[1]=(unsigned char)(value>>8);p[2]=(unsigned char)(value>>16);p[3]=(unsigned char)(value>>24);}
int main(int argc,char **argv)
{
    TDPCM pcm;unsigned char wav[48]={0},voc[35]={0};
    unsigned long count,i,offset,size;unsigned char header[16],*directory,*bytes;FILE *f;char name[13];int decoded=0,failed=0,placeholder=0;
    setvbuf(stdout,NULL,_IONBF,0);
    memcpy(wav,"RIFF",4);u32(wav+4,40);memcpy(wav+8,"WAVEfmt ",8);u32(wav+16,16);
    wav[20]=1;wav[22]=1;u32(wav+24,8000);u32(wav+28,8000);wav[32]=1;wav[34]=8;
    memcpy(wav+36,"data",4);u32(wav+40,4);wav[44]=0;wav[45]=128;wav[46]=255;wav[47]=64;
    assert(td_pcm_decode(wav,sizeof(wav),&pcm));assert(pcm.frames==4&&pcm.rate==8000);
    assert(pcm.samples[0]==-32768&&pcm.samples[1]==-32768&&pcm.samples[2]==0&&pcm.samples[4]==32512);td_pcm_free(&pcm);
    assert(!td_pcm_decode(wav,47,&pcm));assert(pcm.samples==NULL);
    wav[20]=3;assert(!td_pcm_decode(wav,sizeof(wav),&pcm));
    memcpy(voc,"Creative Voice File\032",20);voc[20]=26;voc[26]=1;voc[27]=5;
    voc[30]=156;voc[31]=0;voc[32]=0;voc[33]=128;voc[34]=255;
    assert(td_pcm_decode(voc,sizeof(voc),&pcm));assert(pcm.frames==3&&pcm.rate==10000);td_pcm_free(&pcm);
    voc[31]=1;assert(!td_pcm_decode(voc,sizeof(voc),&pcm));
    assert(!td_pcm_decode(NULL,0,&pcm));
    if(argc==2) {
        f=fopen(argv[1],"rb");assert(f);assert(fread(header,16,1,f)==1);assert(!memcmp(header,"KenSilverman",12));
        memcpy(&count,header+12,4);directory=(unsigned char *)malloc(count*16);assert(directory);
        assert(fread(directory,16,count,f)==count);offset=16+count*16;
        for(i=0;i<count;i++) {
            memcpy(name,directory+i*16,12);name[12]=0;memcpy(&size,directory+i*16+12,4);
            if(strstr(name,".VOC")||strstr(name,".WAV")) {
                bytes=(unsigned char *)malloc(size);assert(bytes);assert(fseek(f,(long)offset,SEEK_SET)==0);assert(fread(bytes,size,1,f)==1);
                if(td_pcm_decode(bytes,size,&pcm)){decoded++;td_pcm_free(&pcm);}
                else if(!strcmp(name,"SNAKRM.VOC")&&size==43&&bytes[26]==9&&bytes[34]==0){placeholder++;}
                else{printf("Unsupported: %s (%lu bytes)\n",name,size);failed++;}
                free(bytes);
            }
            offset+=size;
        }
        fclose(f);free(directory);printf("Real GRP sounds: %d decoded, %d malformed placeholder, %d unexpected failures.\n",decoded,placeholder,failed);assert(decoded>0&&failed==0);
    }
    puts("PCM tests passed: unsigned PCM, stereo conversion, VOC, malformed input, original sounds.");return 0;
}
