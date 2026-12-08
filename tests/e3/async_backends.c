#include <stdio.h>
#include <string.h>
#include <exec/execbase.h>
#include <proto/exec.h>
#include <proto/inference.h>

#define CHECK(expr) do { if (!(expr)) { printf("FAIL line %d\n", __LINE__); return 20; } } while (0)

static unsigned char artifact[23988];
static float pixels[784];
static double expected[3][3];

static int load(struct Library *InferenceBase, const char *path, ULONG format,
                struct InfModel **model, struct InfSession **session, struct InfTensor *input)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return 0;
    const ULONG size = fread(artifact, 1, sizeof(artifact), file);
    const int ok = fgetc(file) == EOF && !ferror(file);
    fclose(file);
    return ok && InfLoadModel(INF_BACKEND_AUTO, format, artifact, size, model, NULL) == INF_OK
        && InfGetTensorInfo(*model, INF_INPUT, &input->info) == INF_OK
        && InfCreateSession(*model, session, NULL) == INF_OK;
}

static LONG next_event(struct Library *InferenceBase, struct InfContext *context,
                       struct InfAsyncStatus *event)
{
    const ULONG mask = InfCompletionSignal(context);
    if (!mask)
        return INF_INVALID;
    LONG status;
    while ((status = InfGetCompletion(context, event)) == INF_EMPTY)
        Wait(mask);
    return status;
}

static int same(const struct InfRequestID *a, const struct InfRequestID *b)
{
    return a->generation == b->generation && a->slot == b->slot;
}

static void print_logits(const char *label, const float *values)
{
    printf("%s", label);
    for (unsigned i = 0; i < 10; ++i)
        printf(" %.9g", (double)values[i]);
    puts("");
}

