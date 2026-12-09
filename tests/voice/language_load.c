/* One existing v4 generation session for a bounded AEC coexistence probe. */
#include <proto/exec.h>
#include <proto/inference.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#define CHECK(test) do { if (!(test)) { printf("language failure line %d\n", __LINE__); return 20; } } while (0)

static int64_t now_us(void)
{
    struct timespec now;
    return clock_gettime(CLOCK_MONOTONIC, &now) == 0
        ? (int64_t)now.tv_sec * 1000000 + now.tv_nsec / 1000 : -1;
}

int main(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    CHECK(InferenceBase);
    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    struct InfContext *context = NULL;
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
          (CONST_STRPTR)"SYS:e4-model.gguf", &model) == INF_OK);
    CHECK(InfCreateSession(model, &session, NULL) == INF_OK);
    CHECK(InfReleaseModel(model) == INF_OK && InfCreateContext(&context) == INF_OK);

    static const char prompt[] = "The capital of France is";
    static const ULONG expected[] = {
        7042, 30, 7042, 314, 260, 3995, 2240, 281, 4649, 284, 260, 1796, 29, 30489, 2240, 281
    };
    struct InfGeneration options = {
        sizeof(options), prompt, sizeof(prompt) - 1, sizeof(expected) / sizeof(expected[0])
    };
    struct InfRequestID id;
    int64_t start = now_us();
    CHECK(start >= 0 && InfSubmitGenerationA(context, session, &options, &id) == INF_OK);
    printf("generation_start_us=%" PRId64 "\n", start);
    fflush(stdout);
    for (unsigned index = 0; index < options.max_tokens; ++index) {
        struct InfPartial part;
        char bytes[256];
        LONG rc;
        while ((rc = InfGetPartial(context, &id, &part, bytes, sizeof(bytes))) == INF_EMPTY) {
            struct InfAsyncStatus state;
            CHECK(InfPollRequest(context, &id, &state) == INF_OK &&
                  state.phase != INF_ASYNC_TERMINAL);
            Wait(InfCompletionSignal(context));
        }
        CHECK(rc == INF_OK && part.sequence == index + 1 && part.element_id == expected[index]);
        CHECK(InfAckPartial(context, &id, part.sequence) == INF_OK);
    }
    struct InfAsyncStatus status;
    LONG rc;
    while ((rc = InfGetCompletion(context, &status)) == INF_EMPTY)
        Wait(InfCompletionSignal(context));
    int64_t end = now_us();
    CHECK(end >= start && rc == INF_OK && status.status == INF_OK &&
          status.id.slot == id.slot && status.id.generation == id.generation);
    CHECK(InfAckCompletion(context, &id) == INF_OK && InfReleaseRequest(context, &id) == INF_OK);
    CHECK(InfCloseContext(context) == INF_OK && InfReleaseSession(session) == INF_OK);
    CloseLibrary(InferenceBase);
    printf("generation_end_us=%" PRId64 " verified_tokens=%lu\n",
           end, (unsigned long)options.max_tokens);
    return 0;
}
