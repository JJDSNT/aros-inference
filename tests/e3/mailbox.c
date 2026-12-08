/* Confirm a completion travels through Exec and holds slot storage until reply. */
#include <stdio.h>
#include <proto/exec.h>
#include "../../src/async/mailbox.h"
#include "../../src/async/worker.h"

static InfMailbox mailbox;

static void execute(InfWorker *worker, InfQueueEntry *entry)
{
    (void)worker;
    (void)entry;
}

static void terminal(InfWorker *worker, InfQueueEntry *entry)
{
    (void)worker;
    inf_mailbox_publish(&mailbox, entry);
}

int main(void)
{
    static InfWorker worker = {.execute = execute, .terminal = terminal};
    if (!inf_mailbox_open(&mailbox))
        return 20;
    if (!inf_worker_start(&worker)) {
        inf_mailbox_close(&mailbox);
        return 20;
    }

    ObtainSemaphore(&worker.gate);
    InfQueueEntry *entry = inf_queue_admit(&worker.queue, &worker, 1, 1, 1);
    inf_worker_wake(&worker);
    ReleaseSemaphore(&worker.gate);
    if (!entry)
        return 20;

    WaitPort(mailbox.events);
    struct Message *message = GetMsg(mailbox.events);
    InfTerminalMessage *event = (InfTerminalMessage *)message;
    bool ok = event && event->key.generation == entry->key.generation &&
        event->key.slot == entry->key.slot && !event->canceled &&
        !GetMsg(mailbox.events);
    ObtainSemaphore(&worker.gate);
    ok &= !inf_queue_release(&worker.queue, entry) && worker.queue.retained_bytes == 1;
    ReleaseSemaphore(&worker.gate);

    if (message)
        ReplyMsg(message);
    ObtainSemaphore(&worker.gate);
    InfQueueEntry *receipt = inf_mailbox_receipt(&mailbox, &worker.queue);
    ok &= receipt == entry && inf_queue_ack(&worker.queue, receipt);
    ok &= worker.queue.retained_bytes == 0 && !inf_mailbox_receipt(&mailbox, &worker.queue);
    ReleaseSemaphore(&worker.gate);
    inf_worker_stop(&worker);
    ok &= inf_worker_join(&worker);
    inf_mailbox_close(&mailbox);
    puts(ok ? "E3 MAILBOX REPLY PASS" : "E3 MAILBOX REPLY FAIL");
    return ok ? 0 : 20;
}
