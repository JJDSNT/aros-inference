#include "requests.h"

#include <string.h>

InfQueueEntry *inf_queue_find(InfQueue *queue, InfQueueKey key)
{
    if (key.slot >= INF_QUEUE_SLOTS)
        return NULL;
    InfQueueEntry *entry = &queue->entries[key.slot];
    return entry->phase != INF_QUEUE_FREE && entry->key.generation == key.generation
        ? entry : NULL;
}

InfQueueEntry *inf_queue_admit(InfQueue *queue, const void *session, size_t bytes,
                               unsigned session_limit, size_t byte_limit)
{
    if (!session || queue->generation == UINT64_MAX ||
        queue->retained_bytes > byte_limit || bytes > byte_limit - queue->retained_bytes)
        return NULL;

    unsigned slot = INF_QUEUE_SLOTS;
    unsigned retained = 0;
    for (unsigned i = 0; i < INF_QUEUE_SLOTS; ++i) {
        const InfQueueEntry *entry = &queue->entries[i];
        if (entry->phase == INF_QUEUE_FREE) {
            if (slot == INF_QUEUE_SLOTS)
                slot = i;
        } else if (entry->session == session) {
            ++retained;
        }
    }
    if (slot == INF_QUEUE_SLOTS || retained >= session_limit)
        return NULL;

    InfQueueEntry *entry = &queue->entries[slot];
    *entry = (InfQueueEntry) {
        .key = {++queue->generation, slot},
        .session = session,
        .bytes = bytes,
        .phase = INF_QUEUE_QUEUED,
        .receipt_pending = true,
        .handle_live = true
    };
    queue->ready[queue->ready_count++] = slot;
    queue->retained_bytes += bytes;
    return entry;
}

static void remove_ready(InfQueue *queue, unsigned index)
{
    --queue->ready_count;
    memmove(&queue->ready[index], &queue->ready[index + 1],
            (queue->ready_count - index) * sizeof(queue->ready[0]));
}

void inf_queue_rollback(InfQueue *queue, InfQueueEntry *entry)
{
    for (unsigned i = 0; i < queue->ready_count; ++i) {
        if (queue->ready[i] == entry->key.slot) {
            remove_ready(queue, i);
            queue->retained_bytes -= entry->bytes;
            entry->phase = INF_QUEUE_FREE;
            return;
        }
    }
}

InfQueueEntry *inf_queue_take(InfQueue *queue)
{
    for (unsigned i = 0; i < queue->ready_count; ++i) {
        InfQueueEntry *entry = &queue->entries[queue->ready[i]];
        bool running = false;
        for (unsigned j = 0; j < INF_QUEUE_SLOTS; ++j) {
            const InfQueueEntry *other = &queue->entries[j];
            if (other->session == entry->session && other->phase == INF_QUEUE_RUNNING) {
                running = true;
                break;
            }
        }
        if (!running) {
            remove_ready(queue, i);
            entry->phase = INF_QUEUE_RUNNING;
            return entry;
        }
    }
    return NULL;
}

bool inf_queue_cancel(InfQueue *queue, InfQueueEntry *entry)
{
    if (entry->phase == INF_QUEUE_QUEUED) {
        for (unsigned i = 0; i < queue->ready_count; ++i) {
            if (queue->ready[i] == entry->key.slot) {
                remove_ready(queue, i);
                entry->cancel_requested = true;
                entry->canceled = true;
                entry->phase = INF_QUEUE_TERMINAL;
                return true;
            }
        }
    } else if (entry->phase == INF_QUEUE_RUNNING) {
        entry->cancel_requested = true;
    }
    return false;
}

bool inf_queue_begin_effects(InfQueueEntry *entry)
{
    if (entry->phase != INF_QUEUE_RUNNING || entry->cancel_requested)
        return false;
    entry->effects_started = true;
    return true;
}

bool inf_queue_finish(InfQueueEntry *entry)
{
    if (entry->phase != INF_QUEUE_RUNNING)
        return false;
    entry->canceled = entry->cancel_requested && !entry->effects_started;
    entry->phase = INF_QUEUE_TERMINAL;
    return true;
}

static bool reclaim(InfQueue *queue, InfQueueEntry *entry)
{
    if (entry->phase != INF_QUEUE_TERMINAL || entry->receipt_pending ||
        entry->handle_live || entry->partial_pending)
        return false;
    queue->retained_bytes -= entry->bytes;
    entry->phase = INF_QUEUE_FREE;
    return true;
}

bool inf_queue_ack(InfQueue *queue, InfQueueEntry *entry)
{
    if (entry->phase != INF_QUEUE_TERMINAL || !entry->receipt_pending)
        return false;
    entry->receipt_pending = false;
    return reclaim(queue, entry);
}

bool inf_queue_release(InfQueue *queue, InfQueueEntry *entry)
{
    if (!entry->handle_live || entry->phase == INF_QUEUE_FREE)
        return false;
    entry->handle_live = false;
    return reclaim(queue, entry);
}


bool inf_queue_ack_partial(InfQueue *queue, InfQueueEntry *entry)
{
    if (!entry->partial_pending)
        return false;
    entry->partial_pending = false;
    return reclaim(queue, entry);
}
