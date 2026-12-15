/* ISSUE-0029 diagnosis: first opener that stays alive.  Opens
 * inference.library (so library init runs in this process), queries a
 * GGUF, then waits until RAM:stop exists, closes and ends.
 * Usage: holder MODEL */
#include <stdio.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>
struct Library *InferenceBase;
int main(int argc, char **argv)
{
    InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", 7);
    if (!InferenceBase || argc != 2) return 20;
    struct InfModelReport r; r.size = sizeof(r);
    LONG status = InfQueryModelFileA(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[1], &r, NULL);
    printf("holder query status=%ld\n", (long)status);
    fflush(stdout);
    BPTR lock;
    while (!(lock = Lock((CONST_STRPTR)"RAM:stop", SHARED_LOCK)))
        Delay(10);
    UnLock(lock);
    CloseLibrary(InferenceBase);
    printf("holder done\n");
    return 0;
}
