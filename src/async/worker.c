#include <devices/timer.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include "worker.h"

static void stop_locked(InfWorker *worker)
{
    worker->stopping = true;
    for (unsigned i = 0; i < INF_QUEUE_SLOTS; ++i) {
        InfQueueEntry *entry = &worker->queue.entries[i];
        if (inf_queue_cancel(&worker->queue, entry))
            worker->terminal(worker, entry);
    }
}

/* Existing sessions remain in RUNNING across slices, so later requests
 * cannot overtake them. The retained partial slot can pause only its owner. */
static InfQueueEntry *resume_slice(InfWorker *worker, bool cancel_only)
{
    if (!worker->slice_ready)
        return NULL;
    for (unsigned i = 0; i < INF_QUEUE_SLOTS; ++i) {
        const unsigned slot = (worker->cursor + i) % INF_QUEUE_SLOTS;
        InfQueueEntry *entry = &worker->queue.entries[slot];
        if (entry->phase == INF_QUEUE_RUNNING && entry->paused &&
            (entry->cancel_requested || (!cancel_only && worker->slice_ready(worker, entry)))) {
            worker->cursor = (slot + 1) % INF_QUEUE_SLOTS;
            entry->paused = false;
            return entry;
        }
    }
    return NULL;
}

static InfQueueEntry *take_slice(InfWorker *worker)
{
    InfQueueEntry *entry = resume_slice(worker, true);
    if (entry)
        return entry;

    if (worker->prefer_resume) {
        entry = resume_slice(worker, false);
        if (entry) {
            worker->prefer_resume = false;
            return entry;
        }
    }
    entry = inf_queue_take(&worker->queue);
    if (entry) {
        worker->prefer_resume = true;
        return entry;
    }
    return resume_slice(worker, false);
}

/* Wake immediately on a change to the runnable state. The timer only
 * bounds the time to notice a dead owner when no one can signal us. */
static void idle_wait(struct timerequest *timer, ULONG timer_signal)
{
    timer->tr_node.io_Command = TR_ADDREQUEST;
    timer->tr_time.tv_secs = 0;
    timer->tr_time.tv_micro = 200000;
    SetSignal(0, timer_signal);
    SendIO(&timer->tr_node);
    Wait(timer_signal | SIGBREAKF_CTRL_F);
    if (!CheckIO(&timer->tr_node))
        AbortIO(&timer->tr_node);
    WaitIO(&timer->tr_node);
}

static LONG worker_entry(void)
{
    InfWorker *worker = FindTask(NULL)->tc_UserData;
    struct MsgPort *port = worker->orphaned ? CreateMsgPort() : NULL;
    struct timerequest *timer = port ?
        (struct timerequest *)CreateIORequest(port, sizeof(*timer)) : NULL;
    const bool timed = timer && OpenDevice(TIMERNAME, UNIT_MICROHZ, &timer->tr_node, 0) == 0;
    for (;;) {
        ObtainSemaphore(&worker->gate);
        const bool abandoned = worker->orphaned &&
            FindTaskByPID(worker->owner_id) != worker->owner;
        if (abandoned && !worker->stopping)
            stop_locked(worker);
        InfQueueEntry *entry = take_slice(worker);
#ifdef INFERENCE_TRACE_REQUESTS
        if (entry) {
            entry->dispatched = inf_trace_wall();
            entry->ready_at_dispatch = worker->queue.ready_count;
        }
#endif
        const bool exiting = abandoned || worker->exit_requested;
        ReleaseSemaphore(&worker->gate);
        if (!entry) {
            if (exiting) {
                if (timed)
                    CloseDevice(&timer->tr_node);
                if (timer)
                    DeleteIORequest(&timer->tr_node);
                if (port)
                    DeleteMsgPort(port);
                if (abandoned)
                    worker->orphaned(worker);
                else if (worker->stopped)
                    worker->stopped(worker);
                return 0;
            }
            if (timed)
                idle_wait(timer, 1UL << port->mp_SigBit);
            else if (worker->orphaned)
                Delay(2);
            else
                Wait(SIGBREAKF_CTRL_F);
            continue;
        }

        bool done = true;
        if (worker->slice)
            done = worker->slice(worker, entry);
        else
            worker->execute(worker, entry);

        ObtainSemaphore(&worker->gate);
        if (!done)
            entry->paused = true;
        else if (inf_queue_finish(entry))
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
    worker->owner_id = GetETaskID(worker->owner);
    if (!worker->owner_id)
        return false;
    worker->process = CreateNewProcTags(
        NP_Entry, (IPTR)worker_entry, NP_UserData, (IPTR)worker,
        NP_ExitCode, (IPTR)worker->dos_exit, NP_ExitData, worker->exit_data,
        NP_NotifyOnDeath, (IPTR)TRUE, NP_Name, (IPTR)"inference-worker",
        NP_StackSize, worker->stack_bytes ? (IPTR)worker->stack_bytes : (IPTR)65536, NP_CopyVars, (IPTR)FALSE,
        NP_CloseInput, (IPTR)FALSE, NP_CloseOutput, (IPTR)FALSE, TAG_DONE);
    if (!worker->process)
        return false;
    worker->child_id = GetETaskID(&worker->process->pr_Task);
    return true;
}

/* Called with gate held so the process cannot finish before Signal. */
void inf_worker_wake(InfWorker *worker)
{
    if (!worker->exit_requested)
        Signal(&worker->process->pr_Task, SIGBREAKF_CTRL_F);
}

void inf_worker_quiesce(InfWorker *worker)
{
    if (!worker->stopping)
        stop_locked(worker);
}

void inf_worker_stop(InfWorker *worker)
{
    ObtainSemaphore(&worker->gate);
    if (!worker->exit_requested) {
        inf_worker_quiesce(worker);
        inf_worker_wake(worker);
        worker->exit_requested = true;
    }
    ReleaseSemaphore(&worker->gate);
}

bool inf_worker_join(InfWorker *worker)
{
    if (worker->owner != FindTask(NULL) || !worker->process || !worker->exit_requested)
        return false;
    if (ChildWait(worker->child_id) <= CHILD_ACTIVE)
        return false;
    ChildFree(worker->child_id);
    worker->process = NULL;
    return true;
}
