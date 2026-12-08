/* Native worker and scheduler integration with a synthetic long operation. */
#include <stdio.h>
#include <proto/exec.h>
#include "../../src/async/worker.h"

static BYTE entered, completed;
static volatile unsigned work;
static bool observed_cancel;

static void execute(InfWorker *worker, InfQueueEntry *entry)
{
    Signal(worker->owner, 1UL << entered);
    do {
        for (unsigned i = 0; i < 1024; ++i)
            work = work * 33 + i;
        ObtainSemaphore(&worker->gate);
        observed_cancel = entry->cancel_requested;
        ReleaseSemaphore(&worker->gate);
    } while (!observed_cancel);
}

static void terminal(InfWorker *worker, InfQueueEntry *entry)
{
    (void)entry;
    Signal(worker->owner, 1UL << completed);
}

int main(void)
{
    static InfWorker worker = {.execute = execute, .terminal = terminal};
    entered = AllocSignal(-1);
    completed = AllocSignal(-1);
    if (entered < 0 || completed < 0 || !inf_worker_start(&worker))
        return 20;

    ObtainSemaphore(&worker.gate);
    InfQueueEntry *entry = inf_queue_admit(&worker.queue, &worker, 1, 2, 8);
    inf_worker_wake(&worker);
    ReleaseSemaphore(&worker.gate);
    if (!entry)
        return 20;
    Wait(1UL << entered);
    ObtainSemaphore(&worker.gate);
    bool ok = entry->phase == INF_QUEUE_RUNNING && !inf_queue_cancel(&worker.queue, entry)
        && entry->cancel_requested && !entry->canceled;
    ReleaseSemaphore(&worker.gate);
    Wait(1UL << completed);
    ObtainSemaphore(&worker.gate);
    ok &= observed_cancel && entry->phase == INF_QUEUE_TERMINAL && entry->canceled;
    ok &= !inf_queue_release(&worker.queue, entry) && inf_queue_ack(&worker.queue, entry);
    ReleaseSemaphore(&worker.gate);
    inf_worker_stop(&worker);
    ok &= inf_worker_join(&worker);
    FreeSignal(completed);
    FreeSignal(entered);
    puts(ok ? "E3 WORKER CANCEL PASS" : "E3 WORKER CANCEL FAIL");
    return ok ? 0 : 20;
}
