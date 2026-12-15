/* Native replacements for VES2.H platform state. Drawing stays in ENGINE.C/A.ASM. */
#ifndef TD_VIDEO_H
#define TD_VIDEO_H
static char *screen = 0;
long xres, yres, bytesperline, frameplace, imageSize, maxpages=1;
long buffermode, origbuffermode, linearmode;
char permanentupdate, vgacompatible;
short visualpagelookup[64][2];
long activepagelookup[64], globlinplace;
long validmodecnt, validmodexdim[256], validmodeydim[256];
int setvesa(long width,long height);
int uninitvesa(void);
int setactivepage(long page);
int setvisualpage(long page);
int VBE_setPalette(long start,long count,char *colors);
int VBE_getPalette(long start,long count,char *colors);
int getvalidvesamodes(void);
void td_pump(void);
void td_present(void);
#endif
