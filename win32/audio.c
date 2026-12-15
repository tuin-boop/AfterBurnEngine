/* Native WinMM stereo mixer. Completion callbacks run on the game thread.
   New platform code: GPL-2.0-or-later. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <math.h>
#include <process.h>
#include "duke3d.h"
#include "td_pcm.h"
#define TD_VOICES 64
#define TD_BUFFERS 4
#define TD_FRAMES 1024
#define TD_RATE 44100
#define TD_CALLBACKS 1024
typedef struct {
    int handle,priority,loop;TDPCM sample;
    double position,step,left,right;unsigned long callback;
} TDVoice;
static TDVoice voices[TD_VOICES];
static HWAVEOUT td_audio_device;
static WAVEHDR headers[TD_BUFFERS];
static short buffers[TD_BUFFERS][TD_FRAMES*2];
static CRITICAL_SECTION mutex;
static HANDLE event,thread;
static volatile int active;
static int initialized,serial,volume=192,reverse_stereo;
static void (*completion)(unsigned long);
static unsigned long callbacks[TD_CALLBACKS],callback_read,callback_write;
static unsigned long submitted,played,nonzero;
static int audio_mix_reference;
static unsigned long underruns,write_errors;
static unsigned long invalid_audio;
static int td_audio_finite(double value){union {double d;unsigned long bits[2];} u;u.d=value;return (u.bits[1]&0x7ff00000UL)!=0x7ff00000UL;}
static unsigned short td_audio_fpstatus(void);
#pragma aux td_audio_fpstatus = "fnstsw ax" value [ax] modify exact [ax];
static void td_audio_invalid(const char *where){if(invalid_audio++<8)printf("Invalid audio parameters at %s; x87_status=%04x\n",where,td_audio_fpstatus());}
static LARGE_INTEGER audio_frequency;
static LONGLONG main_lock_wait_ticks,mix_pass_ticks;
static unsigned long td_audio_us(LONGLONG ticks){return audio_frequency.QuadPart>0?(unsigned long)(ticks*1000000/audio_frequency.QuadPart):0;}
static void td_audio_enter(void)
{
    LARGE_INTEGER start,end;LONGLONG wait;
    QueryPerformanceCounter(&start);EnterCriticalSection(&mutex);QueryPerformanceCounter(&end);wait=end.QuadPart-start.QuadPart;
    if(wait>main_lock_wait_ticks)main_lock_wait_ticks=wait;
}
static volatile DWORD audio_progress;
static const char * volatile audio_stage="not started";
void td_audio_diagnostics(void *file)
{
    FILE *f=file;
    fprintf(f,"Audio initialized=%d active=%d stage=%s idle_ms=%lu submitted=%lu completed=%lu voices=%d callbacks=%lu/%lu underruns=%lu write_errors=%lu callback_wait_us=%lu worker_pass_us=%lu\n",initialized,active,audio_stage,GetTickCount()-audio_progress,submitted,played,serial,callback_read,callback_write,underruns,write_errors,td_audio_us(main_lock_wait_ticks),td_audio_us(mix_pass_ticks));
}
static FILE *recording;
static unsigned long recording_bytes;
int MUSIC_ErrorCode;
static int music_volume=128,music_loop,music_open;
static char music_path[1024];
static unsigned long music_length;
static DWORD previous_midi_volume;
static int have_midi_volume;

static void td_voice_end(TDVoice *v) {
    if(!v->handle)return;
    callbacks[(callback_write++)%TD_CALLBACKS]=v->callback;
    td_pcm_free(&v->sample);v->handle=0;
}
static TDVoice *td_voice(int handle) {
    int i;for(i=0;i<TD_VOICES;i++)if(voices[i].handle==handle)return &voices[i];return NULL;
}
static void td_pan(TDVoice *v,int angle,int distance) {
    double pan=sin((angle&31)*6.283185307179586/32.0),gain=(255-min(255,max(0,distance)))/255.0;
    if(reverse_stereo)pan=-pan;
    v->left=gain*(pan>0?1-pan:1);v->right=gain*(pan<0?1+pan:1);
    if(!td_audio_finite(v->left)||!td_audio_finite(v->right))td_audio_invalid("pan");
}
static void td_mix(short *out) {
    int frame,i;long l,r;double left,right,gain=volume/255.0;TDVoice *v;unsigned long pos,next;double fraction,a,b;
    TDVoice *live[TD_VOICES];int count=0;
    /* Preserve voice accumulation order without scanning 64 empty slots for
       every output sample. Completed voices remain in this small list until
       the next buffer; their handle check below skips them safely. */
    for(i=0;i<TD_VOICES;i++){
        v=&voices[i];if(v->handle&&(!td_audio_finite(v->position)||!td_audio_finite(v->step)||!td_audio_finite(v->left)||!td_audio_finite(v->right)||!v->sample.frames||!v->sample.samples)){td_audio_invalid("mixer voice");td_voice_end(v);}
        if(audio_mix_reference||v->handle)live[count++]=v;
    }
    if(!count){memset(out,0,sizeof(buffers[0]));return;}
    for(frame=0;frame<TD_FRAMES;frame++) {
        left=right=0;
        for(i=0;i<count;i++) {
            v=live[i];if(!v->handle)continue;
            if(v->position>=v->sample.frames) {
                if(v->loop)v->position=fmod(v->position,(double)v->sample.frames);
                else {td_voice_end(v);continue;}
            }
            pos=(unsigned long)v->position;next=pos+1;
            if(next>=v->sample.frames)next=v->loop?0:pos;
            fraction=v->position-pos;
            a=v->sample.samples[pos*2];b=v->sample.samples[next*2];left+=(a+(b-a)*fraction)*v->left;
            a=v->sample.samples[pos*2+1];b=v->sample.samples[next*2+1];right+=(a+(b-a)*fraction)*v->right;
            v->position+=v->step;
        }
        l=(long)(left*gain);r=(long)(right*gain);l=max(-32768,min(32767,l));r=max(-32768,min(32767,r));
        out[frame*2]=(short)l;out[frame*2+1]=(short)r;if(l||r)nonzero++;
    }
}
static void td_audio_mix_verify(void)
{
    short reference[TD_FRAMES*2];unsigned long saved_nonzero=nonzero,saved_read=callback_read,saved_write=callback_write,expected_nonzero=0,expected_callbacks=0;
    unsigned long ref_callbacks[TD_VOICES];short *expected;int pass,i,j,block,errors=0;FILE *f;
    if(!td_verifying||!getenv("TUINDUKE_AUDIO_MIX_AUDIT"))return;
    expected=malloc(8*sizeof(reference));if(!expected)exit(3);
    for(pass=0;pass<2;pass++){
        memset(voices,0,sizeof(voices));callback_read=callback_write=0;nonzero=0;audio_mix_reference=pass==0;
        for(i=0;i<4;i++){
            TDVoice *v=&voices[i*7];v->handle=i+1;v->callback=i;v->sample.frames=i==0?17:i==1?31:12000;v->sample.rate=TD_RATE;
            v->sample.samples=malloc(v->sample.frames*4);if(!v->sample.samples)exit(3);
            for(j=0;j<v->sample.frames*2;j++)v->sample.samples[j]=(short)((j*7919+i*1009)%60001-30000);
            v->step=i==0?1.75:i==1?2.5:i==2?0.375:1.125;v->loop=i==1;v->position=0.25*i;v->left=0.3+i*0.17;v->right=0.9-i*0.13;
        }
        for(block=0;block<8;block++){
            td_mix(reference);
            if(pass==0)memcpy(expected+block*TD_FRAMES*2,reference,sizeof(reference));
            else if(memcmp(expected+block*TD_FRAMES*2,reference,sizeof(reference)))errors++;
        }
        if(pass==0){expected_nonzero=nonzero;expected_callbacks=callback_write;memcpy(ref_callbacks,callbacks,callback_write*sizeof(unsigned long));}
        else if(nonzero!=expected_nonzero||callback_write!=expected_callbacks||memcmp(ref_callbacks,callbacks,callback_write*sizeof(unsigned long)))errors++;
        for(i=0;i<TD_VOICES;i++)td_pcm_free(&voices[i].sample);
    }
    free(expected);memset(voices,0,sizeof(voices));audio_mix_reference=0;nonzero=saved_nonzero;callback_read=saved_read;callback_write=saved_write;
    f=fopen("audio-mix-check.txt","w");if(f){fprintf(f,"stereo_samples_compared=16384\nloop_fractional_pitch_and_completion_checked=1\nerrors=%d\n",errors);fclose(f);}if(errors)exit(3);
}
static unsigned __stdcall td_audio_worker(void *unused) {
    int i,done;LARGE_INTEGER start,end;LONGLONG duration;
    while(active) {
        audio_stage="waiting for device";WaitForSingleObject(event,20);audio_stage="waiting for mixer lock";EnterCriticalSection(&mutex);
        QueryPerformanceCounter(&start);done=0;for(i=0;i<TD_BUFFERS;i++)if(headers[i].dwFlags&WHDR_DONE)done++;
        if(done==TD_BUFFERS)underruns++;
        for(i=0;i<TD_BUFFERS&&active;i++)if(headers[i].dwFlags&WHDR_DONE) {
            played++;audio_stage="mixing";td_mix(buffers[i]);
            if(recording){fwrite(buffers[i],sizeof(buffers[i]),1,recording);recording_bytes+=sizeof(buffers[i]);}
            audio_stage="submitting buffer";if(waveOutWrite(td_audio_device,&headers[i],sizeof(WAVEHDR))==MMSYSERR_NOERROR)submitted++;else write_errors++;
        }
        QueryPerformanceCounter(&end);duration=end.QuadPart-start.QuadPart;if(duration>mix_pass_ticks)mix_pass_ticks=duration;
        LeaveCriticalSection(&mutex);audio_progress=GetTickCount();
    }
    return 0;
}
static void td_wav_header(FILE *f,unsigned long bytes) {
    WAVEFORMATEX fmt;unsigned long n;
    memset(&fmt,0,sizeof(fmt));fmt.wFormatTag=1;fmt.nChannels=2;fmt.nSamplesPerSec=TD_RATE;
    fmt.wBitsPerSample=16;fmt.nBlockAlign=4;fmt.nAvgBytesPerSec=TD_RATE*4;
    rewind(f);fwrite("RIFF",4,1,f);n=bytes+36;fwrite(&n,4,1,f);fwrite("WAVEfmt ",8,1,f);
    n=16;fwrite(&n,4,1,f);fwrite(&fmt,16,1,f);fwrite("data",4,1,f);fwrite(&bytes,4,1,f);
}
void td_audio_pump(void) {
    unsigned long value;int available;
    if(!initialized)return;
    for(;;) {
        td_audio_enter();available=callback_read!=callback_write;
        if(available)value=callbacks[(callback_read++)%TD_CALLBACKS];
        LeaveCriticalSection(&mutex);if(!available)break;if(completion)completion(value);
    }
}
int FX_Init(int card,int numvoices,int channels,int bits,unsigned rate) {
    WAVEFORMATEX format;int i;MMRESULT result;
    if(initialized)return FX_Ok;
    memset(&format,0,sizeof(format));format.wFormatTag=WAVE_FORMAT_PCM;format.nChannels=2;
    format.nSamplesPerSec=TD_RATE;format.wBitsPerSample=16;format.nBlockAlign=4;format.nAvgBytesPerSec=TD_RATE*4;
    InitializeCriticalSection(&mutex);event=CreateEvent(NULL,FALSE,FALSE,NULL);
    result=waveOutOpen(&td_audio_device,WAVE_MAPPER,&format,(DWORD_PTR)event,0,CALLBACK_EVENT);
    if(result!=MMSYSERR_NOERROR){CloseHandle(event);DeleteCriticalSection(&mutex);fprintf(stdout,"waveOutOpen failed: %u\n",result);return FX_Error;}
    QueryPerformanceFrequency(&audio_frequency);initialized=1;active=1;
    td_audio_mix_verify();
    if(getenv("TUINDUKE_RECORD_AUDIO")){recording=fopen("native-audio-capture.wav","wb");if(recording){td_wav_header(recording,0);fseek(recording,44,SEEK_SET);}}
    for(i=0;i<TD_BUFFERS;i++) {
        memset(&headers[i],0,sizeof(WAVEHDR));headers[i].lpData=(LPSTR)buffers[i];headers[i].dwBufferLength=sizeof(buffers[i]);
        waveOutPrepareHeader(td_audio_device,&headers[i],sizeof(WAVEHDR));waveOutWrite(td_audio_device,&headers[i],sizeof(WAVEHDR));submitted++;
    }
    thread=(HANDLE)_beginthreadex(NULL,65536,td_audio_worker,NULL,0,NULL);
    if(!thread){FX_Shutdown();return FX_Error;}
    fprintf(stdout,"Native audio: waveOut 44100 Hz stereo, 64 voices\n");return FX_Ok;
}
int FX_Shutdown(void) {
    FILE *f;int i;if(!initialized)return FX_Ok;
    active=0;SetEvent(event);if(thread){WaitForSingleObject(thread,5000);CloseHandle(thread);thread=NULL;}
    waveOutReset(td_audio_device);for(i=0;i<TD_BUFFERS;i++)waveOutUnprepareHeader(td_audio_device,&headers[i],sizeof(WAVEHDR));
    FX_StopAllSounds();waveOutClose(td_audio_device);CloseHandle(event);DeleteCriticalSection(&mutex);initialized=0;
    if(recording){td_wav_header(recording,recording_bytes);fclose(recording);recording=NULL;}
    f=fopen("native-audio-status.txt","w");if(f){fprintf(f,"submitted=%lu\ncompleted=%lu\nnonzero_frames=%lu\nplayed_voices=%d\ninvalid_audio=%lu\nunderruns=%lu\nwrite_errors=%lu\ncallback_lock_wait_max_us=%lu\nworker_pass_max_us=%lu\n",submitted,played,nonzero,serial,invalid_audio,underruns,write_errors,td_audio_us(main_lock_wait_ticks),td_audio_us(mix_pass_ticks));fclose(f);}
    return FX_Ok;
}
char *FX_ErrorString(int n) {return "Windows audio output could not be opened";}
int FX_SetupSoundBlaster(fx_blaster_config b,int *v,int *bits,int *channels) {*v=64;*bits=16;*channels=2;return FX_Ok;}
int FX_SetCallBack(void (*fn)(unsigned long)) {completion=fn;return FX_Ok;}
void FX_SetVolume(int v) {if(initialized)EnterCriticalSection(&mutex);volume=max(0,min(255,v));if(initialized)LeaveCriticalSection(&mutex);}
int FX_GetVolume(void) {return volume;}
void FX_SetReverseStereo(int value) {reverse_stereo=value!=0;}
int FX_GetReverseStereo(void) {return reverse_stereo;}
void FX_SetReverb(int value) {}
void FX_SetReverbDelay(int value) {}
int FX_VoiceAvailable(int priority) {
    int i,available=0;if(!initialized)return 0;EnterCriticalSection(&mutex);
    for(i=0;i<TD_VOICES;i++)if(!voices[i].handle||voices[i].priority<=priority){available=1;break;}
    LeaveCriticalSection(&mutex);return available;
}
static unsigned long td_length(char *data) {
    int i;for(i=0;i<NUM_SOUNDS;i++)if(Sound[i].ptr==data)return soundsiz[i];return 0;
}
static int td_play(char *data,int pitch,int angle,int distance,int priority,unsigned long callback,int loop) {
    TDPCM pcm;TDVoice *v=NULL;int i,handle;unsigned long length;
    if(!initialized)return -1;length=td_length(data);
    if(!length||!td_pcm_decode((unsigned char *)data,length,&pcm)) {
        fprintf(stdout,"Unsupported or truncated sound sample %lu (%lu bytes)\n",callback,length);return -1;
    }
    EnterCriticalSection(&mutex);
    for(i=0;i<TD_VOICES;i++)if(!voices[i].handle){v=&voices[i];break;}
    if(!v)for(i=0;i<TD_VOICES;i++)if(voices[i].priority<=priority&&(!v||voices[i].priority<v->priority))v=&voices[i];
    if(!v){LeaveCriticalSection(&mutex);td_pcm_free(&pcm);return -1;}
    td_voice_end(v);memset(v,0,sizeof(*v));v->sample=pcm;v->priority=priority;v->loop=loop;v->callback=callback;
    v->step=pcm.rate/(double)TD_RATE*pow(2.0,pitch/1200.0);td_pan(v,angle,distance);
    if(!td_audio_finite(v->step))td_audio_invalid("pitch");
    handle=v->handle=++serial;LeaveCriticalSection(&mutex);return handle;
}
int FX_PlayVOC3D(char *p,int pitch,int angle,int distance,int priority,unsigned long cb) {return td_play(p,pitch,angle,distance,priority,cb,0);}
int FX_PlayWAV3D(char *p,int pitch,int angle,int distance,int priority,unsigned long cb) {return td_play(p,pitch,angle,distance,priority,cb,0);}
static int td_loop(char *p,int pitch,int vol,int left,int right,int priority,unsigned long cb) {
    int handle=td_play(p,pitch,0,0,priority,cb,1);TDVoice *v;if(!initialized)return -1;
    EnterCriticalSection(&mutex);v=td_voice(handle);if(v){v->left=vol*left/65025.0;v->right=vol*right/65025.0;}LeaveCriticalSection(&mutex);return handle;
}
int FX_PlayLoopedVOC(char *p,long a,long b,int pitch,int vol,int left,int right,int priority,unsigned long cb) {return td_loop(p,pitch,vol,left,right,priority,cb);}
int FX_PlayLoopedWAV(char *p,long a,long b,int pitch,int vol,int left,int right,int priority,unsigned long cb) {return td_loop(p,pitch,vol,left,right,priority,cb);}
int FX_Pan3D(int handle,int angle,int distance) {TDVoice *v;if(!initialized)return FX_Error;EnterCriticalSection(&mutex);v=td_voice(handle);if(v)td_pan(v,angle,distance);LeaveCriticalSection(&mutex);return v?FX_Ok:FX_Error;}
int FX_SoundActive(int handle) {TDVoice *v;if(!initialized)return 0;EnterCriticalSection(&mutex);v=td_voice(handle);LeaveCriticalSection(&mutex);return v!=NULL;}
int FX_SoundsPlaying(void) {int i,n=0;if(!initialized)return 0;EnterCriticalSection(&mutex);for(i=0;i<TD_VOICES;i++)if(voices[i].handle)n++;LeaveCriticalSection(&mutex);return n;}
int FX_StopSound(int handle) {TDVoice *v;if(!initialized)return FX_Ok;EnterCriticalSection(&mutex);v=td_voice(handle);if(v)td_voice_end(v);LeaveCriticalSection(&mutex);td_audio_pump();return FX_Ok;}
int FX_StopAllSounds(void) {int i;if(!initialized)return FX_Ok;EnterCriticalSection(&mutex);for(i=0;i<TD_VOICES;i++)td_voice_end(&voices[i]);LeaveCriticalSection(&mutex);td_audio_pump();return FX_Ok;}

