#ifndef TD_PCM_H
#define TD_PCM_H
typedef struct TDPCM {
    short *samples; /* Owned, interleaved signed 16-bit stereo. */
    unsigned long frames;
    unsigned rate;
} TDPCM;
int td_pcm_decode(const unsigned char *data,unsigned long length,TDPCM *output);
void td_pcm_free(TDPCM *sample);
#endif
