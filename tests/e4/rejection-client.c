#include <stdio.h>
#include <proto/exec.h>
#include <proto/inference.h>

#define CHECK(expr) do { if (!(expr)) { printf("FAIL line %d\n", __LINE__); return 20; } } while (0)

int main(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    CHECK(InferenceBase);
    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    struct InfContext *context = NULL;
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                          (CONST_STRPTR)"SYS:e4-q4-2.gguf", &model) == INF_MALFORMED && !model);
    puts("E4 REMOVED Q4_2 REJECTED");
    fflush(stdout);
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                          (CONST_STRPTR)"SYS:e4-model.gguf", &model) == INF_OK);
    CHECK(InfCreateSession(model, &session, NULL) == INF_OK && InfCreateContext(&context) == INF_OK);
    const char prompt[] = "The capital of France is";
    const struct InfGeneration opts = {sizeof(opts), prompt, sizeof(prompt) - 1, 1};
    struct InfRequestID id = {1, 1};
    struct InfAsyncStatus status;
    CHECK(InfSubmitGenerationA(context, session, &opts, &id) == INF_NO_MEMORY);
    CHECK(!id.generation && !id.slot && InfGetCompletion(context, &status) == INF_EMPTY);
    CHECK(InfReleaseSession(session) == INF_OK);
    CHECK(InfCreateSession(model, &session, NULL) == INF_OK);
    CHECK(InfReleaseModel(model) == INF_OK);
    CHECK(InfSubmitGenerationA(context, session, &opts, &id) == INF_OK);
    while (InfGetCompletion(context, &status) == INF_EMPTY)
        Wait(InfCompletionSignal(context));
    CHECK(status.status == INF_OK && status.id.generation == id.generation &&
          status.id.slot == id.slot);
    struct InfPartial partial;
    char bytes[256];
    CHECK(InfGetPartial(context, &id, &partial, bytes, sizeof(bytes)) == INF_OK &&
          partial.sequence == 1 && partial.element_id == 7042);
    CHECK(InfAckPartial(context, &id, 1) == INF_OK && InfAckCompletion(context, &id) == INF_OK &&
          InfReleaseRequest(context, &id) == INF_OK);
    CHECK(InfCloseContext(context) == INF_OK && InfReleaseSession(session) == INF_OK);
    CloseLibrary(InferenceBase);
    puts("E4 GENERATION ALLOCATION ROLLBACK AND RETRY PASS");
    return 0;
}
