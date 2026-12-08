/* Isolate nested DOS command startup from inference model/session handling. */
#include <stddef.h>
#include <stdio.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
#include <proto/exec.h>

int main(int argc, char **argv)
{
    struct Process *process = (struct Process *)FindTask(NULL);
    printf("DOS_NESTED task=%p msglist_offset=%lu\n", (void *)process,
           (unsigned long)(offsetof(struct Process, pr_MsgPort) +
                           offsetof(struct MsgPort, mp_MsgList)));
    fflush(stdout);
    if (argc == 2 && argv[1][0] == 'c') {
        puts("DOS_NESTED child entered main");
        return 0;
    }
    if (argc != 2)
        return 20;
    const char *command = argv[1][0] == 'n'
        ? "C:inferencetest SYS:e1-weights.bin >SYS:nested-child.log"
        : "C:dos_nested child >SYS:nested-child.log";
    const LONG status = SystemTagList((CONST_STRPTR)command, NULL);
    printf("DOS_NESTED child status=%ld\n", (long)status);
    return status == 0 ? 0 : 20;
}
