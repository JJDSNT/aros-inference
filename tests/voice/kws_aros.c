/* Independent client: select fixed-weight models explicitly, through Exec. */
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/inference.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mfcc.h"

#define CHECK(expr) do { if (!(expr)) { printf("voice graph failure line %d\n", __LINE__); return 20; } } while (0)

enum { FEATURES = VOICE_MFCC_FEATURES, CLASSES = 2, MODEL_CAP = 1024 * 1024 };

static int64_t clock_us(clockid_t clock)
{
    struct timespec now;
    return clock_gettime(clock, &now) == 0
        ? (int64_t)now.tv_sec * 1000000 + now.tv_nsec / 1000 : -1;
}

static int64_t now_us(void)
{
    return clock_us(CLOCK_MONOTONIC);
}

static size_t read_file(const char *path, void *data, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return 0;
    size_t bytes = fread(data, 1, capacity, file);
    int extra = fgetc(file);
    if (extra != EOF || ferror(file))
        bytes = 0;
    fclose(file);
    return bytes;
}

static void print_scores(unsigned model, unsigned fixture, const float *scores)
{
    printf("model=%u fixture=%u scores=%.9g %.9g\n", model, fixture,
           (double)scores[0], (double)scores[1]);
}

static IPTR try_short_stack(IPTR library, IPTR artifact, IPTR size)
{
    struct Library *InferenceBase = (struct Library *)library;
    struct InfModel *model = NULL;
    LONG status = InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_NCNN_FIXED_FP32,
                               (CONST_APTR)artifact, size, &model, NULL);
    if (model)
        InfReleaseModel(model);
    return status;
}

