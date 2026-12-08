/* The client disappears with an event borrowed and a second request accepted. */
#include <stdio.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include "../../src/async/worker.h"
#include "../../src/async/mailbox.h"

struct Context {
    InfWorker worker; /* first member */
    InfMailbox mailbox;
};

static struct Task *observer;
static ULONG done;
static bool recovered;

static void execute(InfWorker *worker, InfQueueEntry *entry)
{
    (void)worker;
    (void)entry;
}

static void terminal(InfWorker *worker, InfQueueEntry *entry)
{
    struct Context *context = (struct Context *)worker;
    inf_mailbox_publish(&context->mailbox, entry);
}

static void orphaned(InfWorker *worker)
{
    struct Context *context = (struct Context *)worker;
    while (GetMsg(context->mailbox.events))
        ;
    while (GetMsg(context->mailbox.receipts))
        ;
    unsigned terminal_count = 0;
    for (unsigned i = 0; i < INF_QUEUE_SLOTS; ++i) {
        InfQueueEntry *entry = &worker->queue.entries[i];
        if (entry->phase == INF_QUEUE_TERMINAL) {
            ++terminal_count;
            inf_queue_release(&worker->queue, entry);
            inf_queue_ack(&worker->queue, entry);
        }
    }
    recovered = terminal_count == 2 && !worker->queue.retained_bytes;
    inf_mailbox_close(&context->mailbox);
    FreeVec(context);
    Signal(observer, done);
}

static bool submit(struct Context *context)
{
    InfWorker *worker = &context->worker;
    ObtainSemaphore(&worker->gate);
    bool accepted = inf_queue_admit(&worker->queue, context, 1, 2, 2) != NULL;
    ReleaseSemaphore(&worker->gate);
    return accepted;
}

static LONG client(void)
{
    struct Context *context = AllocVec(sizeof(*context), MEMF_PUBLIC | MEMF_CLEAR);
    if (!context)
        return 20;
    inf_mailbox_open_passive(&context->mailbox);
    context->worker.execute = execute;
    context->worker.terminal = terminal;
    context->worker.orphaned = orphaned;
    if (!inf_worker_start(&context->worker)) {
        FreeVec(context);
        return 20;
    }
    if (!submit(context))
        return 20;
    struct Message *message;
    do {
        Delay(1);
        message = GetMsg(context->mailbox.events);
    } while (!message);
    /* Intentionally leave the first message checked out. */
    return submit(context) ? 0 : 20;
}

int main(void)
{
    observer = FindTask(NULL);
    BYTE signal = AllocSignal(-1);
    if (signal < 0)
        return 20;
    done = 1UL << signal;
    struct Process *process = CreateNewProcTags(
        NP_Entry, (IPTR)client, NP_NotifyOnDeath, (IPTR)TRUE,
        NP_Name, (IPTR)"inference-orphan-client", NP_CopyVars, (IPTR)FALSE,
        NP_CloseInput, (IPTR)FALSE, NP_CloseOutput, (IPTR)FALSE, TAG_DONE);
    if (!process) {
        FreeSignal(signal);
        return 20;
    }
    ULONG child = GetETaskID(&process->pr_Task);
    ChildWait(child);
    ChildFree(child);
    Wait(done);
    FreeSignal(signal);
    puts(recovered ? "E3 ORPHAN RECEIPTS PASS" : "E3 ORPHAN RECEIPTS FAIL");
    return recovered ? 0 : 20;
}
