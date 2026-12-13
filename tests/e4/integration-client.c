#include <stdio.h>
#include <string.h>
#include <aros/debug.h>
#include <exec/execbase.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>

#define CHECK(expr) do { if (!(expr)) { printf("E4 FAIL line %d\n", __LINE__); fflush(stdout); return 20; } } while (0)

static const char prompt[] = "The capital of France is";
static const char other_prompt[] = "One plus one equals";
/* Golden tokens come from the Linux reference linked with the AROS libm
 * (tests/e4/host-reference.sh). The AVX2 kernels round differently from
 * the scalar ones and leave a near tie at step 12. */
#ifdef E4_LLAMA_AVX2
static const ULONG expected[] = {
    7042, 30, 7042, 314, 260, 3995, 2240, 281, 4649, 284, 260, 1796, 768, 35488, 2240, 281
};
static const char *const pieces[] = {
    " Paris", ".", " Paris", " is", " the", " largest", " city", " in",
    " France", " and", " the", " second", " most", " populous", " city", " in"
};
#else
static const ULONG expected[] = {
    7042, 30, 7042, 314, 260, 3995, 2240, 281, 4649, 284, 260, 1796, 29, 30489, 2240, 281
};
static const char *const pieces[] = {
    " Paris", ".", " Paris", " is", " the", " largest", " city", " in",
    " France", " and", " the", " second", "-", "largest", " city", " in"
};
#endif

static LONG take_partial(struct Library *InferenceBase, struct InfContext *context,
                         const struct InfRequestID *id, struct InfPartial *part,
                         char *bytes, ULONG capacity)
{
    LONG status;
    while ((status = InfGetPartial(context, id, part, bytes, capacity)) == INF_EMPTY) {
        struct InfAsyncStatus state;
        if (InfPollRequest(context, id, &state) != INF_OK)
            return INF_EXECUTION_FAILED;
        if (state.phase == INF_ASYNC_TERMINAL)
            return InfGetPartial(context, id, part, bytes, capacity);
        Wait(InfCompletionSignal(context));
    }
    return status;
}

static LONG take_terminal(struct Library *InferenceBase, struct InfContext *context,
                          struct InfAsyncStatus *status)
{
    LONG code;
    while ((code = InfGetCompletion(context, status)) == INF_EMPTY)
        Wait(InfCompletionSignal(context));
    return code;
}

static int same(struct InfRequestID a, struct InfRequestID b)
{
    return a.slot == b.slot && a.generation == b.generation;
}