/* Windows MIDI sequencer plays the original tracks, with no asset pack. */
static unsigned long td_be32(const unsigned char *p) {return ((unsigned long)p[0]<<24)|((unsigned long)p[1]<<16)|((unsigned long)p[2]<<8)|p[3];}
char *MUSIC_ErrorString(int n) {return "Windows MIDI sequencer could not play the track";}
int MUSIC_Init(int card,int addr) {have_midi_volume=midiOutGetVolume((HMIDIOUT)MIDI_MAPPER,&previous_midi_volume)==MMSYSERR_NOERROR;return MUSIC_Ok;}
int MUSIC_StopSong(void) {if(music_open)mciSendString("close tuindukemusic",NULL,0,NULL);music_open=0;return MUSIC_Ok;}
int MUSIC_Shutdown(void) {MUSIC_StopSong();if(have_midi_volume){midiOutSetVolume((HMIDIOUT)MIDI_MAPPER,previous_midi_volume);have_midi_volume=0;}return MUSIC_Ok;}
void MUSIC_SetVolume(int v) {music_volume=max(0,min(255,v));midiOutSetVolume((HMIDIOUT)MIDI_MAPPER,(DWORD)(music_volume*257)|((DWORD)(music_volume*257)<<16));}
void MUSIC_Continue(void) {if(music_open)mciSendString("resume tuindukemusic",NULL,0,NULL);}
void MUSIC_Pause(void) {if(music_open)mciSendString("pause tuindukemusic",NULL,0,NULL);}
int MUSIC_PlaySong(unsigned char *song,int loop) {
    unsigned long at,n,length;unsigned tracks,i;FILE *f;char command[1400];MCIERROR error;
    MUSIC_StopSong();if(music_length<14||memcmp(song,"MThd",4)||td_be32(song+4)!=6)return MUSIC_Error;
    tracks=((unsigned)song[10]<<8)|song[11];if(tracks>128)return MUSIC_Error;at=14;
    for(i=0;i<tracks;i++){if(at>music_length||music_length-at<8||memcmp(song+at,"MTrk",4))return MUSIC_Error;n=td_be32(song+at+4);if(n>music_length-at-8)return MUSIC_Error;at+=8+n;}
    length=at;GetCurrentDirectory(sizeof(music_path),music_path);strcat(music_path,"\\current-music.mid");
    f=fopen(music_path,"wb");if(!f)return MUSIC_Error;fwrite(song,length,1,f);fclose(f);
    sprintf(command,"open \"%s\" type sequencer alias tuindukemusic",music_path);
    error=mciSendString(command,NULL,0,NULL);if(error){fprintf(stdout,"MIDI open failed: %lu\n",(unsigned long)error);return MUSIC_Error;}
    music_open=1;music_loop=loop;MUSIC_SetVolume(music_volume);
    error=mciSendString("play tuindukemusic",NULL,0,NULL);
    fprintf(stdout,"Native MIDI: %u tracks, %lu bytes, status %lu\n",tracks,length,(unsigned long)error);
    return error?MUSIC_Error:MUSIC_Ok;
}
void td_music_pump(void) {
    static DWORD previous;char status[32];DWORD now=GetTickCount();
    if(!music_open||!music_loop||now-previous<500)return;previous=now;
    if(!mciSendString("status tuindukemusic mode",status,sizeof(status),NULL)&&!strcmp(status,"stopped"))mciSendString("play tuindukemusic from 0",NULL,0,NULL);
}
void MUSIC_RegisterTimbreBank(unsigned char *p) {}
void td_music_set_length(long length) {music_length=length>0?(unsigned long)length:0;}

