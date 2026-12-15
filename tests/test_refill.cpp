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
    constexpr uint64_t ms=1000000;
    RefillWait waiter(17);
    elapsed=900000;
    waiter.wait(17);waiter.wait(17);
    assert(delays==2 && !sleeps && !yields);
    // A small late wake must leave room for a larger one 250 ms later.
    elapsed=2500000;
    waiter.wait(17);
    const auto late=now;
    for(int i=0;i<12;i++){waiter.wait(17);now+=ms;}
    assert(yields==12 && delays==3);
    elapsed=900000;
    waiter.wait(17);
    assert(delays==4);
    now=late+250*ms;
    elapsed=10*ms;
    waiter.wait(17);
    for(int i=0;i<64;i++){waiter.wait(17);now+=ms;}
    assert(yields==76 && delays==5);
    // A missed buffer alone can trigger protection. Repeated misses
    // exhaust the remaining credit, then normal waits resume.
    elapsed=900000;
    waiter.wait(18);
    assert(yields==77);
    now+=22*ms;
    waiter.wait(19);
    assert(delays==6);
    now+=1000*ms;
    waiter.wait(20);
    assert(yields==78);
    now+=64*ms;
    waiter.wait(20);
    assert(delays==7);

    unavailable=true;
    RefillWait missing(0);
    missing.wait(1);
    unavailable=false;disabled=true;
    RefillWait old(0);
    old.wait(1);
    disabled=false;fail=true;
    RefillWait broken(0);
    broken.wait(0);broken.wait(0);
    assert(sleeps==3 && delays==8 && yields==78);
    puts("OK: ordinary wakes, clustered delays, missing audio, budget refill, fallback and opt-out");
}
