#include "../../src/async/requests.h"

#include <assert.h>

static int first, second;

static void ordering(void)
{
    InfQueue queue = {0};
    InfQueueEntry *a = inf_queue_admit(&queue, &first, 1, 2, 8);
    InfQueueEntry *b = inf_queue_admit(&queue, &first, 1, 2, 8);
    InfQueueEntry *c = inf_queue_admit(&queue, &second, 6, 2, 8);
    assert(a && b && c);
    assert(!inf_queue_admit(&queue, &first, 0, 2, 8));
    assert(!inf_queue_admit(&queue, &second, 1, 2, 8));
    assert(inf_queue_take(&queue) == a);
    assert(inf_queue_take(&queue) == c);
    assert(!inf_queue_take(&queue));
    assert(inf_queue_finish(a));
    assert(inf_queue_take(&queue) == b);
    assert(inf_queue_finish(b) && inf_queue_finish(c));
    assert(queue.retained_bytes == 8);
    assert(!inf_queue_ack(&queue, a));
    assert(inf_queue_release(&queue, a));
    assert(!inf_queue_release(&queue, b));
    assert(inf_queue_ack(&queue, b));
    assert(!inf_queue_ack(&queue, c));
    assert(inf_queue_release(&queue, c));
    assert(!queue.retained_bytes);
}

static void cancellation(void)
{
    InfQueue queue = {0};
    InfQueueEntry *entry = inf_queue_admit(&queue, &first, 8, 1, 8);
    assert(entry && inf_queue_cancel(&queue, entry));
    const InfQueueKey stale = entry->key;
    assert(entry->canceled && !inf_queue_take(&queue));
    assert(!inf_queue_cancel(&queue, entry) && !inf_queue_finish(entry));
    assert(!inf_queue_ack(&queue, entry));
    assert(inf_queue_release(&queue, entry));

    entry = inf_queue_admit(&queue, &first, 8, 1, 8);
    assert(entry && !inf_queue_find(&queue, stale));
    assert(inf_queue_find(&queue, entry->key) == entry);
    assert(inf_queue_take(&queue) == entry);
    assert(!inf_queue_cancel(&queue, entry));
    assert(!inf_queue_begin_effects(entry));
    assert(entry->phase == INF_QUEUE_RUNNING && !entry->canceled);
    assert(inf_queue_finish(entry) && entry->canceled);
    assert(!inf_queue_finish(entry));
    assert(!inf_queue_release(&queue, entry));
    assert(inf_queue_ack(&queue, entry));

    entry = inf_queue_admit(&queue, &first, 8, 1, 8);
    assert(entry && inf_queue_take(&queue) == entry);
    assert(inf_queue_begin_effects(entry));
    assert(!inf_queue_cancel(&queue, entry));
    assert(inf_queue_finish(entry) && !entry->canceled);
    assert(entry->effects_started && entry->cancel_requested);
    assert(!inf_queue_release(&queue, entry));
    assert(inf_queue_ack(&queue, entry));

    entry = inf_queue_admit(&queue, &first, 8, 1, 8);
    assert(entry && inf_queue_take(&queue) == entry);
    assert(inf_queue_finish(entry));
    assert(!inf_queue_cancel(&queue, entry));
    assert(!entry->cancel_requested && !entry->canceled);
}

static void saturation_and_rollback(void)
{
    InfQueue queue = {0};
    for (unsigned i = 0; i < INF_QUEUE_SLOTS; ++i)
        assert(inf_queue_admit(&queue, &first, 1, INF_QUEUE_SLOTS, SIZE_MAX));
    assert(!inf_queue_admit(&queue, &second, 1, INF_QUEUE_SLOTS, SIZE_MAX));
    const InfQueueKey rejected = queue.entries[INF_QUEUE_SLOTS - 1].key;
    inf_queue_rollback(&queue, &queue.entries[rejected.slot]);
    assert(!inf_queue_find(&queue, rejected));
    assert(queue.ready_count == INF_QUEUE_SLOTS - 1);
    assert(queue.retained_bytes == INF_QUEUE_SLOTS - 1);
    assert(inf_queue_admit(&queue, &second, 1, 1, INF_QUEUE_SLOTS));
}

static void partial_receipt(void)
{
    InfQueue queue = {0};
    InfQueueEntry *entry = inf_queue_admit(&queue, &first, 8, 1, 8);
    assert(entry && inf_queue_take(&queue) == entry);
    entry->partial_pending = true;
    assert(!inf_queue_cancel(&queue, entry));
    assert(inf_queue_finish(entry) && entry->canceled);
    assert(!inf_queue_release(&queue, entry));
    assert(!inf_queue_ack(&queue, entry));
    assert(queue.retained_bytes == 8);
    assert(inf_queue_ack_partial(&queue, entry));
    assert(queue.retained_bytes == 0);
}

int main(void)
{
    ordering();
    cancellation();
    saturation_and_rollback();
    partial_receipt();
}
