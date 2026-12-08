#include <libraries/inference.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { puts("E5 NO LANGUAGE FAIL: " #expr); return 20; } } while (0)

int main(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    struct InfModel *model = NULL;
    struct InfBackendInfo info;
    ULONG index = 0;

    CHECK(InferenceBase);
    CHECK(InfGetBackendInfo(index++, &info) == INF_OK);
    CHECK(!(info.capabilities & INF_CAP_GENERATE));
    CHECK(InfGetBackendInfo(index++, &info) == INF_OK);
    CHECK(!(info.capabilities & INF_CAP_GENERATE));
    CHECK(InfGetBackendInfo(index, &info) == INF_UNSUPPORTED);
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                           (CONST_STRPTR)"SYS:absent.gguf", &model) == INF_UNSUPPORTED && !model);
    CloseLibrary(InferenceBase);
    puts("E5 NO LANGUAGE COMPLETE");
    return 0;
}
