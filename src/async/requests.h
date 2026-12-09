#ifndef INF_ASYNC_REQUESTS_H
#define INF_ASYNC_REQUESTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "trace.h"

#ifdef __cplusplus
extern "C" {
#endif

/* All accesses, including reads, require the surrounding scheduler lock. */
enum { INF_QUEUE_SLOTS = 32 };
typedef enum {
    INF_QUEUE_FREE, INF_QUEUE_QUEUED, INF_QUEUE_RUNNING, INF_QUEUE_TERMINAL
} InfQueuePhase;

typedef struct {
    uint64_t generation;
    unsigned slot;
} InfQueueKey;

typedef struct {
    InfQueueKey key;
    const void *session;
    size_t bytes;
    InfQueuePhase phase;
    bool cancel_requested;
    bool effects_started;
    bool canceled;
    bool paused;
    bool partial_pending;
    bool receipt_pending;
    bool handle_live;
#ifdef INFERENCE_TRACE_REQUESTS
    uint64_t admitted, dispatched, published;
    unsigned ready_at_admit, ready_at_dispatch;
    InfBackendTrace backend_trace;
#endif
} InfQueueEntry;

typedef struct {
    InfQueueEntry entries[INF_QUEUE_SLOTS];
    unsigned ready[INF_QUEUE_SLOTS];
    unsigned ready_count;
    size_t retained_bytes;
    uint64_t generation;
} InfQueue;

InfQueueEntry *inf_queue_find(InfQueue *queue, InfQueueKey key);
InfQueueEntry *inf_queue_admit(InfQueue *queue, const void *session, size_t bytes,
                               unsigned session_limit, size_t byte_limit);
/* Roll back an unpublished admission under the same scheduler lock. */
void inf_queue_rollback(InfQueue *queue, InfQueueEntry *entry);
InfQueueEntry *inf_queue_take(InfQueue *queue);
/* True only if the caller must publish a new terminal event. */
bool inf_queue_cancel(InfQueue *queue, InfQueueEntry *entry);
bool inf_queue_begin_effects(InfQueueEntry *entry);
bool inf_queue_finish(InfQueueEntry *entry);
/* True only when the transport may destroy the associated storage. */
bool inf_queue_ack(InfQueue *queue, InfQueueEntry *entry);
bool inf_queue_ack_partial(InfQueue *queue, InfQueueEntry *entry);
bool inf_queue_release(InfQueue *queue, InfQueueEntry *entry);

#ifdef __cplusplus
}
#endif

#endif
