// Simulate the wait API and clock. No audio device or Wine process is needed.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#define WINAPI
using LONG=int32_t;
using BOOLEAN=uint8_t;
using HMODULE=void*;
struct LARGE_INTEGER { int64_t QuadPart; };
static constexpr BOOLEAN FALSE=0;
static uint64_t now,elapsed;
static int sleeps,yields,delays;
static bool disabled,unavailable,fail;
static uint64_t nanoseconds(){return now;}
static void Sleep(unsigned ms){assert(ms==1);sleeps++;}
static void SwitchToThread(){yields++;}
static unsigned GetEnvironmentVariableA(const char *key,char *out,unsigned n){
    assert(!strcmp(key,"MWT_ASIO_TIMER") && n>=2);
    if(!disabled)return 0;
    strcpy(out,"0");
    return 1;
}
static HMODULE GetModuleHandleW(const wchar_t *){return unavailable?nullptr:&now;}
static LONG delay(BOOLEAN alertable,LARGE_INTEGER *interval){
    assert(!alertable && interval->QuadPart==-8000);
    now+=elapsed;
    delays++;
    return fail?-1:0;
}
static auto GetProcAddress(HMODULE,const char *name){
    assert(!strcmp(name,"NtDelayExecution"));
    return delay;
}
#include "../Audio/refill_wait.h"
int main(){
    RefillWait waiter;
    elapsed=900000;
    waiter.wait();waiter.wait();
    assert(delays==2 && !sleeps && !yields);
    elapsed=10000000;
    waiter.wait();
    auto late=now;
    for(int i=0;i<80;i++){
        waiter.wait();
        now+=1000000;
    }
    assert(yields==80 && delays==3);
    waiter.wait();waiter.wait();
    assert(delays==5 && yields==80);
    now=late+1000000000;
    waiter.wait();waiter.wait();
    assert(delays==6 && yields==81);
    unavailable=true;
    RefillWait missing;
    missing.wait();
    unavailable=false;disabled=true;
    RefillWait old;
    old.wait();
    disabled=false;fail=true;
    RefillWait broken;
    broken.wait();broken.wait();
    assert(sleeps==3 && delays==7 && yields==81);
    puts("OK: ordinary wakes, clustered late wakes, cooldown, fallback and opt-out");
}
