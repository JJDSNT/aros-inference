#ifndef INF_ASYNC_TRACE_H
#define INF_ASYNC_TRACE_H

#include <stdint.h>

typedef struct {
    uint64_t between, acquired, finished;
    uint64_t cpu_before, cpu_after;
} InfBackendTrace;

#ifdef INFERENCE_TRACE_REQUESTS
#include <time.h>

static inline uint64_t inf_trace_clock(clockid_t clock)
{
    struct timespec time;
    return clock_gettime(clock, &time) == 0
        ? (uint64_t)time.tv_sec * 1000000 + time.tv_nsec / 1000 : 0;
}

static inline uint64_t inf_trace_wall(void)
{
    return inf_trace_clock(CLOCK_MONOTONIC);
}

static inline uint64_t inf_trace_cpu(void)
{
    return inf_trace_clock(CLOCK_THREAD_CPUTIME_ID);
}
#endif

#endif
