#define main audio_main
#include "output.c"
#undef main
#include <assert.h>
static void startup_test(int cadence, int stall, int loading, int reports, int expected){
    FILE *log=tmpfile();
    assert(log);
    fprintf(log,"WrappedIAudioEndpointVolume::SetMasterVolumeLevelScalar\n");
    for(int i=0;i<reports;i++){
        int ms=i*cadence+(i>=10?stall:0)+(i==20?loading:0);
        fprintf(log,"Performance statistics reporting every: 120 frames, avg FPS: 120, elapsed time: %.3f seconds\n",ms*.001);
    }
    rewind(log);
    double lost=NAN;
    assert(check_startup(log,&lost)==expected);
    fclose(log);
}
#include "test_recovery.c"
#include "test_conceal.c"
int main(void) {
    test_recovery();
    test_conceal();
    startup_test(1000,0,470,21,0);
    startup_test(1000,17,470,21,1);
    startup_test(1001,15,470,21,1);
    startup_test(1000,14,470,21,1);
    startup_test(1000,14,0,21,0);
    startup_test(1000,50,470,21,0);
    startup_test(1000,17,470,20,-1);
    startup_test(1000,17,470,0,-1);
    puts("OK: startup timing, missing reports and large stalls");
    Stream s={0};
    float dst[1024];
    AudioBufferList b={.mNumberBuffers=1,.mBuffers={{2,sizeof(dst),dst}}};
    s.readPos=UINT32_MAX-255;s.writePos=s.readPos;
    s.running=1;
    assert(render(&s,0,0,0,512,&b)==noErr && !s.active && !s.late);
    for(int n=0;n<100000;n++){
        for(int i=0;i<512;i++){
            s.stereo[(s.writePos+i)%CAP][0]=n+i;
            s.stereo[(s.writePos+i)%CAP][1]=-n-i;
        }
        s.writePos+=512;
        assert(render(&s,0,0,0,512,&b)==noErr && s.active);
        assert(s.readPos==s.writePos && s.maxQueued==512 && s.late==0);
        for(int i=0;i<512;i++)assert(dst[2*i]==n+i && dst[2*i+1]==-n-i);
    }
    s.writePos+=128;
    render(&s,0,0,0,512,&b);
    assert(s.late==1 && s.missing==384 && s.readPos==s.writePos);
    for(int j=256;j<1024;j++)assert(dst[j]==0);
    puts("OK: stereo order, 100000 blocks, 32-bit cursor rollover, startup, partial underrun and silence");
    prepare_filter();
    memset(&s,0,sizeof(s));
    s.running=s.reserve=1;
    double maxError=0;
    const double omega=2*M_PI*997/RATE;
    for(int n=0;n<12000;n++){
        while(s.writePos-s.readPos<513){
            for(int j=0;j<512;j++){
                float sample=.75*sin(omega*s.writePos);
                s.stereo[s.writePos%CAP][0]=sample;
                s.stereo[s.writePos%CAP][1]=-sample;
                s.writePos++;
            }
        }
        assert(render(&s,0,0,0,512,&b)==noErr);
        assert(s.late==0 && s.active && s.maxQueued<=1024);
        for(int j=0;j<512;j++){
            int i=n*512+j;
            if(i<32)continue;
            double expected=.75*sin(omega*(i*1.001-16));
            maxError=fmax(maxError,fabs(dst[j*2]-expected));
            assert(dst[j*2]==-dst[j*2+1]);
        }
        assert(s.readPos==((uint64_t)(n+1)*512*1001)/1000);
    }
    printf("Corrected signal: %u frames, %u underfills, peak error %.7f\n",s.readPos,s.late,maxError);
    assert(maxError<.0001);
    memset(&s,0,sizeof(s));
    s.running=1;
    control.enabled=1;
    maxError=0;
    uint64_t advance=0;
    for(int n=0;n<5000;n++){
        control.target=n<200?0:n<1200?11000:n<4000?4950:0;
        while(s.writePos-s.readPos<512+s.reserve){
            for(int j=0;j<512;j++){
                float sample=.75*sin(omega*s.writePos);
                s.stereo[s.writePos%CAP][0]=sample;
                s.stereo[s.writePos%CAP][1]=-sample;
                s.writePos++;
            }
        }
        assert(render(&s,0,0,0,512,&b)==noErr);
        for(int j=0;j<512;j++){
            int i=n*512+j;
            double ref=.75*sin(omega*(i+advance/1e6-16));
            if(i>=32)maxError=fmax(maxError,fabs(dst[2*j]-ref));
            assert(dst[j*2]==-dst[j*2+1]);
            advance+=control.applied;
        }
        assert(s.readPos==512*(n+1)+advance/UNIT && !s.late && s.active);
    }
    assert(maxError<.00015 && control.applied==0 && s.reserve==0);
    printf("Variable rate: peak error %.7f, no underfills through both ramps\n",maxError);
}
