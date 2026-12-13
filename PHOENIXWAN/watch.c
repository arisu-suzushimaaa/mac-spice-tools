#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/usb/IOUSBLib.h>
#include <stdio.h>
#include <unistd.h>
#include <time.h>
static double now(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec + t.tv_nsec*1e-9;
}
static CFMutableDictionaryRef controller_match(void) {
    CFMutableDictionaryRef m=IOServiceMatching("IOUSBHostDevice");
    int v=0x1ccf,p=0x8048;
    CFNumberRef vid=CFNumberCreate(NULL,kCFNumberIntType,&v),pid=CFNumberCreate(NULL,kCFNumberIntType,&p);
    CFDictionarySetValue(m,CFSTR("idVendor"),vid);
    CFDictionarySetValue(m,CFSTR("idProduct"),pid);
    CFRelease(vid); CFRelease(pid);
    return m;
}
static IOReturn clear_joystick(io_service_t s,int attempt) {
    IOCFPlugInInterface **plug=NULL; SInt32 score=0;
    IOReturn err=IOCreatePlugInInterfaceForService(s,kIOUSBDeviceUserClientTypeID,kIOCFPlugInInterfaceID,&plug,&score);
    if(err||!plug)return err?err:kIOReturnNotReady;
    IOUSBDeviceInterface **dev=NULL;
    (*plug)->QueryInterface(plug,CFUUIDGetUUIDBytes(kIOUSBDeviceInterfaceID),(void**)&dev);
    (*plug)->Release(plug);
    if(!dev)return kIOReturnNotReady;
    // Standard USB CLEAR_FEATURE(ENDPOINT_HALT) for the joystick IN endpoint only.
    IOUSBDevRequest req={.bmRequestType=0x02,.bRequest=1,.wValue=0,.wIndex=0x81,.wLength=0,.pData=NULL};
    const unsigned delays[]={85000,40000,130000,175000};
    usleep(delays[attempt%4]);
    err=(*dev)->DeviceRequest(dev,&req);
    (*dev)->Release(dev);return err;
}

#include <assert.h>
#include <stdarg.h>
#include <string.h>
#include <sys/stat.h>
#include <stdlib.h>

