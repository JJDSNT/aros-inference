/* Passarela Express II E7: direct Inference consumer with no Passarela ABI. */
#include <libraries/inference.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <stdio.h>
#include <string.h>

struct Library *InferenceBase;

int main(int argc, char **argv)
{
    if (argc != 3)
        return 20;
    struct Library *passarela = OpenLibrary((CONST_STRPTR)"passarela.library", 0);
    if (passarela) {
        CloseLibrary(passarela);
        puts("Passarela unexpectedly present");
        return 20;
    }
    puts("E7 direct: opening Inference");
    fflush(stdout);
    InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_MODEL_QUERY_VERSION);
    if (!InferenceBase)
        return 20;

    struct InfModelReport physical = {.size = sizeof(physical)};
    struct InfModelReport assigned = {.size = sizeof(assigned)};
    puts("E7 direct: querying physical path");
    fflush(stdout);
    LONG first = InfQueryModelFileA(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                                   (CONST_STRPTR)argv[1], &physical, NULL);
    puts("E7 direct: querying MODELS: path");
    fflush(stdout);
    LONG second = InfQueryModelFileA(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                                    (CONST_STRPTR)argv[2], &assigned, NULL);
    struct InfModel *model = NULL;
    puts("E7 direct: loading MODELS: path");
    fflush(stdout);
    LONG load = InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                                 (CONST_STRPTR)argv[2], &model);
    BOOL equal = first == INF_OK && second == INF_OK && physical.support == INF_SUPPORT_YES &&
                 assigned.support == INF_SUPPORT_YES && physical.tensor_bytes == assigned.tensor_bytes &&
                 !strcmp(physical.architecture, assigned.architecture);
    LONG released = model ? InfReleaseModel(model) : INF_INVALID;
    CloseLibrary(InferenceBase);
    printf("explicit=%ld multiassign=%ld load=%ld released=%ld\n",
           (long)first, (long)second, (long)load, (long)released);
    if (!equal || load != INF_OK || released != INF_OK)
        return 20;
    puts("E7 DIRECT PASS");
    return 0;
}
