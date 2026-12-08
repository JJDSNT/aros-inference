#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <stdio.h>

static void memory(const char *phase)
{
    printf("%s free=%lu largest=%lu\n", phase,
           (unsigned long)AvailMem(MEMF_ANY), (unsigned long)AvailMem(MEMF_LARGEST));
    fflush(stdout);
}

int main(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    struct InfModel *model = NULL;
    struct InfSession *a = NULL, *b = NULL, *again = NULL;
    LONG loaded, first, second, retry;
    if (!InferenceBase) return 20;
    memory("before model");
    loaded = InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                              (CONST_STRPTR)"SYS:e4-model.gguf", &model);
    printf("model=%ld\n", (long)loaded);
    if (loaded != INF_OK) return 20;
    memory("before first");
    first = InfCreateSession(model, &a, NULL);
    printf("first=%ld\n", (long)first);
    if (first != INF_OK) return 20;
    memory("before second");
    second = InfCreateSession(model, &b, NULL);
    printf("second=%ld null=%d\n", (long)second, b == NULL);
    memory("after second");
    if (b && InfReleaseSession(b) != INF_OK) return 20;
    if (InfReleaseSession(a) != INF_OK) return 20;
    memory("after release");
    retry = InfCreateSession(model, &again, NULL);
    printf("retry=%ld\n", (long)retry);
    if (retry != INF_OK || InfReleaseSession(again) != INF_OK ||
        InfReleaseModel(model) != INF_OK) return 20;
    memory("after model release");
    CloseLibrary(InferenceBase);
    puts("LANGUAGE MEMORY COMPLETE");
    return 0;
}
