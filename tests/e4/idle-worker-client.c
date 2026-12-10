#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { printf("idle worker failure line %d\n", __LINE__); return 20; } } while (0)

int main(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    CHECK(InferenceBase);
    struct InfContext *context = NULL;
    CHECK(InfCreateContext(&context) == INF_OK);
    Delay(200);
    CHECK(InfCloseContext(context) == INF_OK);

    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                           (CONST_STRPTR)"SYS:e4-model.gguf", &model) == INF_OK);
    CHECK(InfCreateSession(model, &session, NULL) == INF_OK);
    CHECK(InfReleaseModel(model) == INF_OK && InfCreateContext(&context) == INF_OK);
    const char prompt[] = "The capital of France is";
    struct InfGeneration options = {sizeof(options), prompt, sizeof(prompt) - 1, 16};
    struct InfRequestID id;
    CHECK(InfSubmitGenerationA(context, session, &options, &id) == INF_OK);
    struct InfPartial partial;
    char bytes[256];
    LONG status;
    while ((status = InfGetPartial(context, &id, &partial, bytes, sizeof(bytes))) == INF_EMPTY)
        Wait(InfCompletionSignal(context));
    CHECK(status == INF_OK && partial.sequence == 1);
    Delay(3); /* Let the worker reach its wait with a partial still pending. */
    CHECK(InfCancel(context, &id) == INF_OK);
    struct InfAsyncStatus complete;
    while ((status = InfGetCompletion(context, &complete)) == INF_EMPTY)
        Wait(InfCompletionSignal(context));
    CHECK(status == INF_OK && complete.status == INF_CANCELED);
    CHECK(InfAckPartial(context, &id, partial.sequence) == INF_OK);
    CHECK(InfAckCompletion(context, &id) == INF_OK && InfReleaseRequest(context, &id) == INF_OK);
    CHECK(InfCloseContext(context) == INF_OK && InfReleaseSession(session) == INF_OK);
    CloseLibrary(InferenceBase);
    puts("IDLE WORKER CLOSE AND PAUSED CANCEL PASS");
    return 0;
}
