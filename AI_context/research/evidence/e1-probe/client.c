#include <stdio.h>
#include <stdlib.h>
#include <exec/execbase.h>
#include <exec/libraries.h>
#include <proto/exec.h>
#include <proto/e1probe.h>

struct Library *E1ProbeBase;

static int listed(void)
{
    int found;
    Forbid();
    found = FindName(&SysBase->LibList, "e1probe.library") != NULL;
    Permit();
    return found;
}

static void require(int ok, const char *step)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", step);
    fflush(stdout);
    if (!ok)
        exit(20);
}

int main(int argc, char **argv)
{
    const char *param = argc == 3 ? argv[1] : NULL;
    const char *weights = argc == 3 ? argv[2] : NULL;
    require(!listed(), "initially unloaded");
    E1ProbeBase = OpenLibrary("e1probe.library", 1);
    require(E1ProbeBase != NULL, "OpenLibrary");
    struct Library *second = OpenLibrary("e1probe.library", 1);
    require(second == E1ProbeBase && second->lib_OpenCnt == 2, "second OpenLibrary");
    RemLibrary(E1ProbeBase);
    require((E1ProbeBase->lib_Flags & LIBF_DELEXP) && listed(), "deferred expunge");
    CloseLibrary(second);
    require(listed() && E1ProbeBase->lib_OpenCnt == 1, "first CloseLibrary");
    LONG rc = ProbeRun(param, weights);
    printf("ProbeRun result %ld\n", (long)rc);
    require(rc == 0, "vector callable with deferred expunge");
    CloseLibrary(E1ProbeBase);
    require(!listed(), "final CloseLibrary expunged");
    E1ProbeBase = OpenLibrary("e1probe.library", 1);
    require(E1ProbeBase != NULL && E1ProbeBase->lib_OpenCnt == 1, "reopen");
    RemLibrary(E1ProbeBase);
    CloseLibrary(E1ProbeBase);
    require(!listed(), "reopened library expunged");
    puts("E1PROBE COMPLETE");
    return 0;
}
