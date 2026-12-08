#include <stdio.h>
#include <string.h>
#include <aros/debug.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>

#define CHECK(expr) do { if (!(expr)) { bug("E4 CANCEL FAIL line %ld\n", (long)__LINE__); return 20; } } while (0)

int main(int argc, char **argv)
{
    const int decode = argc == 2 && !strcmp(argv[1], "--decode");
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    CHECK(InferenceBase);
    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    struct InfContext *context = NULL;
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                           (CONST_STRPTR)"SYS:e4-model.gguf", &model) == INF_OK);
    CHECK(InfCreateSession(model, &session, NULL) == INF_OK);
    CHECK(InfReleaseModel(model) == INF_OK && InfCreateContext(&context) == INF_OK);
    const char prompt[] = "The capital of France is";
    struct InfGeneration options = {sizeof(options), prompt, sizeof(prompt) - 1, 16};
    struct InfRequestID id;
    struct InfAsyncStatus status;
    struct InfPartial part;
    char bytes[256];
    CHECK(InfSubmitGenerationA(context, session, &options, &id) == INF_NO_MEMORY);
    CHECK(InfSubmitGenerationA(context, session, &options, &id) == INF_OK);
    if (decode) {
        LONG code;
        while ((code = InfGetPartial(context, &id, &part, bytes, sizeof(bytes))) == INF_EMPTY)
            Wait(InfCompletionSignal(context));
        CHECK(code == INF_OK && part.sequence == 1);
        CHECK(InfAckPartial(context, &id, part.sequence) == INF_OK);
        Delay(4);
    } else {
        do {
            Delay(1);
            CHECK(InfPollRequest(context, &id, &status) == INF_OK);
        } while (status.phase == INF_ASYNC_QUEUED);
        Delay(2);
    }
    CHECK(InfCancel(context, &id) == INF_OK);
    CHECK(InfPollRequest(context, &id, &status) == INF_OK &&
          status.phase == INF_ASYNC_RUNNING && (status.flags & INF_ASYNC_CANCEL_REQUESTED));
    CHECK(InfGetCompletion(context, &status) == INF_EMPTY);
    bug("E4 %s CANCEL REQUESTED\n", decode ? "DECODE" : "PREFILL");
    LONG code;
    while ((code = InfGetCompletion(context, &status)) == INF_EMPTY)
        Wait(InfCompletionSignal(context));
    CHECK(code == INF_OK && status.status == INF_CANCELED);
    CHECK(!!(status.flags & INF_ASYNC_EFFECTS_COMMITTED) == decode);
    CHECK(InfGetPartial(context, &id, &part, bytes, sizeof(bytes)) == INF_EMPTY);
    CHECK(InfAckCompletion(context, &id) == INF_OK && InfReleaseRequest(context, &id) == INF_OK);
    CHECK(InfCloseContext(context) == INF_OK && InfReleaseSession(session) == INF_OK);
    CloseLibrary(InferenceBase);
    bug("E4 %s CANCEL PASS\n", decode ? "DECODE" : "PREFILL");
    return 0;
}
