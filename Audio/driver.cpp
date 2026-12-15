#include <windows.h>
#include <mmsystem.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "iasiodrv.h"
#include "stream.h"
static const GUID cid={0x94d1aa5f,0x679e,0x497d,{0xab,0x40,0xc8,0x43,0xa1,0x2f,0x45,0x67}};
static Stream *stream;
static int32_t pcm[2][8][4096];
static DWORD WINAPI pump(void *);
static uint64_t nanoseconds(){
    LARGE_INTEGER time,freq;
    QueryPerformanceCounter(&time);QueryPerformanceFrequency(&freq);
    return time.QuadPart/freq.QuadPart*1000000000LL+(time.QuadPart%freq.QuadPart)*1000000000LL/freq.QuadPart;
}
struct Audio final : IAsio {
    HANDLE thread;
    AsioCallbacks cb;
    uint32_t block,position,run;
    LONG refs;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void **p) override {
        *p=nullptr;
        if(!IsEqualGUID(id,cid)&&!IsEqualGUID(id,IID_IUnknown))return E_NOINTERFACE;
        *p=this;AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return InterlockedIncrement(&refs);}
    ULONG STDMETHODCALLTYPE Release() override{return InterlockedDecrement(&refs);}
    long init(void*) override {
        if(stream)return get(stream->magic)==SIGNATURE;
        HANDLE f=CreateFileA("C:\\MWT\\coreaudio.pcm",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,0,NULL);
        if(f==INVALID_HANDLE_VALUE)return 0;
        HANDLE map=CreateFileMappingA(f,NULL,PAGE_READWRITE,0,sizeof(Stream),NULL);
        CloseHandle(f);
        if(!map)return 0;
        stream=(Stream*)MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(Stream));
        CloseHandle(map);
        return stream&&get(stream->magic)==SIGNATURE;
    }
    void get_driver_name(char *name) override {strcpy(name,"MWT Core Audio");}
    long get_driver_version() override{return 1;}
    void get_error_message(char *s) override{strcpy(s,"Start the MWT Core Audio output first");}
    long start() override {
        if(thread)return ASE_OK;
        if(!stream||!cb.buffer_switch||!block)return ASE_NotPresent;
        put(position,0u);put(run,1u);put(stream->nsamples,block);
        put(stream->writePos,get(stream->readPos));
        thread=CreateThread(NULL,0,pump,this,0,NULL);
        return thread?ASE_OK:ASE_HWMalfunction;
    }
    long stop() override{
        if(thread){
            put(run,0u);
            if(WaitForSingleObject(thread,3000)!=WAIT_OBJECT_0)return ASE_HWMalfunction;
            CloseHandle(thread);thread=NULL;
        }
        return ASE_OK;
    }
    long get_channels(long *i,long *o) override{*i=0;*o=8;return ASE_OK;}
    long get_latencies(long *i,long *o) override{*i=0;*o=2*(block?block:preferred());return ASE_OK;}
    long preferred(){uint32_t n=stream?get(stream->period):0;return n>=64&&n<=2048?n:512;}
    long get_buffer_size(long *a,long *b,long *p,long *g) override{*a=*b=*p=preferred();*g=0;return 0;}
    long can_sample_rate(double r) override{return r==RATE?ASE_OK:ASE_NoClock;}
    long get_sample_rate(double *r) override{*r=RATE;return ASE_OK;}
    long set_sample_rate(double r) override{return can_sample_rate(r);}
    long get_clock_sources(ASIOClockSource *clock,long *n) override{
        if(!*n)return ASE_InvalidParameter;
        *n=1;clock[0]={0,-1,-1,1,"Core Audio"};return ASE_OK;
    }
    long set_clock_source(long i) override{return i==0?ASE_OK:ASE_InvalidParameter;}
    long get_sample_position(ASIOSamples *p,ASIOTimeStamp *t) override{
        uint64_t ns=nanoseconds();p->hi=0;p->lo=get(position);t->hi=ns>>32;t->lo=(uint32_t)ns;return ASE_OK;
    }
    long get_channel_info(AsioChannelInfo *i) override{
        if(i->channel<0||i->channel>=8||i->is_input)return ASE_InvalidParameter;
        i->is_active=1;i->channel_group=i->channel/2;i->type=ASIOSTInt32LSB;
        strcpy(i->name,"Output 1");i->name[7]+=i->channel;return ASE_OK;
    }
    long create_buffers(AsioBufferInfo *b,long n,long frames,AsioCallbacks *c) override{
        if(!c||!c->buffer_switch||frames<32||frames>4096||n>8||n<1||thread)return ASE_InvalidParameter;
        memset(pcm,0,sizeof(pcm));
        for(int i=0;i<n;i++){
            if(b[i].is_input||b[i].channel_num<0||b[i].channel_num>=8)return ASE_InvalidParameter;
            for(int j=0;j<2;j++)b[i].buffers[j]=pcm[j][b[i].channel_num];
        }
        cb=*c;block=frames;return ASE_OK;
    }
    long dispose_buffers() override{long r=stop();if(r==ASE_OK)block=0;return r;}
    long control_panel() override{return ASE_NotPresent;}
    long future(long,void*) override{return ASE_NotPresent;}
    long output_ready() override{return ASE_NotPresent;}
} driver;
#include "refill_wait.h"
static DWORD WINAPI pump(void *arg){
    auto *a=(Audio*)arg;
    Stream *s=stream;
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_HIGHEST);
    timeBeginPeriod(1);
    RefillWait refill(get(s->missing));
    uint32_t n=a->block,w=get(s->writePos),flip=0;
    put(s->running,1u);
    while(get(a->run)&&get(s->magic)==SIGNATURE){
        // Reserve enough input to cover a fractional-rate pull on the next callback.
        if(w-get(s->readPos)>=get(s->period)+get(s->reserve)){refill.wait(get(s->missing));continue;}
        a->cb.buffer_switch(flip,1);
        uint32_t peaks[8]={},peak=0,clips=0;
        auto &channels=pcm[flip];
        for(uint32_t i=0;i<n;i++){
            float v[8];
            for(int ch=0;ch<8;ch++){
                v[ch]=channels[ch][i]*(1.0f/2147483648.f);
                uint32_t level=(uint32_t)(fabsf(v[ch])*10000);
                if(level>peaks[ch])peaks[ch]=level;
            }
            for(int k=0;k<2;k++){
                float f=(v[k]+v[2+k]+v[4+k]+v[6+k])*.25f;
                if(f>1||f< -1)clips++;
                uint32_t level=(uint32_t)(fabsf(f)*10000);if(level>peak)peak=level;
                s->stereo[(w+i)%CAP][k]=f;
            }
        }
        w+=n;put(s->writePos,w);
        put(a->position,get(a->position)+n);
        put(s->switches,get(s->switches)+1);
        put(s->clips,get(s->clips)+clips);put(s->peak,peak);
        for(int ch=0;ch<8;ch++)put(s->peaks[ch],peaks[ch]);
        flip^=1;
    }
    put(s->running,0u);timeEndPeriod(1);return 0;
}
struct Factory final : IClassFactory{
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void **p) override{
        *p=nullptr;
        if(!IsEqualGUID(id,IID_IUnknown)&&!IsEqualGUID(id,IID_IClassFactory))return E_NOINTERFACE;
        *p=this;return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return 2;}
    ULONG STDMETHODCALLTYPE Release() override{return 1;}
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown *outer,REFIID iid,void **p) override{
        if(outer)return CLASS_E_NOAGGREGATION;
        return driver.QueryInterface(iid,p);
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL) override{return S_OK;}
} factory;
extern "C" __declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID id,REFIID iid,void **p){
    if(!IsEqualGUID(id,cid))return CLASS_E_CLASSNOTAVAILABLE;
    return factory.QueryInterface(iid,p);
}
extern "C" __declspec(dllexport) HRESULT WINAPI DllCanUnloadNow(){return S_FALSE;}