int main(int argc, char **argv)
{
    int low_stack = argc == 3 && strcmp(argv[2], "--low-stack") == 0;
    int paced = argc == 8 && strcmp(argv[7], "--pcm-paced") == 0;
    int synchronous = argc == 8 && strcmp(argv[7], "--pcm-sync") == 0;
    int pcm_replay = paced || synchronous || (argc == 8 && strcmp(argv[7], "--pcm") == 0);
    if (!low_stack && !pcm_replay && argc != 6 && argc != 7)
        return 2;
    char *end = NULL;
    unsigned long repeats = argc >= 7 ? strtoul(argv[6], &end, 10) : 1;
    if (!repeats || repeats > 1000 || (end && *end))
        return 2;
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    CHECK(InferenceBase);
    struct InfSession *sessions[3] = {NULL};
    struct InfTensorInfo input_info[2] = {{0}}, output_info[2] = {{0}};
    unsigned char *artifact = malloc(MODEL_CAP);
    CHECK(artifact);
    if (low_stack) {
        enum { LOW_STACK_BYTES = 16 * 1024 };
        size_t size = read_file(argv[1], artifact, MODEL_CAP);
        unsigned char *stack = AllocVec(LOW_STACK_BYTES, MEMF_ANY);
        CHECK(size > 20 && stack);
        struct StackSwapStruct swap = {stack, stack + LOW_STACK_BYTES, stack + LOW_STACK_BYTES};
        struct StackSwapArgs arguments = {{(IPTR)InferenceBase, (IPTR)artifact, size}};
        IPTR status = NewStackSwap(&swap, (APTR)try_short_stack, &arguments);
        FreeVec(stack);
        free(artifact);
        CloseLibrary(InferenceBase);
        CHECK(status == INF_NO_MEMORY);
        puts("short stack rejected");
        return 0;
    }
    for (unsigned i = 0; i < 2; ++i) {
        struct InfModel *model = NULL;
        size_t used = read_file(argv[1 + i], artifact, MODEL_CAP);
        CHECK(used > 20 && InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_NCNN_FIXED_FP32,
                                       artifact, used, &model, NULL) == INF_OK);
        CHECK(InfGetTensorInfo(model, INF_INPUT, &input_info[i]) == INF_OK);
        CHECK(InfGetTensorInfo(model, INF_OUTPUT, &output_info[i]) == INF_OK);
        CHECK(input_info[i].element == INF_ELEMENT_FP32 &&
              input_info[i].layout == INF_LAYOUT_NCHW && input_info[i].rank == 4 &&
              input_info[i].dimensions[0] == 1 && input_info[i].dimensions[1] == 1 &&
              input_info[i].dimensions[2] == 49 && input_info[i].dimensions[3] == 10);
        CHECK(output_info[i].element == INF_ELEMENT_FP32 &&
              output_info[i].layout == INF_LAYOUT_NC && output_info[i].rank == 2 &&
              output_info[i].dimensions[0] == 1 && output_info[i].dimensions[1] == CLASSES);
        CHECK(InfCreateSession(model, &sessions[i], NULL) == INF_OK);
        if (!i)
            CHECK(InfCreateSession(model, &sessions[2], NULL) == INF_OK);
        CHECK(InfReleaseModel(model) == INF_OK);
        if (!i) {
            CHECK(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_NCNN_FIXED_FP32,
                               artifact, used - 1, &model, NULL) == INF_MALFORMED && !model);
            artifact[20] = 255;  /* unknown operation */
            CHECK(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_NCNN_FIXED_FP32,
                               artifact, used, &model, NULL) == INF_UNSUPPORTED && !model);
        }
    }
    free(artifact);
    static float data[3][FEATURES];
    float reference[2][3][CLASSES];
    int16_t *pcm = pcm_replay ? malloc(VOICE_MFCC_SAMPLES * sizeof(*pcm)) : NULL;
    CHECK(!pcm_replay || pcm);
    for (unsigned fixture = 0; fixture < 3; ++fixture) {
        if (pcm_replay) {
            size_t length = VOICE_MFCC_SAMPLES * sizeof(*pcm);
            int64_t start = now_us();
            CHECK(read_file(argv[3 + fixture], pcm, length) == length);
            CHECK(voice_mfcc_44100(pcm, data[fixture]));
            printf("fixture=%u pcm_and_mfcc_us=%" PRId64 "\n", fixture, now_us() - start);
            // Both reference manifests encode the same input quantization.
            const double scale = 0.0235294122248888;
            for (unsigned j = 0; j < FEATURES; ++j) {
                double value = nearbyint(data[fixture][j] / scale) - 1;
                data[fixture][j] = (float)((fmin(127, fmax(-128, value)) + 1) * scale);
            }
        } else {
            CHECK(read_file(argv[3 + fixture], data[fixture], sizeof(data[fixture])) == sizeof(data[fixture]));
        }
        for (unsigned model = 0; model < 2; ++model) {
            struct InfTensor input = {input_info[model], data[fixture], sizeof(data[fixture])};
            struct InfTensor output = {output_info[model], reference[model][fixture],
                                       sizeof(reference[model][fixture])};
            CHECK(InfExecute(sessions[model], &input, &output, NULL) == INF_OK);
            float sum = 0;
            for (unsigned j = 0; j < CLASSES; ++j) {
                CHECK(isfinite(reference[model][fixture][j]));
                sum += reference[model][fixture][j];
            }
            CHECK(fabsf(sum - 1) < 0.0001f);
            print_scores(model, fixture, reference[model][fixture]);
        }
    }
    free(pcm);
    CHECK(reference[0][1][1] >= 0.5f && reference[0][0][1] < 0.5f &&
          reference[0][2][1] < 0.5f && reference[1][1][1] < 0.5f);

    if (synchronous) {
        struct InfTensor input = {input_info[0], data[1], sizeof(data[1])};
        float scores[CLASSES];
        struct InfTensor output = {output_info[0], scores, sizeof(scores)};
        /* Exec updates task CPU accounting on task switches. */
        Delay(1);
        int64_t cpu_start = clock_us(CLOCK_THREAD_CPUTIME_ID);
        int64_t wall_start = now_us();
        for (unsigned long i = 0; i < repeats; ++i) {
            CHECK(InfExecute(sessions[0], &input, &output, NULL) == INF_OK);
            CHECK(!memcmp(scores, reference[0][1], sizeof(scores)));
        }
        int64_t wall_end = now_us();
        Delay(1);
        int64_t cpu_end = clock_us(CLOCK_THREAD_CPUTIME_ID);
        CHECK(wall_start >= 0 && wall_end >= wall_start && cpu_start >= 0 && cpu_end >= cpu_start);
        for (unsigned i = 0; i < 3; ++i)
            CHECK(InfReleaseSession(sessions[i]) == INF_OK);
        CloseLibrary(InferenceBase);
        printf("sync_requests=%lu wall_us=%" PRId64 " task_cpu_us=%" PRId64 "\n",
               repeats, wall_end - wall_start, cpu_end - cpu_start);
        return 0;
    }

    struct InfContext *context = NULL;
    CHECK(InfCreateContext(&context) == INF_OK);
    int64_t start = now_us();
    CHECK(start >= 0);
    printf("graph_start_us=%" PRId64 "\n", start);
    fflush(stdout);
    int64_t max_batch = 0;
    int64_t max_request = 0;
    unsigned requests_over_120ms = 0;
    unsigned delivered = 0, skipped = 0, recovering = 0, recovered = 0, max_gap = 0;
    int64_t latest_finish = start;
    static const unsigned fixture_for_session[] = {1, 1, 0};
    for (unsigned long batch = 0; batch < repeats; ++batch) {
        if (paced) {
            int64_t due = start + (int64_t)batch * 120000;
            if (latest_finish > due) {
                ++skipped;
                if (++recovering > max_gap)
                    max_gap = recovering;
                continue;
            }
            int64_t delay = due - now_us();
            if (delay > 0)
                Delay((delay + 19999) / 20000);
        }
        struct InfRequestID ids[3];
        int64_t submitted[3];
        int64_t mark = now_us();
        for (unsigned i = 0; i < 3; ++i) {
            unsigned model = i == 1;
            unsigned fixture = fixture_for_session[i];
            struct InfTensor input = {input_info[model], data[fixture], sizeof(data[fixture])};
            struct InfRequest job = {.size = sizeof(job), .input = &input};
            submitted[i] = now_us();
            CHECK(InfSubmitA(context, sessions[i], INF_ASYNC_EVALUATE, &job, &ids[i]) == INF_OK);
        }
        unsigned completed = 0;
        for (unsigned j = 0; j < 3; ++j) {
            struct InfAsyncStatus event;
            LONG status;
            while ((status = InfGetCompletion(context, &event)) == INF_EMPTY)
                Wait(InfCompletionSignal(context));
            CHECK(status == INF_OK && event.status == INF_OK);
            unsigned i = 0;
            while (i < 3 && (ids[i].slot != event.id.slot || ids[i].generation != event.id.generation))
                ++i;
            CHECK(i < 3 && !(completed & (1u << i)));
            int64_t done = now_us();
            CHECK(submitted[i] >= 0 && done >= submitted[i]);
            int64_t interval = done - submitted[i];
            if (interval > max_request)
                max_request = interval;
            requests_over_120ms += interval > 120000;
            completed |= 1u << i;
            float scores[CLASSES];
            CHECK(InfCopyResult(context, &event.id, scores, sizeof(scores)) == INF_OK);
            CHECK(!memcmp(scores, reference[i == 1][fixture_for_session[i]], sizeof(scores)));
            CHECK(InfAckCompletion(context, &event.id) == INF_OK);
            CHECK(InfReleaseRequest(context, &event.id) == INF_OK);
        }
        int64_t stop = now_us();
        CHECK(mark >= 0 && stop >= mark);
        latest_finish = stop;
        ++delivered;
        if (recovering) {
            ++recovered;
            recovering = 0;
        }
        if (stop - mark > max_batch)
            max_batch = stop - mark;
    }
    int64_t finish = now_us();
    CHECK(finish >= start && InfCloseContext(context) == INF_OK);
    for (unsigned i = 0; i < 3; ++i)
        CHECK(InfReleaseSession(sessions[i]) == INF_OK);
    CloseLibrary(InferenceBase);
    printf("graph_end_us=%" PRId64 " batches=%lu max_batch_wall_us=%" PRId64 "\n",
           finish, repeats, max_batch);
    printf("max_request_observed_wall_us=%" PRId64 " requests_over_120ms=%u\n",
           max_request, requests_over_120ms);
    if (paced)
        printf("hop_us=120000 delivered=%u skipped=%u recovered_bursts=%u max_skip_burst=%u\n",
               delivered, skipped, recovered, max_gap);
    puts("KWS NATIVE COMPLETE");
    return 0;
}
