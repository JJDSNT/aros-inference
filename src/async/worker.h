#ifndef INF_ASYNC_WORKER_H
#define INF_ASYNC_WORKER_H

#include <exec/semaphores.h>
#include "requests.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Process;
struct Library;

typedef struct InfWorker {
    struct SignalSemaphore gate;
    InfQueue queue;
    struct Task *owner;
    struct Process *process;
    ULONG child_id;
    ULONG owner_id;
    ULONG stack_bytes;
    bool stopping;
    bool exit_requested;
    /* Execute outside gate. Notify with gate held after terminal arbitration. */
    void (*execute)(struct InfWorker *, InfQueueEntry *);
    bool (*slice)(struct InfWorker *, InfQueueEntry *);
    bool (*slice_ready)(struct InfWorker *, InfQueueEntry *);
    unsigned cursor;
    bool prefer_resume;
    void (*terminal)(struct InfWorker *, InfQueueEntry *);
    /* Optional abandonment recovery after the backend and queue are quiescent. */
    void (*orphaned)(struct InfWorker *);
    /* In this mode the exit callback can dispose of the worker storage. */
    void (*stopped)(struct InfWorker *);
    void (*dos_exit)(IPTR, IPTR);
    IPTR exit_data;
} InfWorker;

/* Storage survives until the owner has joined. Caller retains the module. */
bool inf_worker_start(InfWorker *worker);
void inf_worker_wake(InfWorker *worker);
void inf_worker_quiesce(InfWorker *worker);
void inf_worker_stop(InfWorker *worker);
bool inf_worker_join(InfWorker *worker);

#ifdef __cplusplus
}
#endif

#endif
