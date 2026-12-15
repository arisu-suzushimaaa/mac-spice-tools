#pragma once
// One fixed-rate stream per helper. This history is never put back into the
// ASIO ring. Only the part of a device request that would be silent is filled.
enum { HIST=512, MATCH=64, TAIL=176, FADE=24 };
static struct {
    int enabled;
    unsigned at, count, age, lag;
    float audio[HIST][2], peak[2];
    uint32_t filled;
} gap;
static void forget_audio(void){
    gap.at=gap.count=gap.age=gap.lag=0;
}
static void remember_audio(const float *src,unsigned n){
    if(!n)return;
    if(gap.age)forget_audio();
    if(n>HIST){src+=2*(n-HIST);n=HIST;}
    unsigned first=HIST-gap.at;
    if(first>n)first=n;
    memcpy(gap.audio[gap.at],src,first*2*sizeof(float));
    if(n>first)memcpy(gap.audio,src+2*first,(n-first)*2*sizeof(float));
    gap.at=(gap.at+n)%HIST;
    gap.count=gap.count+n>HIST?HIST:gap.count+n;
}
static const float *past(unsigned n){return gap.audio[(gap.at+HIST-n)%HIST];}
static unsigned estimate_lag(void){
    // One stereo lag avoids moving the channels relative to each other.
    // Reject weak matches and transients instead of looping a key attack.
    gap.peak[0]=gap.peak[1]=0;
    float energy=0;
    for(unsigned i=1;i<=MATCH && i<=gap.count;i++){
        const float *a=past(i);
        for(int c=0;c<2;c++){
            if(!isfinite(a[c]))return 0;
            energy+=a[c]*a[c];
            if(fabsf(a[c])>gap.peak[c])gap.peak[c]=fabsf(a[c]);
        }
    }
    if(gap.count<MATCH+16 || energy<1e-8f)return 0;
    float best=energy*.035f;
    unsigned lag=0;
    for(unsigned k=16;k+MATCH<=gap.count;k++){
        float error=0;
        for(unsigned i=1;i<=MATCH;i++){
            const float *a=past(i),*b=past(i+k);
            float l=a[0]-b[0],r=a[1]-b[1];
            error+=l*l+r*r;
            if(error>=best)break;
        }
        if(error<best){best=error;lag=k;}
        if(best<energy*.00001f)break;
    }
    return lag;
}
static void fill_gap(float *dst,unsigned n){
    memset(dst,0,n*2*sizeof(float));
    if(!gap.enabled || !gap.count || gap.age>=TAIL)return;
    if(!gap.age)gap.lag=estimate_lag();
    const unsigned length=gap.lag?TAIL:FADE;
    const float *last=past(1);
    unsigned i=0;
    for(;i<n && gap.age<length;i++,gap.age++){
        const float *a=gap.lag?past(gap.lag-gap.age%gap.lag):last;
        float x=(float)(gap.age+1)/length;
        float gain=1-x*x*(3-2*x);
        for(int c=0;c<2;c++){
            float limit=fminf(1.f,gap.peak[c]);
            float value=isfinite(a[c])?a[c]:0;
            dst[2*i+c]=gain*fmaxf(-limit,fminf(limit,value));
        }
    }
    if(i)put(gap.filled,get(gap.filled)+i);
}
