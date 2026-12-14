// This is included by test_output.c so we exercise the actual Core Audio path.
// Numbered stereo samples make a duplicate, stale frame or lead unambiguous.
static void refill(Stream *s, uint32_t *source, int blocked){
    while(!blocked && s->writePos-s->readPos<s->period+s->reserve){
        assert(s->writePos-s->readPos+s->nsamples<CAP);
        for(unsigned j=0;j<s->nsamples;j++){
            unsigned pos=(s->writePos+j)%CAP;
            float value=(float)(++*source);
            s->stereo[pos][0]=value;
            s->stereo[pos][1]=-value;
        }
        s->writePos+=s->nsamples;
    }
}
static void fixed_test(unsigned scenario, int enabled){
    Stream s={0};
    float dst[256];
    AudioBufferList out={.mNumberBuffers=1,.mBuffers={{2,sizeof dst,dst}}};
    memset(&recovery,0,sizeof recovery);
    recovery.enabled=enabled;
    s.running=1;
    s.period=s.nsamples=128;
    s.writePos=s.readPos=UINT32_MAX-1764050u;
    unsigned clock=0,source=0,silent=0,lag=0;
    for(unsigned tick=0;tick<45000;tick++){
        unsigned frames=117+(tick%5==1||tick%5==3||tick%5==4);
        int blocked=0;
        if(scenario==1)blocked=tick>=15000 && tick<15009;
        if(scenario==2){
            // Six late wakes spanning 4,4,3,4,4,4 device callbacks.
            const unsigned missed[]={4,4,3,4,4,4};
            unsigned t=23000;
            for(int j=0;j<6;j++){
                if(tick>=t && tick<t+missed[j])blocked=1;
                t+=missed[j]+1;
            }
        }
        if(scenario==3)blocked=(tick>=15000 && tick<15080) || (tick%197==12);
        // Use the same 128-frame watermark in the legacy control run so
        // the only difference being measured is the underrun response.
        if(!enabled)s.period=128;
        refill(&s,&source,blocked);
        assert(!render(&s,0,0,0,frames,&out));
        assert(s.active && !s.phase && !recovery.resets && (!enabled || s.period==128));
        for(unsigned i=0;i<frames;i++,clock++){
            float z=dst[2*i];
            assert(z==-dst[2*i+1]);
            if(!z){silent++;continue;}
            lag=clock+1-(unsigned)z;
            if(enabled)assert(!lag);
        }
        assert(s.writePos-s.readPos<CAP && silent==s.missing);
        if(enabled)assert(recovery.pending+recovery.skipped==s.missing);
        if(!blocked && (!scenario || (enabled && !recovery.pending))){
            // Same source block, queue depth and sample as a no-stall run.
            unsigned end=((clock-frames+128+127)/128)*128;
            assert(source==end && s.writePos-s.readPos==end-clock);
        }
        if(scenario==1 && tick==15009)assert(lag==(enabled?0:962));
    }
    assert(!s.reserve && !recovery.pending);
    if(!scenario)assert(!s.missing && !s.late);
    if(scenario==1)assert(s.missing==962 && lag==(enabled?0:962));
    if(scenario)assert(s.late && silent);
    printf("recovery=%d case=%u missing=%u retired=%u final lag=%u samples at 120s\n",
            enabled,scenario,s.missing,recovery.skipped,lag);
    memset(&recovery,0,sizeof recovery);
}
static void test_recovery(void){
    fixed_test(1,0);
    for(unsigned i=0;i<4;i++)fixed_test(i,1);
    Stream s={0};
    float dst[256];
    AudioBufferList out={.mNumberBuffers=1,.mBuffers={{2,sizeof dst,dst}}};
    recovery.enabled=1;
    s.running=1;s.nsamples=128;
    for(unsigned i=0;i<500;i++)assert(!render(&s,0,0,0,118,&out));
    assert(!s.active && !s.missing && !recovery.pending);
    s.writePos=128;
    for(unsigned i=0;i<500;i++)assert(!render(&s,0,0,0,118,&out));
    assert(!s.active && recovery.resets==1 && !s.reserve && !recovery.pending);
    s.writePos+=128;
    assert(!render(&s,0,0,0,118,&out) && s.active);
    assert(!render(&s,0,0,0,118,&out) && recovery.pending==108);
    s.running=0;
    assert(!render(&s,0,0,0,118,&out) && !s.active && !recovery.pending && !s.reserve);
    memset(&recovery,0,sizeof recovery);
    puts("OK: no startup debt, pause resets, stop clears pending frames");
}
