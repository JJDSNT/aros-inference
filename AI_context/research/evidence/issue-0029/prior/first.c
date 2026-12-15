/* Opens inference.library, does one thing, closes without expunge.
 * Usage: first query|load|open MODEL */
#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/inference.h>
struct Library *InferenceBase;
int main(int argc, char **argv)
{
    InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", 7);
    if (!InferenceBase || argc != 3) return 20;
    LONG status = 0;
    if (!strcmp(argv[1], "query")) {
        struct InfModelReport r; r.size = sizeof(r);
        status = InfQueryModelFileA(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[2], &r, NULL);
    } else if (!strcmp(argv[1], "load")) {
        struct InfModel *m = NULL;
        status = InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[2], &m);
        if (m) InfReleaseModel(m);
    }
    printf("first %s status=%ld\n", argv[1], (long)status);
    CloseLibrary(InferenceBase);
    return 0;
}