int main(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    CHECK(InferenceBase);
    struct InfModel *model = NULL;
    struct InfSession *a = NULL, *b = NULL, *excess = NULL;
    struct InfContext *context = NULL;
    struct InfBackendInfo backend;
    CHECK(InfGetBackendInfo(2, &backend) == INF_OK && (backend.capabilities & INF_CAP_GENERATE));
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                           (CONST_STRPTR)"SYS:e4-bad.gguf", &model) == INF_MALFORMED && !model);
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                           (CONST_STRPTR)"SYS:e4-model.gguf", &model) == INF_OK);
    puts("E4 INTEGRATION MODEL LOADED");
    fflush(stdout);
    CHECK(InfCreateSession(model, &a, NULL) == INF_OK);
    bug("E4 SESSION A READY\n");
    CHECK(InfCreateSession(model, &b, NULL) == INF_OK);
    bug("E4 SESSION B READY\n");
    CHECK(InfCreateSession(model, &excess, NULL) == INF_BUSY && !excess);
    CHECK(InfReleaseModel(model) == INF_OK && InfCreateContext(&context) == INF_OK);
    bug("E4 CONTEXT READY\n");

    struct InfGeneration options = {
        .size = sizeof(options), .prompt = prompt, .prompt_bytes = sizeof(prompt) - 1,
        .max_tokens = sizeof(expected) / sizeof(expected[0]),
    };
    struct InfRequestID first, other, cancelled;
    struct InfPartial part;
    ULONG sequence;
    struct InfAsyncStatus status;
    char bytes[256];
    /* About 600 tokens: beyond the Session's context (512 positions). */
    char long_prompt[1200];
    for (unsigned i = 0; i < sizeof(long_prompt); ++i)
        long_prompt[i] = i % 2 ? 'a' : ' ';
    struct InfGeneration too_long = {
        sizeof(too_long), long_prompt, sizeof(long_prompt), INF_GENERATION_REQUEST_MAX_TOKENS
    };
    CHECK(InfSubmitGenerationA(context, a, &too_long, &first) == INF_OK);
    bug("E4 CONTEXT LIMIT REQUEST SUBMITTED\n");
    CHECK(take_terminal(InferenceBase, context, &status) == INF_OK &&
          same(status.id, first) && status.status == INF_INVALID && !status.flags);
    CHECK(InfAckCompletion(context, &first) == INF_OK && InfReleaseRequest(context, &first) == INF_OK);
    puts("E4 CONTEXT LIMIT PASS");
    CHECK(InfSubmitGenerationA(context, a, &options, &first) == INF_OK);
    CHECK(take_partial(InferenceBase, context, &first, &part, bytes, sizeof(bytes)) == INF_OK);
    CHECK(part.sequence == 1 && part.element_id == expected[0]);
    puts("E4 INTEGRATION FIRST TOKEN");
    fflush(stdout);

    /* The first stream remains full while another session advances. */
    struct InfGeneration second = {
        .size = sizeof(second), .prompt = other_prompt, .prompt_bytes = sizeof(other_prompt) - 1,
        .max_tokens = 1,
    };
    CHECK(InfSubmitGenerationA(context, b, &second, &other) == INF_OK);
    CHECK(take_partial(InferenceBase, context, &other, &part, bytes, sizeof(bytes)) == INF_OK);
    CHECK(part.sequence == 1 && part.element_id != expected[0]);
    CHECK(InfAckPartial(context, &other, part.sequence) == INF_OK);
    CHECK(take_terminal(InferenceBase, context, &status) == INF_OK && same(status.id, other) &&
          status.status == INF_OK);
    CHECK(InfAckCompletion(context, &other) == INF_OK && InfReleaseRequest(context, &other) == INF_OK);
    CHECK(InfReleaseSession(b) == INF_OK);

    for (unsigned i = 0; i < options.max_tokens; ++i) {
        CHECK(take_partial(InferenceBase, context, &first, &part, bytes, sizeof(bytes)) == INF_OK);
        CHECK(part.type == INF_PARTIAL_UTF8_BYTES && part.sequence == i + 1 &&
              part.element_id == expected[i] && part.bytes == strlen(pieces[i]) &&
              !memcmp(bytes, pieces[i], part.bytes));
        CHECK(InfAckPartial(context, &first, part.sequence) == INF_OK);
    }
    CHECK(take_terminal(InferenceBase, context, &status) == INF_OK && same(status.id, first) &&
          status.status == INF_OK && (status.flags & INF_ASYNC_EFFECTS_COMMITTED));
    CHECK(InfGetLastSequence(context, &first, &sequence) == INF_OK && sequence == options.max_tokens);
    CHECK(InfCopyResult(context, &first, bytes, sizeof(bytes)) == INF_UNSUPPORTED);
    CHECK(InfAckCompletion(context, &first) == INF_OK && InfReleaseRequest(context, &first) == INF_OK);
    puts("E4 INTEGRATION TOKEN AND BACKPRESSURE PASS");
    fflush(stdout);

    CHECK(InfSubmitGenerationA(context, a, &options, &cancelled) == INF_OK);
    CHECK(take_partial(InferenceBase, context, &cancelled, &part, bytes, sizeof(bytes)) == INF_OK);
    CHECK(InfCancel(context, &cancelled) == INF_OK);
    RemLibrary(InferenceBase);
    CHECK(InferenceBase->lib_Flags & LIBF_DELEXP);
    CHECK(InfCloseContext(context) == INF_BUSY);
    CHECK(take_terminal(InferenceBase, context, &status) == INF_OK && same(status.id, cancelled) &&
          status.status == INF_CANCELED && (status.flags & INF_ASYNC_EFFECTS_COMMITTED));
    CHECK(InfGetLastSequence(context, &cancelled, &sequence) == INF_OK && sequence == 1);
    CHECK(InfAckCompletion(context, &cancelled) == INF_OK &&
          InfReleaseRequest(context, &cancelled) == INF_OK);
    CHECK(InfCloseContext(context) == INF_BUSY && InfReleaseSession(a) == INF_BUSY);
    CHECK(InfAckPartial(context, &cancelled, part.sequence) == INF_OK);
    CHECK(InfCloseContext(context) == INF_OK && InfReleaseSession(a) == INF_OK);
    CloseLibrary(InferenceBase);
    Forbid();
    int expunged = FindName(&SysBase->LibList, (CONST_STRPTR)"inference.library") == NULL;
    Permit();
    CHECK(expunged);
    puts("E4 INTEGRATION PASS");
    return 0;
}
