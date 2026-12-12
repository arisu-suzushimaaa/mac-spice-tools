// Closed loop: the backing track advances in source samples while events
// follow a separately adjustable wall clock. Nothing is saved or played.
#include <cassert>
#include <random>
#include "tracker.cpp"
extern "C" Control *start_test(Stream *);
extern "C" void advance_device(Stream *);
int main(){
    av_log_set_level(AV_LOG_QUIET);
    Stream s={};
    auto &ctl=*start_test(&s);
    Monitor monitor(ctl);
    // All signal data is generated in memory. No chart or audio file is read.
    std::mt19937 noise(739);
    auto fill=[&](vector<float>& dst,int count){
        dst.resize(count);
        for(float &x:dst)x=(float(noise())/float(noise.max())-.5f)*.5f;
    };
    vector<vector<float>> waves(32);
    for(auto &x:waves)fill(x,span);
    for(double drift:{0.0051,0.,0.}){
        monitor.track=make_unique<Tracker>();
        monitor.elapsed=0;
        monitor.cursor=s.writePos;
        monitor.extra0=ctl.extra;
        monitor.report=RATE*10;
        auto &tracker=*monitor.track;
        fill(tracker.bgm,104*RATE);
        tracker.anchors={0,block*10,block*20};
        tracker.sounds=waves;
        for(auto &x:tracker.sounds)difference(x.data(),x.size());
        for(int ms=1000;ms<102000;ms+=110)
            tracker.events.push_back({ms,int(noise()%waves.size()),true});
        tracker.last=tracker.events.back().ms;
        auto &events=tracker.events;
        vector<float> mix=tracker.bgm;
        size_t i=0;
        double worst=0;
        uint32_t extra0=ctl.extra;
        long w=0;
        for(long clock=0;clock<101*44100;clock+=block){
            auto now=clock/44.1;
            while(s.writePos-s.readPos<s.period+s.reserve){
                while(i<events.size()&&events[i].ms<=now*(1+drift)){
                    auto e=events[i++];
                    auto &x=waves[e.id];
                    for(size_t j=0;j<x.size();j++)mix[w+j]+=x[j];
                }
                for(int j=0;j<block;j++){
                    auto frame=s.stereo[(s.writePos+j)%CAP];
                    frame[0]=frame[1]=mix[w+j]*.16f;
                }
                w+=block;s.writePos+=block;
            }
            advance_device(&s);
            if((clock/block)%3==0)monitor.process();
            assert(monitor.track);
            double residual=(ctl.extra-extra0)/44.1-now*drift;
            if(now>35000)worst=max(worst,abs(residual));
        }
        printf("drift %.1f ms/s: peak residual after 35s %.2f ms, extra frames %u, underruns %u\n",
            drift*1000,worst,ctl.extra-extra0,s.late);
        assert(tracker.origin>=0);
        assert(drift?worst<30:ctl.extra==extra0);
        monitor.line("I:music.reg result");
        assert(ctl.target==0&&!monitor.track);
        // Let the rate ramp back down as it would on the results screen.
        for(int n=0;n<250;n++){
            while(s.writePos-s.readPos<s.period+s.reserve)s.writePos+=block;
            advance_device(&s);
        }
        assert(ctl.applied==0);
    }
}
