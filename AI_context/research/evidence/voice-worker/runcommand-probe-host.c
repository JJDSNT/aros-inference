#include <stdio.h>
#include <string.h>
#include <exec/memory.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
static struct Task *target;
static void signaller(void)
{
    Delay(50);
    Signal(target, SIGBREAKF_CTRL_C);
}
static LONG run(const char *args)
{
    BPTR seg = LoadSeg((CONST_STRPTR)"SYS:waiter");
    if (!seg)
        return -1;
    char line[64];
    snprintf(line, sizeof(line), "%s\n", args);
    SetProgramName((CONST_STRPTR)"waiter");
    LONG rc = RunCommand(seg, 262144, (STRPTR)line, strlen(line));
    UnLoadSeg(seg);
    return rc;
}
int main(void)
{
    ULONG before = AvailMem(MEMF_ANY);
    printf("host_start\n");
    fflush(stdout);
    target = FindTask(NULL);
    struct Process *child = CreateNewProcTags(NP_Entry, (IPTR)signaller, NP_Name, (IPTR)"rc-signaller", TAG_DONE);
    LONG rc = run("first");
    printf("first_rc=%ld\n", (long)rc);
    SetSignal(0, SIGBREAKF_CTRL_C);
    rc = run("second");
    printf("second_rc=%ld leak=%ld\n", (long)rc, (long)(before - AvailMem(MEMF_ANY)));
    printf("rc_probe=%s\n", child ? "done" : "nochild");
    return 0;
}
