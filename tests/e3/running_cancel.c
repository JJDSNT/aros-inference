#include <stdio.h>
#include <stdlib.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>

#define CHECK(expr) do { if (!(expr)) { printf("FAIL line %d\n", __LINE__); return 20; } } while (0)

int main(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E3_VERSION);
    CHECK(InferenceBase);
    struct InfContext *context = NULL;
    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    FILE *file = fopen("SYS:e3-busy.lif", "rb");
    const size_t capacity = 2 * 1024 * 1024;
    unsigned char *artifact = malloc(capacity);
    CHECK(file && artifact);
    ULONG size = fread(artifact, 1, capacity, file);
    CHECK(feof(file) && !ferror(file) && fclose(file) == 0);
    CHECK(InfLoadModel(INF_BACKEND_AUTO, INF_FORMAT_LIF_BINARY64, artifact, size,
                       &model, NULL) == INF_OK);
    free(artifact);
    double stimulus = 1, output = 0;
    struct InfTensor input = {.data = &stimulus, .capacity = sizeof(stimulus)};
    CHECK(InfGetTensorInfo(model, INF_INPUT, &input.info) == INF_OK);
    CHECK(InfCreateSession(model, &session, NULL) == INF_OK);
    CHECK(InfReleaseModel(model) == INF_OK);
    CHECK(InfCreateContext(&context) == INF_OK);
    const struct InfRequest request = {.size = sizeof(request), .input = &input, .ticks = 400};
    struct InfRequestID id;
    struct InfAsyncStatus status;
    CHECK(InfSubmitA(context, session, INF_ASYNC_ADVANCE, &request, &id) == INF_NO_MEMORY);
    CHECK(InfSubmitA(context, session, INF_ASYNC_ADVANCE, &request, &id) == INF_OK);
    do {
        Delay(1);
        CHECK(InfPollRequest(context, &id, &status) == INF_OK);
    } while (status.phase != INF_ASYNC_TERMINAL && !(status.flags & INF_ASYNC_EFFECTS_STARTED));
    CHECK(status.phase == INF_ASYNC_RUNNING && (status.flags & INF_ASYNC_EFFECTS_STARTED));
    CHECK(InfCancel(context, &id) == INF_OK);
    CHECK(InfPollRequest(context, &id, &status) == INF_OK &&
          status.phase == INF_ASYNC_RUNNING && (status.flags & INF_ASYNC_CANCEL_REQUESTED));
    puts("E3 CANCEL ACCEPTED BEFORE BACKEND QUIESCENCE");
    LONG event;
    while ((event = InfGetCompletion(context, &status)) == INF_EMPTY)
        Wait(InfCompletionSignal(context));
    CHECK(event == INF_OK && status.phase == INF_ASYNC_TERMINAL && status.status == INF_OK);
    CHECK(status.flags == (INF_ASYNC_CANCEL_REQUESTED | INF_ASYNC_EFFECTS_COMMITTED));
    CHECK(InfCopyResult(context, &id, &output, sizeof(output)) == INF_OK && output > 0);
    CHECK(InfCancel(context, &id) == INF_OK);
    CHECK(InfGetCompletion(context, &status) == INF_EMPTY);
    CHECK(InfAckCompletion(context, &id) == INF_OK && InfReleaseRequest(context, &id) == INF_OK);
    CHECK(InfCloseContext(context) == INF_OK && InfReleaseSession(session) == INF_OK);
    CloseLibrary(InferenceBase);
    puts("E3 RUNNING SNN CANCEL PASS");
    return 0;
}
