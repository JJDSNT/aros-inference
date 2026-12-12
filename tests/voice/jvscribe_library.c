#define _POSIX_C_SOURCE 200112L
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct Library *InferenceBase;
static float features[2000][80], scores[2000][500];


static double seconds(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        return -1;
    return now.tv_sec + now.tv_nsec * 1e-9;
}

static int transcript(const char *path, size_t frames)
{
    static char vocabulary[500][64];
    char line[128];
    FILE *input = fopen(path, "r");
    if (!input)
        return 0;
    for (unsigned i = 0; i < 500; ++i) {
        if (!fgets(line, sizeof(line), input)) {
            fclose(input);
            return 0;
        }
        char *separator = strrchr(line, ' ');
        char *end;
        if (!separator || separator == line || (size_t)(separator - line) >= sizeof(vocabulary[0]) ||
            strtoul(separator + 1, &end, 10) != i || *end != '\n') {
            fclose(input);
            return 0;
        }
        *separator = 0;
        strcpy(vocabulary[i], line);
    }
    fclose(input);

    printf("native_transcript=");
    unsigned previous = 0;
    int emitted = 0;
    for (size_t frame = 0; frame < frames; ++frame) {
        unsigned winner = 0;
        for (unsigned token = 1; token < 500; ++token)
            if (scores[frame][token] > scores[frame][winner])
                winner = token;
        if (winner && winner != previous) {
            const char *text = vocabulary[winner];
            if (!strncmp(text, "\xe2\x96\x81", 3)) {
                if (emitted)
                    putchar(' ');
                text += 3;
            }
            fputs(text, stdout);
            emitted |= *text != 0;
        }
        previous = winner;
    }
    putchar('\n');
    return emitted;
}

int main(int argc, char **argv)
{
    int shared = argc == 6 && !strcmp(argv[5], "--shared");
    if (argc != 5 && !shared)
        return 20;
    FILE *input = fopen(argv[2], "rb");
    if (!input)
        return 20;
    size_t bytes = fread(features, 1, sizeof(features), input);
    int valid = bytes && bytes % sizeof(features[0]) == 0 &&
                fgetc(input) == EOF && !ferror(input);
    fclose(input);
    if (!valid)
        return 20;

    printf("guest_free_before=%lu\n", (unsigned long)AvailMem(MEMF_ANY));
    double setup = seconds();
    InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_NAMED_TENSOR_VERSION);
    if (!InferenceBase)
        return 20;
    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    ULONG format = 0;
    int result = 20;
    if (InfQueryBackend(INF_BACKEND_ORT_CPU, &format) != INF_OK || format != INF_FORMAT_ORT ||
        InfLoadModelFile(INF_BACKEND_ORT_CPU, format, (CONST_STRPTR)argv[1], &model) != INF_OK ||
        InfCreateSession(model, &session, NULL) != INF_OK)
        goto done;
    printf("setup_wall_seconds=%.6f guest_free_loaded=%lu\n",
           seconds() - setup, (unsigned long)AvailMem(MEMF_ANY));
    if (InfReleaseModel(model) != INF_OK)
        goto done;
    model = NULL;

    ULONG frames = bytes / sizeof(features[0]);
    int64_t length = -1, input_length = frames;
    struct InfNamedTensor in[] = {
        {(CONST_STRPTR)"x", {{INF_ELEMENT_FP32, INF_LAYOUT_CONTIGUOUS, 3, {1, frames, 80}, bytes, 4},
                features, bytes}},
        {(CONST_STRPTR)"x_lens", {{INF_ELEMENT_INT64, INF_LAYOUT_CONTIGUOUS, 1, {1}, 8, 8},
                    &input_length, 8}},
    };
    struct InfNamedTensor out[] = {
        {(CONST_STRPTR)"log_probs", {{INF_ELEMENT_FP32, INF_LAYOUT_CONTIGUOUS, 0, {0}, 0, 0},
                        scores, sizeof(scores)}},
        {(CONST_STRPTR)"log_probs_len", {{INF_ELEMENT_INT64, INF_LAYOUT_CONTIGUOUS, 0, {0}, 0, 0},
                            &length, 7}},
    };
    struct InfTensorRequest request = {sizeof(request), 2, 2, in, out};
    struct InfTensorInfo before = out[0].tensor.info;
    scores[0][0] = 12345;
    if (InfRunTensorRequestA(session, &request) == INF_OK || length != -1 ||
        scores[0][0] != 12345 || memcmp(&before, &out[0].tensor.info, sizeof(before)))
        goto done;
    out[1].tensor.capacity = sizeof(length);
    double run = seconds();
    if (InfRunTensorRequestA(session, &request) != INF_OK ||
        out[0].tensor.info.rank != 3 || out[0].tensor.info.dimensions[0] != 1 ||
        out[0].tensor.info.dimensions[2] != 500 || out[1].tensor.info.rank != 1 ||
        out[1].tensor.info.dimensions[0] != 1 ||
        length <= 0 || length > out[0].tensor.info.dimensions[1])
        goto done;
    printf("inference_wall_seconds=%.6f\n", seconds() - run);
    FILE *output = fopen(argv[3], "wb");
    if (!output)
        goto done;
    size_t written = fwrite(scores, sizeof(scores[0]), length, output);
    if (fclose(output) != 0 || written != (size_t)length)
        goto done;
    if (!transcript(argv[4], length))
        goto done;
    printf("feature_frames=%lu allocated_score_frames=%lu valid_score_frames=%lld "
           "short_buffer_atomic=pass library=pass\n", (unsigned long)frames,
           (unsigned long)out[0].tensor.info.dimensions[1], (long long)length);
    result = 0;
done:
    if (session && InfReleaseSession(session) != INF_OK)
        result = 20;
    if (model && InfReleaseModel(model) != INF_OK)
        result = 20;
    if (shared) {
        CloseLibrary(InferenceBase);
        printf("stt_session_closed=%d guest_free_released=%lu\n", !result,
               (unsigned long)AvailMem(MEMF_ANY));
        return result;
    }
    RemLibrary(InferenceBase);
    CloseLibrary(InferenceBase);
    Forbid();
    int expunged = FindName(&SysBase->LibList, (CONST_STRPTR)"inference.library") == NULL;
    Permit();
    if (expunged)
        printf("library_expunged=pass guest_free_released=%lu\n", (unsigned long)AvailMem(MEMF_ANY));
    return expunged ? result : 20;
}