typedef struct {
    uint64_t id;
    uint32_t port;
    double previous, first;
    int arrivals, attempts;
} State;
static State state;
static CFRunLoopTimerRef timer;
static int observe;
static void note(const char *fmt, ...) {
    FILE *f=observe ? stdout : fopen("recovery.log","a");
    if (!f) return;
    struct stat st;
    if (!observe && !fstat(fileno(f),&st) && st.st_size>65536) {
        fclose(f);
        if(rename("recovery.log","previous.log"))return;
        f=fopen("recovery.log","a");
        if(!f)return;
    }
    time_t t=time(NULL);
    char stamp[32];strftime(stamp,sizeof stamp,"%F %T",localtime(&t));
    fprintf(f,"%s ",stamp);
    va_list args;va_start(args,fmt);vfprintf(f,fmt,args);va_end(args);
    fputc('\n',f);
    if(observe)fflush(f);else fclose(f);
}
// One attachment or a quick manual reconnect never sends a USB request.
// Only count distinct macOS USB service IDs on the same physical port.
enum { IGNORE=-1, NEW=-2, LIMIT=-3 };
static int arrival(State *s, uint32_t port, uint64_t id, double t) {
    if(!port||!id||s->id==id)return IGNORE;
    if(!s->id||s->port!=port||t-s->previous>=3 ||
       (s->arrivals<3 && t-s->first>3)) {
        *s=(State){.id=id,.port=port,.first=t,.previous=t,.arrivals=1};
        return NEW;
    }
    s->previous=t;s->id=id;
    if(s->arrivals<3)++s->arrivals;
    if(s->arrivals<3)return IGNORE;
    if(s->attempts>=8){
        if(s->attempts==8){s->attempts++;return LIMIT;}
        return IGNORE;
    }
    return s->attempts++;
}
static uint32_t get_port(io_service_t dev) {
    CFTypeRef name=IORegistryEntryCreateCFProperty(dev,CFSTR("USB Product Name"),NULL,0);
    if(!name)return 0;
    int ok=CFEqual(name,CFSTR("Controller INF&BMS"));
    CFRelease(name);
    if(!ok)return 0;
    CFTypeRef value=IORegistryEntryCreateCFProperty(dev,CFSTR("locationID"),NULL,0);
    int64_t port=0;
    if(value){
        if(CFGetTypeID(value)==CFNumberGetTypeID())
            CFNumberGetValue(value,kCFNumberSInt64Type,&port);
        CFRelease(value);
    }
    return (uint32_t)port;
}
static int unique_current(uint64_t id) {
    io_iterator_t it=0;
    if(IOServiceGetMatchingServices(kIOMainPortDefault,controller_match(),&it))return 0;
    int count=0,found=0;
    io_service_t dev;
    while((dev=IOIteratorNext(it))){
        if(get_port(dev)){
            ++count;
            uint64_t rid=0;
            if(!IORegistryEntryGetRegistryEntryID(dev,&rid)&&rid==id)found=1;
        }
        IOObjectRelease(dev);
    }
    IOObjectRelease(it);return count==1 && found;
}
static void check_stable(CFRunLoopTimerRef t,void *info) {
    (void)t;(void)info;
    if(!unique_current(state.id))return;
    note(state.attempts ? "Connection stable for six seconds after recovery attempts." :
        "Connection stable for six seconds. No USB request sent.");
}
static void connected(void *context,io_iterator_t it) {
    (void)context;
    io_service_t dev;
    while((dev=IOIteratorNext(it))){
        uint64_t id=0;
        uint32_t port=get_port(dev);
        if(port && !IORegistryEntryGetRegistryEntryID(dev,&id) && id!=state.id){
            int action=arrival(&state,port,id,now());
            if(action==NEW)note("PHOENIXWAN detected. Checking for repeated resets.");
            if(action==LIMIT)note("Eight tries reached. Waiting for a new connection.");
            if(action>=0 && unique_current(id)){
                if(observe)note("Reset loop detected in observation mode.");
                else {
                    IOReturn result=clear_joystick(dev,action);
                    note("Joystick recovery attempt %d returned 0x%x",action+1,result);
                }
            }
            CFRunLoopTimerSetNextFireDate(timer,CFAbsoluteTimeGetCurrent()+6.0);
        }
        IOObjectRelease(dev);
    }
}
static void test(void) {
    State s={0};
    assert(arrival(&s,12,1,1)==NEW);
    assert(arrival(&s,12,1,1.1)==IGNORE);
    assert(arrival(&s,12,2,1.4)==IGNORE);
    assert(s.attempts==0);
    assert(arrival(&s,13,3,1.5)==NEW);
    assert(arrival(&s,13,4,2)==IGNORE);
    for(int n=0;n<8;n++)assert(arrival(&s,13,5+n,2.5+n*0.5)==n);
    assert(arrival(&s,13,13,6.5)==LIMIT);
    assert(arrival(&s,13,14,7)==IGNORE);
    assert(arrival(&s,13,15,12)==NEW);
    assert(arrival(&s,13,16,14)==IGNORE);
    assert(arrival(&s,13,17,16)==NEW);
    assert(s.attempts==0);
    assert(arrival(&s,13,18,16.5)==IGNORE);
    assert(arrival(&s,13,19,17)==0);
    puts("PASS: stable, duplicate events, manual reconnect, port change, reset loop, attempt cap and re-arm");
}
int main(int argc,char **argv) {
    umask(077);
    if(argc==2 && !strcmp(argv[1],"--test")){test();return 0;}
    observe=argc==2 && !strcmp(argv[1],"--observe");
    if(argc>1&&!observe)return 2;
    IONotificationPortRef n=IONotificationPortCreate(kIOMainPortDefault);
    if(!n)return 1;
    CFRunLoopRef loop=CFRunLoopGetCurrent();
    CFRunLoopAddSource(loop,IONotificationPortGetRunLoopSource(n),kCFRunLoopDefaultMode);
    timer=CFRunLoopTimerCreate(NULL,CFAbsoluteTimeGetCurrent()+86400,86400,0,0,check_stable,NULL);
    if(!timer)return 1;
    CFRunLoopAddTimer(loop,timer,kCFRunLoopDefaultMode);
    io_iterator_t it=0;
    IOReturn r=IOServiceAddMatchingNotification(n,kIOFirstMatchNotification,
        controller_match(),connected,NULL,&it);
    if(r){note("USB notification error 0x%x",r);return 1;}
    note("USB watcher active.");
    connected(NULL,it);
    if(observe)CFRunLoopRunInMode(kCFRunLoopDefaultMode,7,false);
    else CFRunLoopRun();
    IOObjectRelease(it);IONotificationPortDestroy(n);
    CFRelease(timer);return 0;
}
