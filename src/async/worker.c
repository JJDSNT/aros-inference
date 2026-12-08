#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include "worker.h"

static LONG worker_entry(void)
{
    InfWorker *worker = FindTask(NULL)->tc_UserData;
    for (;;) {
        ObtainSemaphore(&worker->gate);
        InfQueueEntry *entry = inf_queue_take(&worker->queue);
        const bool stopping = worker->stopping;
        ReleaseSemaphore(&worker->gate);
        if (!entry) {
            if (stopping)
                return 0;
            Wait(SIGBREAKF_CTRL_F);
            continue;
        }

        worker->execute(worker, entry);

        ObtainSemaphore(&worker->gate);
        if (inf_queue_finish(entry))
            worker->terminal(worker, entry);
        ReleaseSemaphore(&worker->gate);
    }
}

bool inf_worker_start(InfWorker *worker)
{
    InitSemaphore(&worker->gate);
    worker->owner = FindTask(NULL);
    if (!GetETask(worker->owner))
        return false;
    worker->process = CreateNewProcTags(
        NP_Entry, (IPTR)worker_entry, NP_UserData, (IPTR)worker,
        NP_NotifyOnDeath, (IPTR)TRUE, NP_Name, (IPTR)"inference-worker",
        NP_StackSize, (IPTR)65536, NP_CopyVars, (IPTR)FALSE,
        NP_CloseInput, (IPTR)FALSE, NP_CloseOutput, (IPTR)FALSE, TAG_DONE);
    if (!worker->process)
        return false;
    worker->child_id = GetETaskID(&worker->process->pr_Task);
    return true;
}

/* Called with gate held so the process cannot finish before Signal. */
void inf_worker_wake(InfWorker *worker)
{
    if (!worker->stopping)
        Signal(&worker->process->pr_Task, SIGBREAKF_CTRL_F);
}

void inf_worker_stop(InfWorker *worker)
{
    ObtainSemaphore(&worker->gate);
    if (!worker->stopping) {
        worker->stopping = true;
        for (unsigned i = 0; i < INF_QUEUE_SLOTS; ++i) {
            InfQueueEntry *entry = &worker->queue.entries[i];
            if (inf_queue_cancel(&worker->queue, entry))
                worker->terminal(worker, entry);
        }
        Signal(&worker->process->pr_Task, SIGBREAKF_CTRL_F);
    }
    ReleaseSemaphore(&worker->gate);
}

bool inf_worker_join(InfWorker *worker)
{
    if (worker->owner != FindTask(NULL) || !worker->process || !worker->stopping)
        return false;
    if (ChildWait(worker->child_id) <= CHILD_ACTIVE)
        return false;
    ChildFree(worker->child_id);
    worker->process = NULL;
    return true;
}
