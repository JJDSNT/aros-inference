#include <stdio.h>
#include <string.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>

#define CHECK(expr) do { if (!(expr)) { printf("FAIL line %d\n", __LINE__); return 20; } } while (0)

static unsigned char weights[23988];
static float pixels[784] = {0.125f};
static float result[10], sentinel[10];

int main(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E3_VERSION);
    CHECK(InferenceBase);
    FILE *file = fopen("SYS:e1-weights.bin", "rb");
    CHECK(file && fread(weights, 1, sizeof(weights), file) == sizeof(weights));
    CHECK(fgetc(file) == EOF && !ferror(file) && fclose(file) == 0);
    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    struct InfContext *context = NULL;
    struct InfTensor input = {.data = pixels, .capacity = sizeof(pixels)};
    CHECK(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_MNIST12_FP32, weights,
                       sizeof(weights), &model, NULL) == INF_OK);
    CHECK(InfGetTensorInfo(model, INF_INPUT, &input.info) == INF_OK);
    CHECK(InfCreateSession(model, &session, NULL) == INF_OK);
    CHECK(InfReleaseModel(model) == INF_OK && InfCreateContext(&context) == INF_OK);
    const struct InfRequest request = {.size = sizeof(request), .input = &input};
    struct InfRequestID id;
    struct InfAsyncStatus status;
    CHECK(InfSubmitA(context, session, INF_ASYNC_EVALUATE, &request, &id) == INF_NO_MEMORY);
    CHECK(InfSubmitA(context, session, INF_ASYNC_EVALUATE, &request, &id) == INF_OK);
    do {
        Delay(1);
        CHECK(InfPollRequest(context, &id, &status) == INF_OK);
    } while (status.phase == INF_ASYNC_QUEUED);
    CHECK(status.phase == INF_ASYNC_RUNNING);
    CHECK(InfCancel(context, &id) == INF_OK);
    CHECK(InfPollRequest(context, &id, &status) == INF_OK &&
          status.phase == INF_ASYNC_RUNNING && status.flags == INF_ASYNC_CANCEL_REQUESTED);
    CHECK(InfGetCompletion(context, &status) == INF_EMPTY);
    puts("E3 NCNN CANCEL REQUESTED WHILE RUNNING");
    fflush(stdout);
    LONG event;
    while ((event = InfGetCompletion(context, &status)) == INF_EMPTY)
        Wait(InfCompletionSignal(context));
    CHECK(event == INF_OK && status.phase == INF_ASYNC_TERMINAL &&
          status.status == INF_CANCELED && status.flags == INF_ASYNC_CANCEL_REQUESTED &&
          status.result_bytes == 0);
    memset(result, 0x5a, sizeof(result));
    memcpy(sentinel, result, sizeof(result));
    CHECK(InfCopyResult(context, &id, result, sizeof(result)) == INF_CANCELED &&
          !memcmp(result, sentinel, sizeof(result)));
    CHECK(InfGetCompletion(context, &status) == INF_EMPTY);
    CHECK(InfAckCompletion(context, &id) == INF_OK && InfReleaseRequest(context, &id) == INF_OK);
    CHECK(InfCloseContext(context) == INF_OK && InfReleaseSession(session) == INF_OK);
    CloseLibrary(InferenceBase);
    puts("E3 NCNN CANCELED AFTER QUIESCENCE PASS");
    return 0;
}