int main(int argc, char **argv)
{
    const int alloc_test = argc == 2 && !strcmp(argv[1], "--alloc");
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E3_VERSION);
    CHECK(InferenceBase);
    struct InfContext *a = NULL, *b = NULL;
    struct InfModel *mnist = NULL, *lif = NULL;
    struct InfSession *classifier = NULL, *neural = NULL, *reference = NULL;
    double level = 1;
    struct InfTensor images = {.data = pixels, .capacity = sizeof(pixels)};
    struct InfTensor levels = {.data = &level, .capacity = sizeof(level)};
    CHECK(load(InferenceBase, "SYS:e1-weights.bin", INF_FORMAT_MNIST12_FP32,
               &mnist, &classifier, &images));
    CHECK(load(InferenceBase, "SYS:e2-model.lif", INF_FORMAT_LIF_BINARY64,
               &lif, &neural, &levels));
    CHECK(InfCreateSession(lif, &reference, NULL) == INF_OK);
    CHECK(InfCreateContext(&a) == INF_OK && InfCreateContext(&b) == INF_OK);

    struct InfTensor output = {.capacity = sizeof(expected[0])};
    CHECK(InfGetTensorInfo(lif, INF_OUTPUT, &output.info) == INF_OK);
    CHECK(InfReleaseModel(mnist) == INF_OK && InfReleaseModel(lif) == INF_OK);
    struct InfRequest temporal = {.size = sizeof(temporal), .ticks = 4,
                                  .flags = INF_REQUEST_REWARD, .input = &levels,
                                  .reward = 1, .learning_rate = 1};
    for (unsigned i = 0; i < 3; ++i) {
        level = i == 1 ? 0.5 : 1;
        output.data = expected[i];
        temporal.output = &output;
        CHECK(InfRunRequestA(reference, &temporal) == INF_OK);
    }
    temporal.output = NULL;
    struct InfRequest evaluate = {.size = sizeof(evaluate), .input = &images};
    struct InfRequestID eval[8], steps[3], refused;
    struct InfAsyncStatus status;
    CHECK(InfSubmitA(a, classifier, INF_ASYNC_ADVANCE, &temporal, &refused) == INF_UNSUPPORTED);
    if (alloc_test) {
        CHECK(InfSubmitA(a, classifier, INF_ASYNC_EVALUATE, &evaluate, &refused) == INF_NO_MEMORY);
        CHECK(!refused.generation && InfGetCompletion(a, &status) == INF_EMPTY);
        CHECK(InfSubmitA(b, neural, INF_ASYNC_ADVANCE, &temporal, &refused) == INF_NO_MEMORY);
        CHECK(!refused.generation && InfGetCompletion(b, &status) == INF_EMPTY);
        puts("E3 ALLOCATION ROLLBACK PASS");
    }
    CHECK(InfSubmitA(a, classifier, INF_ASYNC_EVALUATE, &evaluate, &eval[0]) == INF_OK);
    for (unsigned i = 0; i < 784; ++i)
        pixels[i] = (float)(i % 17) / 16.0f;
    for (unsigned i = 1; i < 8; ++i)
        CHECK(InfSubmitA(a, classifier, INF_ASYNC_EVALUATE, &evaluate, &eval[i]) == INF_OK);
    CHECK(InfSubmitA(a, classifier, INF_ASYNC_EVALUATE, &evaluate, &refused) == INF_BUSY);
    CHECK(InfSubmitA(b, classifier, INF_ASYNC_EVALUATE, &evaluate, &refused) == INF_BUSY);
    pixels[0] = 123;
    for (unsigned i = 0; i < 3; ++i) {
        level = i == 1 ? 0.5 : 1;
        CHECK(InfSubmitA(b, neural, INF_ASYNC_ADVANCE, &temporal, &steps[i]) == INF_OK);
    }
    level = 0;
    CHECK(InfReleaseSession(neural) == INF_BUSY);
    CHECK(InfCancel(a, &eval[7]) == INF_OK);
    CHECK(InfPollRequest(a, &eval[7], &status) == INF_OK);
    RemLibrary(InferenceBase);
    CHECK(InferenceBase->lib_Flags & LIBF_DELEXP);

    for (unsigned i = 0; i < 3; ++i) {
        double rates[3];
        CHECK(next_event(InferenceBase, b, &status) == INF_OK);
        CHECK(same(&steps[i], &status.id) && status.status == INF_OK &&
              status.phase == INF_ASYNC_TERMINAL && (status.flags & INF_ASYNC_EFFECTS_COMMITTED));
        CHECK(InfCopyResult(b, &status.id, rates, sizeof(rates)) == INF_OK);
        CHECK(!memcmp(rates, expected[i], sizeof(rates)));
        CHECK(InfReleaseRequest(b, &status.id) == INF_OK);
        CHECK(InfAckCompletion(b, &status.id) == INF_OK);
        CHECK(InfAckCompletion(b, &status.id) == INF_INVALID);
    }
    for (unsigned i = 0; i < 8; ++i) {
        float result[10];
        CHECK(next_event(InferenceBase, a, &status) == INF_OK);
        CHECK(status.id.slot < 8 && same(&eval[status.id.slot], &status.id));
        if (same(&eval[0], &status.id) || same(&eval[1], &status.id)) {
            CHECK(status.status == INF_OK);
            CHECK(InfCopyResult(a, &status.id, result, sizeof(result)) == INF_OK);
            print_logits(same(&eval[0], &status.id) ? "zeros" : "ramp", result);
        } else if (same(&eval[7], &status.id)) {
            CHECK(status.status == INF_CANCELED && status.flags == INF_ASYNC_CANCEL_REQUESTED);
            CHECK(InfCopyResult(a, &status.id, result, sizeof(result)) == INF_CANCELED);
        }
        CHECK(InfAckCompletion(a, &status.id) == INF_OK);
        CHECK(InfReleaseRequest(a, &status.id) == INF_OK);
    }
    CHECK(InfGetCompletion(a, &status) == INF_EMPTY && InfGetCompletion(b, &status) == INF_EMPTY);
    CHECK(InfSubmitA(b, neural, INF_ASYNC_ADVANCE, &temporal, &refused) == INF_OK);
    CHECK(InfCloseContext(b) == INF_BUSY);
    CHECK(InfSubmitA(b, neural, INF_ASYNC_ADVANCE, &temporal, &steps[0]) == INF_BUSY);
    CHECK(next_event(InferenceBase, b, &status) == INF_OK && same(&refused, &status.id));
    CHECK(InfAckCompletion(b, &status.id) == INF_OK && InfReleaseRequest(b, &status.id) == INF_OK);
    CHECK(InfCancel(a, &eval[0]) == INF_INVALID);
    CHECK(InfCloseContext(a) == INF_OK && InfCloseContext(b) == INF_OK);
    CHECK(InfReleaseSession(classifier) == INF_OK && InfReleaseSession(neural) == INF_OK &&
          InfReleaseSession(reference) == INF_OK);
    CloseLibrary(InferenceBase);
    Forbid();
    int removed = FindName(&SysBase->LibList, (CONST_STRPTR)"inference.library") == NULL;
    Permit();
    CHECK(removed);
    puts("E3 ASYNC BACKENDS PASS");
    return 0;
}
