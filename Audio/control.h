#pragma once
#include "stream.h"
// Private to the native helper. Do not change the ASIO shared-memory ABI.
typedef struct {
    Stream *stream;
    uint32_t target, extra, stop, enabled, applied;
} Control;
#ifdef __cplusplus
extern "C"
#endif
void *follow_chart(void *);
