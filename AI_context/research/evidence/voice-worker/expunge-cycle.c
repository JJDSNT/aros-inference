#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <stdio.h>
struct Library *InferenceBase;
int main(int argc, char **argv)
{
    int load = argc > 1;
    ULONG prev = AvailMem(MEMF_ANY);
    for (int i = 1; i <= 4; ++i) {
        InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", 0);
        if (!InferenceBase) { puts("open failed"); return 20; }
        LONG st = INF_OK;
        if (load) {
            struct InfModel *m = NULL; struct InfSession *s = NULL;
            st = InfLoadModelFile(INF_BACKEND_LLAMA_CPU, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[1], &m);
            if (st == INF_OK) st = InfCreateSession(m, &s, NULL);
            if (s) InfReleaseSession(s);
            if (m) InfReleaseModel(m);
        }
        RemLibrary(InferenceBase); CloseLibrary(InferenceBase);
        ULONG now = AvailMem(MEMF_ANY);
        printf("cycle load=%d run=%d status=%ld delta=%ld\n", load, i, (long)st, (long)now - (long)prev);
        fflush(stdout);
        prev = now;
        Delay(25);
        puts("survived_delay");
        fflush(stdout);
    }
    puts("cycle_done");
    return 0;
}
