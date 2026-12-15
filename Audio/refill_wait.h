#pragma once
// The queue decides when to request a block. No timer advances the sample
// cursor. Use a per-thread relative wait instead of a shared periodic timer.
class RefillWait {
    using Delay=LONG (WINAPI*)(BOOLEAN,LARGE_INTEGER*);
    Delay delay=nullptr;
    // Charge only the protection window requested. A minor overrun should
    // not use up a full second's response to a later, more serious stall.
    static constexpr uint64_t ms=1000000;
    uint64_t yieldUntil=0, credit=80*ms, last=0;
    uint32_t missing=0;
    void protect(uint64_t now,uint64_t duration){
        if(now<yieldUntil)return;
        if(last && now>last){
            const auto elapsed=now-last;
            const auto refill=elapsed>=1000*ms ? 80*ms : elapsed*8/100;
            credit=credit+refill>80*ms ? 80*ms : credit+refill;
        }
        last=now;
        if(credit<8*ms)return;
        if(duration>credit)duration=credit;
        credit-=duration;
        yieldUntil=now+duration;
    }
public:
    explicit RefillWait(uint32_t initialMissing):missing(initialMissing){
        char value[2];
        if(GetEnvironmentVariableA("MWT_ASIO_TIMER",value,sizeof(value))==1 && value[0]=='0')return;
        HMODULE nt=GetModuleHandleW(L"ntdll.dll");
        if(nt)delay=reinterpret_cast<Delay>(GetProcAddress(nt,"NtDelayExecution"));
    }
    void wait(uint32_t lost){
        if(!delay){Sleep(1);return;}
        const uint64_t before=nanoseconds();
        // Catch a late mixer callback too, even if the thread woke on time.
        if(missing!=lost){
            missing=lost;
            protect(before,64*ms);
        }
        if(before<yieldUntil){
            // Keep checking during a cluster of oversleeps. Always yield
            // the processor and let the pump recheck stop and queue state.
            SwitchToThread();
            return;
        }
        LARGE_INTEGER interval;
        interval.QuadPart=-8000; // 0.8 ms in relative 100 ns units
        if(delay(FALSE,&interval)<0){
            delay=nullptr;
            return;
        }
        const uint64_t after=nanoseconds();
        const auto elapsed=after-before;
        if(elapsed>=2*ms)protect(after,elapsed>=5*ms ? 64*ms : 12*ms);
    }
};
