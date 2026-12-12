// Host the actual render callback against an in-memory device.
#define main audio_main
#include "output.c"
#undef main
#include <assert.h>
Control *start_test(Stream *s){
    prepare_filter();
    control=(Control){.stream=s,.enabled=1};
    s->period=s->nsamples=512;
    s->running=1;
    return &control;
}
void advance_device(Stream *s){
    float dst[1024];
    AudioBufferList b={.mNumberBuffers=1,.mBuffers={{2,sizeof(dst),dst}}};
    assert(render(s,0,0,0,512,&b)==noErr);
    assert(s->active && !s->late && !s->missing);
    for(int i=0;i<1024;i++)assert(isfinite(dst[i])&&fabsf(dst[i])<=1);
}
