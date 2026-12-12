#pragma once
#include <stdio.h>
#include <string.h>
#include <math.h>

// This build does its monitor check between sound initialization and the
// first logo. Match the observed sequence narrowly. A different build,
// missing reports or a major stall must leave playback at normal speed.
// Returns -1 while waiting, 0 for normal playback, 1 for the 1.001 trial.
static int check_startup(FILE *log, double *lost_ms) {
    char line[2048];
    double stamp[21];
    int n=-1;
    while (fgets(line,sizeof(line),log)) {
        if(n<0){
            if(strstr(line,"WrappedIAudioEndpointVolume::SetMasterVolumeLevelScalar"))n=0;
            continue;
        }
        char *p=strstr(line,"Performance statistics reporting every: 120 frames,");
        if(!p || !(p=strstr(p,"elapsed time: ")))continue;
        if(sscanf(p,"elapsed time: %lf seconds",&stamp[n])!=1)return 0;
        if(++n<21)continue;
        if(stamp[20]-stamp[19]<1.2 || stamp[20]-stamp[19]>3.0)return 0;
        // Estimate steady cadence from the median of 19 one-second
        // windows. Exclude initialization and logo loading from the fit.
        double dt[19];
        for(int i=0;i<19;i++){
            double ms=1000*(stamp[i+1]-stamp[i]);
            if(!(ms>=975 && ms<=1025))return 0;
            int j=i;
            while(j && dt[j-1]>ms){dt[j]=dt[j-1];j--;}
            dt[j]=ms;
        }
        double period=round(dt[9]);
        if(period!=1000 && period!=1001)return 0;
        *lost_ms=1000*(stamp[19]-stamp[3])-16*period;
        return *lost_ms>=13 && *lost_ms<=20;
    }
    return -1;
}
