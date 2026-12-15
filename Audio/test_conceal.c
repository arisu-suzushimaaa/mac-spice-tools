// Synthetic 44.1 kHz stereo over a 117/118-frame device cadence.
#include <time.h>
static float wave(unsigned n,int c){
    double a=2*M_PI*(n%100)/100;
    if(n==1176+2)return c?-.91f:.91f; // marker in first recovered block
    return c?.30f*cos(a):.52f*sin(a);
}
static void test_conceal(void){
    float audio[1024],dst[1024];
    AudioBufferList out={.mNumberBuffers=1,.mBuffers={{2,sizeof dst,dst}}};
    Stream s={0};s.period=s.nsamples=128;s.running=1;
    s.readPos=s.writePos=UINT32_MAX-1001;
    recovery.enabled=1;gap.enabled=1;
    assert(!render(&s,0,0,0,118,&out) && !s.active && !s.late && !gap.count);
    unsigned clock=0,source=0,real=0,missing=0;
    double zero=0,pred=0;
    for(unsigned tick=0;tick<45000;tick++){
        unsigned frames=117+(tick%5==1||tick%5==3||tick%5==4);
        int blocked=tick==9 || (tick>=15000 && tick<15009) || (tick>=31000 && tick<31004);
        while(!blocked && s.writePos-s.readPos<s.period+s.reserve){
            for(unsigned j=0;j<128;j++,source++)
                for(int c=0;c<2;c++)s.stereo[(s.writePos+j)%CAP][c]=wave(source,c);
            s.writePos+=128;
        }
        unsigned prev=s.missing;
        assert(!render(&s,0,0,0,frames,&out));
        unsigned valid=frames-(s.missing-prev);
        assert(valid<=frames && !s.phase && !recovery.resets);
        for(unsigned i=0;i<frames;i++,clock++){
            for(int c=0;c<2;c++){
                float sample=dst[2*i+c],ref=wave(clock,c);
                assert(isfinite(sample) && fabsf(sample)<=1.f);
                if(i<valid)assert(sample==ref);
                else if(tick==9){zero+=ref*ref;pred+=(sample-ref)*(sample-ref);}
                else if(tick>=15003 && tick<15009)assert(sample==0);
            }
            real+=i<valid;missing+=i>=valid;
        }
    }
    assert(clock==120*RATE && missing==s.missing && missing==recovery.skipped);
    assert(!s.reserve && !recovery.pending && s.writePos-s.readPos==source-clock);
    assert(zero>0 && pred/zero<.15);
    printf("Stereo 120s: %u real frames identical, %u missing, %u treated, lag 0. Short tone gap RMS %.2f%% of silent-fill error.\n",
            real,missing,gap.filled,sqrt(pred/zero)*100);
    s.running=0;
    assert(!render(&s,0,0,0,118,&out) && !gap.count);
    memset(audio,0,sizeof audio);audio[1022]=.8f;audio[1023]=-.5f;
    remember_audio(audio,512);fill_gap(dst,512);
    assert(!gap.lag && dst[0]>.75f && dst[1]<-.45f);
    for(int i=FADE*2;i<1024;i++)assert(!dst[i]);
    fill_gap(dst,512);
    for(int i=0;i<1024;i++)assert(!dst[i]);
    forget_audio();audio[1022]=audio[1023]=0;
    remember_audio(audio,512);fill_gap(dst,117);
    for(int i=0;i<234;i++)assert(!dst[i]);
    gap.enabled=0;
    fill_gap(dst,117);
    for(int i=0;i<234;i++)assert(!dst[i]);
    memset(&gap,0,sizeof gap);memset(&recovery,0,sizeof recovery);
    puts("OK: startup, stop, impulses, silence, bounded tail and return marker");
}
