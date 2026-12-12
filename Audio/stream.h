#pragma once
#include <stdint.h>
#define CAP 16384u
#define RATE 44100
#define SIGNATURE 0x4c444a34u
typedef struct {
    uint32_t magic, period, running, missing, switches, nsamples, clips, late;
    uint32_t peaks[8];
    uint32_t readPos, writePos, maxQueued, active, cycles, peak, reserve, phase;
    float stereo[CAP][2];
} Stream;
#define get(p) __atomic_load_n(&(p),__ATOMIC_ACQUIRE)
#define put(p,v) __atomic_store_n(&(p),(v),__ATOMIC_RELEASE)
