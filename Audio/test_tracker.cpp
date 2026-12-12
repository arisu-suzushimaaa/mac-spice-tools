#include "tracker.cpp"
// Run only in a new directory prepared by the build. Never truncate a game log.
static int test_append(){
    int fd=open("log.txt",O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd<0)return 2;
    Stream s={};s.nsamples=512;s.running=1;
    Control c={};c.stream=&s;
    std::thread worker([&]{follow_chart(&c);});
    usleep(200000);
    dprintf(fd,"M:avshook: avs_fs_open: name: /data/sound/00000/example.s3p mode: 1 flags: 420\n");
    usleep(100000);
    dprintf(fd,"I:StageInit: ");
    usleep(100000);
    dprintf(fd,"10\n");
    usleep(1000000);
    put(c.stop,1u);worker.join();close(fd);
    return 0;
}
int main(int argc,char **argv){
    av_log_set_level(AV_LOG_QUIET);
    if(argc==2 && !strcmp(argv[1],"--test-append"))return test_append();
    Tracker q;
    if(argc<2||!q.prepare(argv[1],0))return 2;
    if(argc==3)return 0;
    float x[span]={};
    double total=0;int maxrate=0,last=0;
    for(long pos=0;fread(x+span-block,sizeof(float),block,stdin)==block;pos+=block){
        if(pos>=span-block){
            int ppm=q.analyze(pos-span+block,x,total,true);
            total+=ppm/1e6*block/44.1;
            maxrate=max(maxrate,ppm);
            if(q.origin>=0&&(pos-q.origin)/441000>last){
                last++;printf("%ds: %.1f ms (%d ppm) ",last*10,total,ppm);
            }
        }
        memmove(x,x+block,(span-block)*sizeof(float));
    }
    printf("\nAdvance: %.2f ms, max ppm %d\n",total,maxrate);
    return q.origin<0?3:0;
}
