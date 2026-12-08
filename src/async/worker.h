#ifndef INF_ASYNC_WORKER_H
#define INF_ASYNC_WORKER_H

#include <exec/semaphores.h>
#include "requests.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Process;

typedef struct InfWorker {
    struct SignalSemaphore gate;
    InfQueue queue;
    struct Task *owner;
    struct Process *process;
    ULONG child_id;
    bool stopping;
    /* Execute outside gate. Notify with gate held after terminal arbitration. */
    void (*execute)(struct InfWorker *, InfQueueEntry *);
    void (*terminal)(struct InfWorker *, InfQueueEntry *);
} InfWorker;

/* Storage survives until the owner has joined. Caller retains the module. */
bool inf_worker_start(InfWorker *worker);
void inf_worker_wake(InfWorker *worker);
void inf_worker_stop(InfWorker *worker);
bool inf_worker_join(InfWorker *worker);

#ifdef __cplusplus
}
#endif

#endif
