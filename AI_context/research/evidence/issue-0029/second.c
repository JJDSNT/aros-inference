#include <stdio.h>
#include <proto/exec.h>
#include <proto/inference.h>
struct Library *InferenceBase;
int main(int argc, char **argv)
{
    InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", 4);
    if (!InferenceBase || argc != 2) return 20;
    struct InfModel *m = NULL;
    LONG status = InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[1], &m);
    if (m) InfReleaseModel(m);
    printf("second load status=%ld\n", (long)status);
    CloseLibrary(InferenceBase);
    return 0;
}
