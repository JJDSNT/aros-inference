/* Independent Exec ownership probe. No inference.library vectors. */
#include <stdio.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <exec/ports.h>
#include <proto/dos.h>
#include <proto/exec.h>

struct Work {
    struct Message message;
    LONG result;
};

struct Probe {
    struct Task *parent;
    struct MsgPort *commands;
    struct MsgPort *events;
    struct Message running;
    struct MsgPort *ack;
    ULONG ready;
};

static LONG worker_entry(void)
{
    struct Probe *p = FindTask(NULL)->tc_UserData;
    p->commands = CreateMsgPort();
    p->ack = CreateMsgPort();
    Signal(p->parent, p->ready);
    if (!p->commands || !p->ack) {
        if (p->commands) DeleteMsgPort(p->commands);
        if (p->ack) DeleteMsgPort(p->ack);
        return 20;
    }

    /* The parent queues two envelopes before opening this gate. */
    Wait(SIGBREAKF_CTRL_D);
    struct Work *first = (struct Work *)GetMsg(p->commands);
    struct Work *second = (struct Work *)GetMsg(p->commands);
    if (!first || !second || GetMsg(p->commands))
        return 20;
    second->result = 7;
    ReplyMsg(&second->message);

    p->running.mn_ReplyPort = p->ack;
    p->running.mn_Length = sizeof(p->running);
    PutMsg(p->events, &p->running);
    /* Cancellation wakes the worker, which still owns first until its reply. */
    Wait(SIGBREAKF_CTRL_C);
    WaitPort(p->ack);
    if (GetMsg(p->ack) != &p->running)
        return 20;
    first->result = 8;
    ReplyMsg(&first->message);
    DeleteMsgPort(p->ack);
    DeleteMsgPort(p->commands);
    return 0;
}

int main(void)
{
    struct Probe p = {.parent = FindTask(NULL)};
    BYTE ready = AllocSignal(-1);
    struct MsgPort *replies = CreateMsgPort();
    p.events = CreateMsgPort();
    struct Process *worker = NULL;
    int ok = 0;
    if (ready >= 0 && replies && p.events) {
        p.ready = 1UL << ready;
        worker = CreateNewProcTags(
            NP_Entry, (IPTR)worker_entry, NP_UserData, (IPTR)&p,
            NP_Name, (IPTR)"inference-e3-probe", NP_NotifyOnDeath, (IPTR)TRUE,
            NP_CopyVars, (IPTR)FALSE, NP_CloseInput, (IPTR)FALSE,
            NP_CloseOutput, (IPTR)FALSE, TAG_DONE);
    }
    if (worker) {
        ULONG id = GetETaskID(&worker->pr_Task);
        Wait(p.ready);
        if (p.commands && p.ack) {
            struct Work jobs[2] = {0};
            for (unsigned i = 0; i < 2; ++i) {
                jobs[i].message.mn_Length = sizeof(jobs[i]);
                jobs[i].message.mn_ReplyPort = replies;
                PutMsg(p.commands, &jobs[i].message);
            }
            Signal(&worker->pr_Task, SIGBREAKF_CTRL_D);
            WaitPort(p.events);
            struct Message *event = GetMsg(p.events);
            WaitPort(replies);
            struct Message *reply = GetMsg(replies);
            ok = event == &p.running && reply == &jobs[1].message &&
                 jobs[1].result == 7 && jobs[0].result == 0 && GetMsg(replies) == NULL;
            if (event)
                ReplyMsg(event);
            Signal(&worker->pr_Task, SIGBREAKF_CTRL_C);
            WaitPort(replies);
            ok &= GetMsg(replies) == &jobs[0].message && jobs[0].result == 8;
            ChildWait(id);
            ChildFree(id);
            ok &= GetMsg(replies) == NULL && GetMsg(p.events) == NULL;
        } else {
            ChildWait(id);
            ChildFree(id);
        }
    }
    if (p.events) DeleteMsgPort(p.events);
    if (replies) DeleteMsgPort(replies);
    if (ready >= 0) FreeSignal(ready);
    puts(ok ? "E3 EXEC PORTS PASS" : "E3 EXEC PORTS FAIL");
    return ok ? 0 : 20;
}
