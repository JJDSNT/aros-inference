/* KV prefix reuse through the library vectors.
 *
 * A request that extends an earlier prompt on the same Session must yield
 * the same tokens as the same request on a fresh Session. The same holds
 * after a request is cancelled during prefill. Wall times show the reuse.
 *
 * Usage: e4reuse MODEL
 */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>

#define CHECK(expr) do { if (!(expr)) { printf("FAIL line %d\n", __LINE__); return 20; } } while (0)

enum { max_tokens = 16 };

struct Result {
    ULONG tokens[max_tokens];
    unsigned count;
    char text[1024];
    double seconds;
};

static double seconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

static int generate(struct Library *InferenceBase, struct InfContext *context,
                    struct InfSession *session, const char *prompt, struct Result *result)
{
    struct InfGeneration options = {sizeof(options), prompt, strlen(prompt), max_tokens};
    struct InfRequestID id;
    struct InfAsyncStatus status;
    struct InfPartial part;
    char bytes[256];
    memset(result, 0, sizeof(*result));
    const double start = seconds();
    if (InfSubmitGenerationA(context, session, &options, &id) != INF_OK)
        return 0;
    for (;;) {
        LONG code = InfGetPartial(context, &id, &part, bytes, sizeof(bytes));
        if (code == INF_OK) {
            if (result->count == max_tokens ||
                strlen(result->text) + part.bytes >= sizeof(result->text))
                return 0;
            result->tokens[result->count++] = part.element_id;
            strncat(result->text, bytes, part.bytes);
            if (InfAckPartial(context, &id, part.sequence) != INF_OK)
                return 0;
            continue;
        }
        if (code != INF_EMPTY || InfPollRequest(context, &id, &status) != INF_OK)
            return 0;
        if (status.phase == INF_ASYNC_TERMINAL &&
            InfGetPartial(context, &id, &part, bytes, sizeof(bytes)) == INF_EMPTY)
            break;
        Wait(InfCompletionSignal(context));
    }
    while (InfGetCompletion(context, &status) == INF_EMPTY)
        Wait(InfCompletionSignal(context));
    result->seconds = seconds() - start;
    return status.status == INF_OK && InfAckCompletion(context, &id) == INF_OK &&
           InfReleaseRequest(context, &id) == INF_OK;
}

static int same(const struct Result *a, const struct Result *b)
{
    return a->count == b->count && !memcmp(a->tokens, b->tokens, a->count * sizeof(a->tokens[0]));
}

static void show(const char *label, const struct Result *result)
{
    printf("%s seconds=%.3f tokens=", label, result->seconds);
    for (unsigned i = 0; i < result->count; ++i)
        printf("%s%lu", i ? "," : "", (unsigned long)result->tokens[i]);
    printf("\n");
    fflush(stdout);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    CHECK(InferenceBase);
    struct InfModel *model = NULL;
    struct InfSession *reused = NULL, *fresh = NULL;
    struct InfContext *context = NULL;
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[1], &model) == INF_OK);
    CHECK(InfCreateSession(model, &reused, NULL) == INF_OK);
    CHECK(InfCreateContext(&context) == INF_OK);

    static const char first[] =
        "The following notes describe a small town by the sea. The harbour is busy in the morning, "
        "when the fishing boats return and the market opens near the old stone church. In the "
        "afternoon the streets are quiet, and visitors walk along the cliffs to watch the waves. "
        "The town is known for";
    struct Result one, reuse, clean, again;
    CHECK(generate(InferenceBase, context, reused, first, &one));
    show("first", &one);

    static char second[2048];
    snprintf(second, sizeof(second), "%s%s. Most visitors also remember", first, one.text);
    CHECK(generate(InferenceBase, context, reused, second, &reuse));
    show("extended_reused", &reuse);

    CHECK(InfCreateSession(model, &fresh, NULL) == INF_OK);
    CHECK(generate(InferenceBase, context, fresh, second, &clean));
    show("extended_fresh", &clean);
    CHECK(same(&reuse, &clean));
    puts("E4 REUSE EQUALS FRESH");

    /* Cancel a different prompt during prefill, then repeat the extension. */
    static const char other[] =
        "A long list of unrelated words follows to keep the prefill busy: apple, river, window, "
        "lantern, mountain, pencil, harbour, violin, desert, compass, meadow, thunder, carpet, "
        "glacier, ribbon, falcon, orchard, tunnel, marble, saddle, beacon, cobweb, kettle, island.";
    struct InfGeneration options = {sizeof(options), other, sizeof(other) - 1, max_tokens};
    struct InfRequestID id;
    struct InfAsyncStatus status;
    CHECK(InfSubmitGenerationA(context, reused, &options, &id) == INF_OK);
    do {
        Delay(1);
        CHECK(InfPollRequest(context, &id, &status) == INF_OK);
    } while (status.phase == INF_ASYNC_QUEUED);
    CHECK(InfCancel(context, &id) == INF_OK);
    while (InfGetCompletion(context, &status) == INF_EMPTY)
        Wait(InfCompletionSignal(context));
    printf("cancelled_status=%ld\n", (long)status.status);
    CHECK(status.status == INF_CANCELED);
    CHECK(InfAckCompletion(context, &id) == INF_OK && InfReleaseRequest(context, &id) == INF_OK);
    CHECK(generate(InferenceBase, context, reused, second, &again));
    show("after_cancel", &again);
    CHECK(same(&again, &clean));
    puts("E4 REUSE AFTER CANCEL EQUALS FRESH");

    CHECK(InfCloseContext(context) == INF_OK);
    CHECK(InfReleaseSession(reused) == INF_OK && InfReleaseSession(fresh) == INF_OK);
    CHECK(InfReleaseModel(model) == INF_OK);
    CloseLibrary(InferenceBase);
    puts("E4 REUSE PASS");
    return 0;
}
