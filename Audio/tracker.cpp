#include <regex>
// CrossOver only. All decoding, file access and matching run off the render thread.
#include <algorithm>
#include <map>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include <thread>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <Accelerate/Accelerate.h>
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/mem.h>
}
#include "stream.h"
using namespace std;
constexpr int block=512, span=4096;
struct View {
    const uint8_t *p=nullptr;
    size_t n=0;
    View part(size_t off,size_t size)const {
        if(off>n || size>n-off)return {};
        return {p+off,size};
    }
    uint32_t u(size_t i)const { uint32_t v=0;if(part(i,4).n)memcpy(&v,p+i,4);return v; }
    uint32_t be(size_t i)const {return __builtin_bswap32(u(i));}
    bool s3()const {return u(0)==0x30503353;}
    View sample(int id)const {
        if(id<=0||id>65535)return {};
        size_t pos=u(s3()?8*id:72+4*(id-1));
        if(!pos || (u(pos)!=0x39584432 && u(pos)!=0x30563353))return {};
        return part(pos+u(pos+4),u(pos+8));
    }
};
struct File {
    vector<uint8_t> bytes;
    View read(const string& path){
        ifstream f(path,ios::binary|ios::ate);
        auto size=f.tellg();
        if(size<=0||size>256*1024*1024)return {};
        bytes.resize(size);
        if(!f.seekg(0).read((char*)bytes.data(),size))return {};
        return {bytes.data(),bytes.size()};
    }
};
static string legacyExtension(){
    const char *value=getenv("MWT_BANK_EXT");
    if(!value || !*value || strlen(value)>10 || strspn(value,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=strlen(value))
        return "";
    return string(".")+value;
}
struct Bank {
    File a,b;
    View chart,bank;
    bool open(const string& id,char variant){
        string path="data/sound/"+id;
        View all=a.read(path+".ifs");
        if(!all.n){
            path+="/"+id;
            chart=a.read(path+".1");
            bank=b.read(path+".s3p");
            if(!bank.n&&!legacyExtension().empty())bank=b.read(path+(variant?string(1,variant):"")+legacyExtension());
        }else{
            size_t base=all.be(16);
            if(base<48||base>all.n)return false;
            bool selected=false;
            for(int pad=0;pad<=16;pad+=4){
                for(size_t i=base-12-pad;i>=36;i-=12){
                    auto pos=all.be(i);
                    View v=all.part(base+pos,all.be(i+4));
                    if(v.n<64)break;
                    if(v.u(0)==80||v.u(0)==96||v.u(0)==112)chart=v;
                    else if(v.sample(1).n){
                        string name((const char*)v.p,strnlen((const char*)v.p,12));
                        bool exact=variant&&!name.empty()&&tolower(name.back())==variant;
                        if(name.find("_pre")==string::npos && (exact||(!selected&&v.n>bank.n))){
                            bank=v;selected=exact;
                        }
                    }
                    if(!pos)break;
                }
            }
        }
        return bank.n && chart.n;
    }
};
static int readSample(void *ctx,uint8_t *dest,int n){
    auto &v=*(View*)ctx;
    if(!v.n)return AVERROR_EOF;
    int count=min((size_t)n,v.n);
    memcpy(dest,v.p,count);v.p+=count;v.n-=count;
    return count;
}
static vector<float> decode(View input,int limit){
    vector<float> x;
    if(!input.n)return x;
    const AVInputFormat *fmt=av_find_input_format(input.u(0)==0x46464952?"wav":"asf");
    auto *buf=(uint8_t*)av_malloc(8192);
    AVIOContext *io=buf?avio_alloc_context(buf,8192,0,&input,readSample,nullptr,nullptr):nullptr;
    if(!io){av_free(buf);return x;}
    AVFormatContext *fc=avformat_alloc_context();
    AVCodecContext *cc=nullptr;
    AVPacket *pkt=av_packet_alloc();AVFrame *f=av_frame_alloc();
    do{
        if(!fc||!pkt||!f||!fmt)break;
        fc->pb=io;fc->flags|=AVFMT_FLAG_CUSTOM_IO;
        if(avformat_open_input(&fc,nullptr,fmt,nullptr)<0||!fc->nb_streams)break;
        auto *par=fc->streams[0]->codecpar;
        if(par->sample_rate!=RATE||par->ch_layout.nb_channels!=2)break;
        const AVCodec *codec=avcodec_find_decoder(par->codec_id);
        if(!codec||!(cc=avcodec_alloc_context3(codec)))break;
        if(avcodec_parameters_to_context(cc,par)<0||avcodec_open2(cc,codec,nullptr)<0)break;
        while((int)x.size()<limit){
            bool end=av_read_frame(fc,pkt)<0;
            int ok=avcodec_send_packet(cc,end?nullptr:pkt);
            av_packet_unref(pkt);
            if(ok<0)break;
            while(avcodec_receive_frame(cc,f)>=0){
                for(int j=0;j<f->nb_samples&&(int)x.size()<limit;j++){
                    float v;
                    if(f->format==AV_SAMPLE_FMT_S16){
                        const auto *p=(const int16_t*)f->data[0]+2*j;
                        v=(p[0]+p[1])/65536.f;
                    }else if(f->format==AV_SAMPLE_FMT_FLTP){
                        v=(((float*)f->data[0])[j]+((float*)f->data[1])[j])*.5f;
                    }else v=0;
                    x.push_back(v);
                }
                av_frame_unref(f);
            }
            if(end)break;
        }
    }while(false);
    av_frame_free(&f);av_packet_free(&pkt);avcodec_free_context(&cc);
    avformat_close_input(&fc);av_freep(&io->buffer);avio_context_free(&io);
    return x;
}

static float dot(const float *x,const float *y,int n){
    float a=0;vDSP_dotpr(x,1,y,1,&a,n);return a;
}
static float correlation(const float *x,const float *y,int n){
    return dot(x,y,n)/sqrtf(1e-16f+dot(x,x,n)*dot(y,y,n));
}
static void difference(float *x,int n){
    for(int i=0;i<n-1;i++)x[i]=x[i+1]-x[i];
    x[n-1]=0;
}
struct Event {int ms,id;bool automatic;};
struct Hit {double time,lead;bool automatic;};
static double median(vector<double> v){
    auto mid=v.begin()+v.size()/2;nth_element(v.begin(),mid,v.end());return *mid;
}
// Times are in milliseconds. Estimate chart lead relative to the undisturbed
// device clock by adding back the extra input samples already consumed.
struct Controller {
    deque<Hit> recent;
    deque<Hit> history;
    double next=0,lastGood=-1e6,rate=0;
    int ppm=0;
    bool locked=false;
    void tick(double now,double consumed){
        if(now<next)return;
        next=now+500;
        while(!recent.empty()&&recent.front().time<now-3000)recent.pop_front();
        while(!history.empty()&&history.front().time<now-18000)history.pop_front();
        vector<double> leads,autoLeads,times;
        for(auto h:recent){
            leads.push_back(h.lead);times.push_back(h.time);
            if(h.automatic)autoLeads.push_back(h.lead);
        }
        if(leads.size()>=5 && times.back()-times.front()>800){
            double lead=median(leads);
            int near=0;
            for(double e:leads)near+=fabs(e-lead)<22;
            if(near>=int(leads.size()*.6)&&near>=4){
                double t=median(times);
                bool confirmed=autoLeads.size()>=2&&fabs(median(autoLeads)-lead)<22;
                if(confirmed)lead=median(autoLeads);
                if(history.empty()||t>history.back().time+200)history.push_back({t,lead,confirmed});
                vector<double> slopes;
                for(auto h:history)if(t-h.time>=3500)slopes.push_back((lead-h.lead)/(t-h.time));
                if(!slopes.empty()){
                    double slope=clamp(median(slopes),-.002,.008);
                    if(!locked && confirmed && lead>32 && slope>.0016 && slopes.size()>=3){
                        locked=true;rate=slope;
                        printf("Sync: drift confirmed at %.2fs, lead %.1f ms, rate %.2f ms/s\n",now/1000,lead,slope*1000);
                    }
                    if(locked){
                        rate=rate*.78+.22*slope;
                        // Settle over several seconds, keeping rate changes small.
                        double error=lead+rate*(now-t)-consumed;
                        double desired=clamp(rate+error/5800,0.,.011);
                        ppm+=clamp(int(round(desired*1e6))-ppm,-1200,1200);
                        lastGood=now;
                    }
                }
            }
        }
        if(now-lastGood>3500)ppm=max(0,ppm-1500);
    }
};
struct Tracker {
    vector<Event> events;
    vector<float> bgm;
    vector<vector<float>> sounds;
    vector<int> anchors;
    int last=0;
    long origin=-1;
    map<long,float> votes;
    Controller ctl;
    bool prepare(const string& id,char variant){
        Bank source;
        if(!source.open(id,variant))return false;
        const auto &chart=source.chart;
        int version=2;
        if(!chart.u(20))version=0;
        View ev=chart.part(chart.u(version*8),chart.u(version*8+4));
        int lanes[8]={},highest=0,bgid=0,start=0;
        size_t longest=0;
        for(size_t j=0;j+8<=ev.n;j+=8){
            int ms=ev.u(j),k=ev.p[j+4],l=ev.p[j+5],s=ev.u(j+4)>>16;
            if(ms<0||ms>=400000)break;
            if(k==2&&l<8)lanes[l]=s;
            if(k==0&&l<8)s=lanes[l];
            else if(k!=7)continue;
            if(!s)continue;
            if(k==7 && ms<10000 && source.bank.sample(s).n>longest){
                longest=source.bank.sample(s).n;bgid=s;start=ms;
            }
            events.push_back({ms,s,k==7});highest=max(highest,s);
        }
        if(!bgid||highest>12000||events.size()>25000)return false;
        bgm=decode(source.bank.sample(bgid),RATE*360);
        if(bgm.size()<RATE*20)return false;
        for(int sec=0;sec<11;sec++){
            int best=0;float energy=0;
            for(int j=sec*RATE/block*block;j<(sec+1)*RATE;j+=span){
                float e=dot(&bgm[j],&bgm[j],span);
                if(e>energy){best=j;energy=e;}
            }
            if(energy>1e-4)anchors.push_back(best);
        }
        events.erase(remove_if(events.begin(),events.end(),[&](Event& e){
            e.ms-=start;return e.id==bgid||e.ms<0;
        }),events.end());
        if(events.empty()||anchors.size()<2)return false;
        sounds.resize(highest+1);
        for(auto e:events){
            auto &x=sounds[e.id];
            if(!x.empty())continue;
            x=decode(source.bank.sample(e.id),span);
            if(x.size()<512)x.assign(1,0);
            difference(x.data(),x.size());
        }
        last=events.back().ms;
        return true;
    }
    // Input windows begin on the game's 512-frame ASIO boundaries.
    int analyze(long cursor,const float *x,double extra,bool simulate=false){
        if(origin<0){
            for(int a:anchors){
                if(cursor<a)continue;
                float c=correlation(x,&bgm[a],span);
                if(c<.19)continue;
                float dx[span],dy[span];
                memcpy(dx,x,sizeof(dx));memcpy(dy,&bgm[a],sizeof(dy));
                difference(dx,span);difference(dy,span);
                if(correlation(dx,dy,span)<.085)continue;
                long candidate=cursor-a;
                votes[candidate]+=c;
                if(votes[candidate]>1.05){origin=candidate;printf("Sync: backing track aligned at frame %ld\n",origin);break;}
            }
            return 0;
        }
        long t=cursor-origin;
        if(t<0||t+span>(long)bgm.size())return 0;
        double ms=t/44.1;
        if(ms>last+150)return 0;
        float residual[span];
        auto y=&bgm[t];
        float f=dot(x,y,span)/(1e-10f+dot(y,y,span));
        for(int i=0;i<span;i++)residual[i]=x[i]-f*y[i];
        difference(residual,span);
        // On replay input the original chart events cannot move. Model how
        // much earlier the same source audio would reach the device instead.
        double expected=ms+(simulate?extra:0);
        auto it=lower_bound(events.begin(),events.end(),expected-55,
            [](const Event&e,double t){return e.ms<t;});
        float best=.30f;
        const Event *found=nullptr;
        for(;it!=events.end()&&it->ms<expected+155;it++){
            auto &s=sounds[it->id];
            if(s.size()<512)continue;
            float score=correlation(residual,s.data(),s.size()-1);
            if(score>best){best=score;found=&*it;}
        }
        double wall=ms-(simulate?0:extra);
        if(found)ctl.recent.push_back({wall,found->ms-wall,found->automatic});
        ctl.tick(wall,extra);
        return ctl.ppm;
    }
};

#include "control.h"
struct Monitor {
    Control &control;
    Stream *s;
    string id;
    char variant=0;
    unique_ptr<Tracker> track;
    uint32_t cursor=0,extra0=0;
    long elapsed=0;
    long report=0;
    bool staged=false;
    const bool offline=getenv("MWT_ONLINE")==nullptr||strcmp(getenv("MWT_ONLINE"),"1")!=0;
    explicit Monitor(Control& c):control(c),s(c.stream){}
    void reset(){
        put(control.target,0u);
        if(track&&track->ctl.locked)printf("Sync: stage ended, extra %.1f ms\n",(get(control.extra)-extra0)/44.1);
        track.reset();
        staged=false;
    }
    void begin(){
        put(control.target,0u);
        track.reset();
        if(id.empty()||get(s->nsamples)!=block)return;
        auto tmp=make_unique<Tracker>();
        if(!tmp->prepare(id,variant)){puts("Sync: unsupported bank, using normal rate");return;}
        track=std::move(tmp);
        extra0=get(control.extra);
        cursor=get(s->writePos);
        elapsed=0;
        report=RATE*10;
        printf("Sync: monitoring %zu chart events\n",track->events.size());
    }
    void line(const string &l){
        if(l.find("I:StageInit: 10")!=string::npos){
            reset();staged=true;begin();
        }else if(l.find("music.reg result")!=string::npos||
                 l.find("stopping subsystems")!=string::npos||
                 (track && track->origin>=0 && l.find("assistant_change_1p")!=string::npos)){
            reset();
        }else if(l.find("avshook: avs_fs_open:")!=string::npos){
            static const string other=legacyExtension();
            if(l.find(".s3p ")==string::npos && (other.empty()||l.find(other+" ")==string::npos))return;
            if(l.find("_pre")!=string::npos)return;
            static const regex bank(R"(/(?:data/sound/|in)([0-9]{5})/[^ ]*?([a-zA-Z]?)\.[a-zA-Z0-9]+ )");
            smatch m;
            if(!regex_search(l,m,bank))return;
            string next=m[1].str();
            char v=m[2].length()?tolower(m[2].str()[0]):0;
            if(next==id&&v==variant&&track)return;
            id=next;variant=v;
            // Offline attract playback loads a full bank without StageInit.
            // A subsequent manual start always resets the clock above.
            if(staged||offline)begin();
        }
    }
    void process(){
        if(!track)return;
        auto available=get(s->writePos)-cursor;
        if(available>CAP-block*2){
            // Never read a ring slot that the driver may be overwriting.
            reset();puts("Sync: monitor fell behind, using normal rate");return;
        }
        while(available>=span){
            float x[span];
            for(int j=0;j<span;j++){
                auto p=s->stereo[(cursor+j)%CAP];
                x[j]=(p[0]+p[1])*.5f;
            }
            if(get(s->writePos)-cursor>CAP-block){reset();return;}
            double extra=(get(control.extra)-extra0)/44.1;
            auto rate=track->analyze(elapsed,x,extra);
            put(control.target,(uint32_t)rate);
            if(track->origin>=0 && elapsed-track->origin>=report){
                vector<double> leads;
                for(const auto &h:track->ctl.recent)
                    if(h.automatic)leads.push_back(h.lead-extra);
                if(leads.size()>=3)
                    printf("Sync: %lds, %zu automatic matches, median lead %.2f ms\n",
                           report/RATE,leads.size(),median(leads));
                report+=RATE*10;
            }
            elapsed+=block;cursor+=block;available-=block;
            if((track->origin<0&&elapsed>RATE*45L)||
               (track->origin>=0&&elapsed-track->origin>(track->last+400)*44.1)){
                reset();return;
            }
        }
    }
};
extern "C" void *follow_chart(void *arg){
    auto &ctl=*(Control*)arg;
    try{
        av_log_set_level(AV_LOG_QUIET);
        Monitor monitor(ctl);
        // Spice opens a fresh game log before starting ASIO.
        while(!get(ctl.stop)&&!get(ctl.stream->running))usleep(50000);
        // Use a regular file descriptor. The buffered reader can retain EOF
        // when Wine appends more data after startup on macOS.
        int fd=open("log.txt",O_RDONLY|O_CLOEXEC);
        if(fd<0){puts("Sync: no game log");return nullptr;}
        string pending;
        char buffer[32768];
        printf("Sync: watching CrossOver stage starts (offline=%d)\n",monitor.offline);
        while(!get(ctl.stop)){
            ssize_t n;
            while((n=read(fd,buffer,sizeof(buffer)))>0){
                pending.append(buffer,n);
                size_t pos=0,end;
                while((end=pending.find('\n',pos))!=string::npos){
                    monitor.line(pending.substr(pos,end-pos));
                    pos=end+1;
                }
                pending.erase(0,pos);
                if(pending.size()>65536)pending.clear();
            }
            if(n<0&&errno!=EINTR)break;
            monitor.process();
            usleep(25000);
        }
        close(fd);
        monitor.reset();
    }catch(...){put(ctl.target,0u);puts("Sync: monitor stopped, using normal rate");}
    return nullptr;
}
