#include <stdio.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
#include <proto/exec.h>

static LONG empty_worker(void) { Wait(SIGBREAKF_CTRL_C); return 0; }

int main(void)
{
    IPTR start = AvailMem(0);
    for (unsigned i = 0; i < 3; ++i) {
        SetSignal(0, SIGF_CHILD);
        struct Process *child = CreateNewProcTags(NP_Entry, (IPTR)empty_worker,
                               NP_NotifyOnDeath, (IPTR)TRUE,
                               NP_Name, (IPTR)"inference-test-worker",
                               NP_StackSize, (IPTR)65536,
                               NP_CloseInput, (IPTR)FALSE, NP_CloseOutput, (IPTR)FALSE,
                               TAG_DONE);
        if (!child)
            return 20;
        ULONG id = GetETaskID(&child->pr_Task);
        Signal(&child->pr_Task, SIGBREAKF_CTRL_C);
        ChildWait(id);
        ChildFree(id);
    }
    printf("DOS task-only before=%lu after=%lu\n", (unsigned long)start,
           (unsigned long)AvailMem(0));
    return 0;
}
