#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <signal.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "stream.h"
#include "calibration.h"
#include "control.h"
#include <pthread.h>
#include "conceal.h"
static Control control;
// One device per helper. In fixed-clock mode reserve is a temporary refill
// request for expired source frames, never a rate or latency setting.
static struct {
    int enabled;
    uint32_t pending, skipped, resets;
} recovery;
static volatile sig_atomic_t quit;
static void finish(int sig){quit=1;}
// One clock for both channels. Keep fractional phase across rate changes.
enum { PHASES=1000, TAPS=32, UNIT=1000000 };
static float filter[PHASES][TAPS];
static void prepare_filter(void) {
    for(int p=0;p<PHASES;p++){
        double sum=0;
        for(int j=0;j<TAPS;j++){
            double x=(j-16)+(double)p/PHASES;
            double sinc=x==0?1:sin(M_PI*x)/(M_PI*x);
            double win=.42+.5*cos(M_PI*x/16)+.08*cos(M_PI*x/8);
            filter[p][j]=sinc*win;
            sum+=filter[p][j];
        }
        for(int j=0;j<TAPS;j++)filter[p][j]/=sum;
    }
}
static uint32_t pull(Stream *s, uint32_t pos, uint32_t avail, float *dst, uint32_t frames, uint32_t ppm) {
    uint32_t phase=s->phase, used=0;
    for(uint32_t i=0;i<frames;i++){
        uint32_t step=1+(phase+ppm>=UNIT);
        if(used+step>avail){
            memset(dst+2*i,0,(frames-i)*8);
            put(s->missing,get(s->missing)+frames-i);
            put(s->late,get(s->late)+1);
            break;
        }
        float l=0,r=0;
        const float *weights=filter[phase/(UNIT/PHASES)];
        for(int j=0;j<TAPS;j++){
            const float *pair=s->stereo[(pos+used-j)%CAP];
            l+=weights[j]*pair[0];
            r+=weights[j]*pair[1];
        }
        dst[2*i]=fmaxf(-1,fminf(1,l));
        dst[2*i+1]=fmaxf(-1,fminf(1,r));
        used+=step;
        phase=(phase+ppm)%UNIT;
    }
    s->phase=phase;
    return used;
}
static OSStatus render(void *ctx, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *when,
                       UInt32 bus, UInt32 frames, AudioBufferList *out) {
    Stream *s=ctx;
    if(out->mNumberBuffers!=1 || !out->mBuffers[0].mData || frames>CAP/4) return kAudio_ParamError;
    float *dst=out->mBuffers[0].mData;
    // A fractional 117/118 device cadence needs a stable producer block.
    // Leave the adaptive and explicitly selected legacy modes unchanged.
    put(s->period,recovery.enabled && (frames==117 || frames==118)?128u:frames);
    put(s->cycles,get(s->cycles)+1);
    uint32_t r=get(s->readPos), w=get(s->writePos), avail=w-r;
    uint32_t extra=recovery.enabled?0:get(s->reserve);
    uint32_t ppm=extra?1000:0;
    if(control.enabled){
        uint32_t target=get(control.target);
        if(target>11000)target=0;
        uint32_t old=get(control.applied);
        // Slew smoothly and request headroom before taking any extra samples.
        ppm=target>old+60?old+60:(old>target+60?old-60:target);
        extra=ppm||target?(frames*11000+UNIT-1)/UNIT:0;
        put(s->reserve,extra);
        if(avail<frames+extra)ppm=0;
        put(control.applied,ppm);
    }else if(extra)put(s->reserve,extra=(frames+PHASES-1)/PHASES);
    if(!get(s->running) || avail>CAP || (!get(s->active) && avail<frames+extra)){
        memset(dst,0,frames*8);
        if(recovery.enabled){
            put(recovery.pending,0u);
            put(s->reserve,0u);
        }
        forget_audio();
        put(s->active,0);
        return noErr;
    }
    put(s->active,1);
    if(extra||control.enabled){
        uint32_t consumed=pull(s,r,avail,dst,frames,ppm);
        if(consumed>frames)put(control.extra,get(control.extra)+consumed-frames);
        if(avail>get(s->maxQueued))put(s->maxQueued,avail);
        put(s->readPos,r+consumed);
        return noErr;
    }
    // The device clock already passed the silence we sent. Retire exactly
    // that much stale PCM before copying new audio. Never read unwritten data
    // or advance readPos past writePos, including at 32-bit wraparound.
    uint32_t due=recovery.enabled?get(recovery.pending):0;
    uint32_t skip=avail<due?avail:due;
    if(skip){
        r+=skip;
        avail-=skip;
        due-=skip;
        put(recovery.skipped,get(recovery.skipped)+skip);
    }
    uint32_t take=avail<frames?avail:frames;
    uint32_t first=CAP-r%CAP;
    if(first>take)first=take;
    memcpy(dst,s->stereo[r%CAP],first*8);
    if(take>first)memcpy(dst+first*2,s->stereo,(take-first)*8);
    if(gap.enabled)remember_audio(dst,take);
    if(take<frames){
        fill_gap(dst+take*2,frames-take);
        put(s->missing,get(s->missing)+frames-take);
        put(s->late,get(s->late)+1);
    }
    if(recovery.enabled && (skip || take<frames)){
        due+=frames-take;
        // Treat a long pause as a restart. Don't drain a whole song after
        // suspend, or run an unbounded burst of ASIO callbacks.
        if(due>RATE/4){
            due=0;
            put(recovery.resets,get(recovery.resets)+1);
            forget_audio();
            put(s->active,0u);
        }
        put(recovery.pending,due);
        // Up to 16 extra blocks per device pull. Publish the watermark
        // before freeing ring space, so the existing pump can refill at once.
        uint32_t limit=16*get(s->nsamples);
        if(limit>CAP/4)limit=CAP/4;
        put(s->reserve,due<limit?due:limit);
    }
    if(avail>get(s->maxQueued))put(s->maxQueued,avail);
    put(s->readPos,r+take);
    return noErr;
}
#define check(f) do {OSStatus status=(f); if(status){fprintf(stderr,"CoreAudio line %d error %d\n",__LINE__,(int)status);return 1;}}while(0)
int main(int argc,char **argv){
    if(argc!=2)return 2;
#ifdef MWT_TRACKER
    if(!strcmp(argv[1],"--check"))return 0;
#endif
    setbuf(stdout,NULL);
    int fd=open(argv[1],O_RDWR|O_CREAT|O_NOFOLLOW,0600);
    if(fd<0 || flock(fd,LOCK_EX|LOCK_NB) || ftruncate(fd,sizeof(Stream))) {perror("audio stream file");return 1;}
    Stream *s=mmap(NULL,sizeof(*s),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if(s==MAP_FAILED)return 1;
    memset(s,0,sizeof(*s));
    const char *ratio=getenv("MWT_RATE");
    int automatic=(!ratio || !strcmp(ratio,"auto")) && getenv("MWT_CHECK_STARTUP");
    int force=ratio && !strcmp(ratio,"1.001");
#ifdef MWT_TRACKER
    control.stream=s;
    control.enabled=!ratio||!strcmp(ratio,"auto");
    if(control.enabled)automatic=0;
#endif
    const char *recover=getenv("MWT_RECOVER");
    recovery.enabled=!automatic && !force && !control.enabled && (!recover || strcmp(recover,"0"));
    const char *mask=getenv("MWT_CONCEAL");
    gap.enabled=recovery.enabled && (!mask || strcmp(mask,"0"));
    if(gap.enabled)puts("Fixed clock: bounded stereo gap concealment");
    if(recovery.enabled)puts("Fixed clock: discard expired PCM after shortfalls");
    if(automatic || force || control.enabled)prepare_filter();
    if(force)put(s->reserve,1u);
    AudioComponentDescription desc={kAudioUnitType_Output,kAudioUnitSubType_DefaultOutput,kAudioUnitManufacturer_Apple,0,0};
    AudioUnit au;
    check(AudioComponentInstanceNew(AudioComponentFindNext(NULL,&desc),&au));
    AudioStreamBasicDescription format={RATE,kAudioFormatLinearPCM,kAudioFormatFlagsNativeFloatPacked,8,1,8,2,32,0};
    check(AudioUnitSetProperty(au,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Input,0,&format,sizeof(format)));
    AURenderCallbackStruct cb={render,s};
    check(AudioUnitSetProperty(au,kAudioUnitProperty_SetRenderCallback,kAudioUnitScope_Input,0,&cb,sizeof(cb)));
    check(AudioUnitInitialize(au));
    signal(SIGTERM,finish);signal(SIGINT,finish);
    check(AudioOutputUnitStart(au));
    for(int i=0;!get(s->period)&&i<200;i++)usleep(10000);
    if(!get(s->period)){fprintf(stderr,"No device callbacks\n");return 1;}
    put(s->magic,SIGNATURE);
#ifdef MWT_TRACKER
    pthread_t worker;
    int started=control.enabled && pthread_create(&worker,NULL,follow_chart,&control)==0;
#endif
    printf("READY %.0f Hz, %u frames per callback, ratio %.3f\n",format.mSampleRate,get(s->period),get(s->reserve)?1.001:1.0);
    uint32_t lastSkipped=0,lastResets=0;
    for(int sec=0;!quit;sec++){
        sleep(1);
        // The ASIO driver starts after the launcher opens this run's log.
        // Keep all parsing outside the real-time audio callback.
        if(automatic && get(s->running)){
            FILE *log=fopen("launch.log","r");
            double lost=NAN;
            int adjust=log?check_startup(log,&lost):-1;
            if(log)fclose(log);
            if(adjust>=0 || sec>=75){
                automatic=0;
                if(adjust==1)put(s->reserve,1u);
                printf("Monitor check: excess %.1f ms, ratio %.3f\n",lost,adjust==1?1.001:1.0);
            }
        }
        if(!get(s->running)&&sec%10)continue;
        if(recovery.enabled && (lastSkipped!=get(recovery.skipped) || lastResets!=get(recovery.resets) || get(recovery.pending))){
            lastSkipped=get(recovery.skipped);
            lastResets=get(recovery.resets);
            printf("Recovery: skipped=%u pending=%u resets=%u concealed=%u\n",lastSkipped,get(recovery.pending),lastResets,get(gap.filled));
        }
        if(control.enabled && (get(control.applied)||get(control.target)))
            printf("Sync: applied %u ppm, cumulative extra %u frames\n",get(control.applied),get(control.extra));
        uint32_t r=get(s->readPos),w=get(s->writePos);
        printf("sec=%d period=%u calls=%u active=%u blocks=%u size=%u played=%u queue=%u max=%u late=%u missing=%u clip=%u peak=%u channels=",sec,get(s->period),get(s->cycles),get(s->active),get(s->switches),get(s->nsamples),r,w-r,get(s->maxQueued),get(s->late),get(s->missing),get(s->clips),get(s->peak));
        for(int i=0;i<8;i++)printf(" %u",get(s->peaks[i]));
        puts("");
    }
    put(s->magic,0);
#ifdef MWT_TRACKER
    if(started){put(control.stop,1u);pthread_join(worker,NULL);}
#endif
    AudioOutputUnitStop(au);AudioUnitUninitialize(au);AudioComponentInstanceDispose(au);
    munmap(s,sizeof(*s));close(fd);return 0;
}
