#define _POSIX_C_SOURCE 200112L
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

struct Library *InferenceBase;
enum { SAMPLE_RATE = 22050, MAX_SAMPLES = SAMPLE_RATE * 20, MAX_TOKENS = 256 };
static float waveform[MAX_SAMPLES];
static int16_t pcm[MAX_SAMPLES];

static double seconds(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        return -1;
    return now.tv_sec + now.tv_nsec * 1e-9;
}

static int synthesize(struct InfSession *session, const char *input_path,
                      const char *output_path, int short_buffer)
{
    float scales[3] = {0};
    int64_t tokens[MAX_TOKENS];
    FILE *input = fopen(input_path, "rb");
    if (!input)
        return 0;
    int header = fread(scales, sizeof(scales), 1, input) == 1;
    ULONG bytes = fread(tokens, 1, sizeof(tokens), input);
    int valid = header && bytes && bytes % sizeof(tokens[0]) == 0 &&
                fgetc(input) == EOF && !ferror(input);
    fclose(input);
    if (!valid)
        return 0;
    int64_t count = bytes / sizeof(tokens[0]);
    struct InfNamedTensor in[] = {
        {(CONST_STRPTR)"input", {{INF_ELEMENT_INT64, INF_LAYOUT_CONTIGUOUS, 2, {1, (ULONG)count}, bytes, 8},
                                tokens, bytes}},
        {(CONST_STRPTR)"input_lengths", {{INF_ELEMENT_INT64, INF_LAYOUT_CONTIGUOUS, 1, {1}, 8, 8},
                                        &count, 8}},
        {(CONST_STRPTR)"scales", {{INF_ELEMENT_FP32, INF_LAYOUT_CONTIGUOUS, 1, {3}, sizeof(scales), 4},
                                 scales, sizeof(scales)}},
    };
    struct InfNamedTensor out = {
        (CONST_STRPTR)"output", {{INF_ELEMENT_FP32, INF_LAYOUT_CONTIGUOUS, 0, {0}, 0, 0},
                                 waveform, sizeof(waveform)}
    };
    struct InfTensorRequest request = {sizeof(request), 3, 1, in, &out};
    if (short_buffer) {
        waveform[0] = 12345;
        out.tensor.capacity = sizeof(waveform[0]);
        if (InfRunTensorRequestA(session, &request) != INF_EXECUTION_FAILED ||
            waveform[0] != 12345 || out.tensor.info.rank || out.tensor.info.bytes)
            return 0;
        out.tensor.capacity = sizeof(waveform);
        puts("short_buffer_atomic=pass");
    }
    double start = seconds();
    LONG status = InfRunTensorRequestA(session, &request);
    double elapsed = seconds() - start;
    const struct InfTensorInfo *info = &out.tensor.info;
    ULONG samples = info->dimensions[3];
    if (status != INF_OK || info->rank != 4 || info->dimensions[0] != 1 ||
        info->dimensions[1] != 1 || info->dimensions[2] != 1 || !samples ||
        samples > MAX_SAMPLES || info->bytes != samples * sizeof(float)) {
        fprintf(stderr, "inference status=%ld rank=%lu shape=%lu,%lu,%lu,%lu\n", (long)status,
                (unsigned long)info->rank, (unsigned long)info->dimensions[0],
                (unsigned long)info->dimensions[1], (unsigned long)info->dimensions[2],
                (unsigned long)samples);
        return 0;
    }
    for (ULONG i = 0; i < samples; ++i) {
        float sample = waveform[i];
        if (!isfinite(sample))
            return 0;
        if (sample > 1)
            sample = 1;
        if (sample < -1)
            sample = -1;
        sample *= 32767;
        pcm[i] = (int16_t)(sample < 0 ? sample - 0.5f : sample + 0.5f);
    }
    FILE *output = fopen(output_path, "wb");
    if (!output)
        return 0;
    size_t written = fwrite(pcm, sizeof(pcm[0]), samples, output);
    if (fclose(output) || written != samples)
        return 0;
    printf("pcm=%s tokens=%lld scale=%.2f samples=%lu inference_wall_seconds=%.6f "
           "rtf=%.4f guest_free_after_run=%lu\n", output_path, (long long)count,
           (double)scales[1], (unsigned long)samples, elapsed,
           elapsed * SAMPLE_RATE / samples, (unsigned long)AvailMem(MEMF_ANY));
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 4 || argc % 2)
        return 20;
    printf("guest_free_before=%lu\n", (unsigned long)AvailMem(MEMF_ANY));
    double start = seconds();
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
    printf("setup_wall_seconds=%.6f guest_free_loaded=%lu\n", seconds() - start,
           (unsigned long)AvailMem(MEMF_ANY));
    for (int i = 2; i < argc; i += 2)
        if (!synthesize(session, argv[i], argv[i + 1], i == 2))
            goto done;
    result = 0;
done:
    if (session && InfReleaseSession(session) != INF_OK)
        result = 20;
    if (model && InfReleaseModel(model) != INF_OK)
        result = 20;
    RemLibrary(InferenceBase);
    CloseLibrary(InferenceBase);
    Forbid();
    int expunged = FindName(&SysBase->LibList, (CONST_STRPTR)"inference.library") == NULL;
    Permit();
    if (!result && expunged) {
        printf("library_expunged=pass guest_free_released=%lu\n",
               (unsigned long)AvailMem(MEMF_ANY));
        return 0;
    }
    return 20;
}
