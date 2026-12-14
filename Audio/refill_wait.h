#pragma once
// The queue decides when to request a block. No timer advances the sample
// cursor. Use a per-thread relative wait instead of a shared periodic timer.
class RefillWait {
    using Delay=LONG (WINAPI*)(BOOLEAN,LARGE_INTEGER*);
    Delay delay=nullptr;
    uint64_t yieldUntil=0, nextBurst=0;
public:
    RefillWait(){
        char value[2];
        if(GetEnvironmentVariableA("MWT_ASIO_TIMER",value,sizeof(value))==1 && value[0]=='0')return;
        HMODULE nt=GetModuleHandleW(L"ntdll.dll");
        if(nt)delay=reinterpret_cast<Delay>(GetProcAddress(nt,"NtDelayExecution"));
    }
    void wait(){
        if(!delay){Sleep(1);return;}
        const uint64_t before=nanoseconds();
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
        // A 2 ms wake consumes most of a 117-frame device interval. Cover
        // an observed 60 ms cluster, with at most 80 ms per second of yields.
        if(after>=nextBurst && after-before>=2000000){
            yieldUntil=after+80000000;
            nextBurst=after+1000000000;
        }
    }
};
