/* Drive a full model through the experimental named tensor boundary. */
#define _POSIX_C_SOURCE 200112L
#include "ort_bound_run.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef __AROS__
#include <exec/memory.h>
#include <proto/exec.h>
#endif

static void report_memory(const char *phase)
{
#ifdef __AROS__
    printf("guest_memory_%s free=%lu largest=%lu\n", phase,
           (unsigned long)AvailMem(MEMF_ANY),
           (unsigned long)AvailMem(MEMF_LARGEST));
    fflush(stdout);
#else
    (void)phase;
#endif
}

static double wall_seconds(void)
{
    struct timespec sample;
    if (clock_gettime(CLOCK_MONOTONIC, &sample) != 0)
        return -1.0;
    return (double)sample.tv_sec + sample.tv_nsec * 1e-9;
}

static int check(const OrtApi *api, OrtStatus *status)
{
    if (!status)
        return 0;
    fprintf(stderr, "%s\n", api->GetErrorMessage(status));
    api->ReleaseStatus(status);
    return 1;
}

int main(int argc, char **argv)
{
    int no_arena = argc == 5 && !strcmp(argv[4], "--no-arena");
    if (argc != 4 && !no_arena)
        return 2;
    static float features[2000][80], scores[2000][500];
    FILE *input = fopen(argv[2], "rb");
    if (!input)
        return 1;
    size_t bytes = fread(features, 1, sizeof(features), input);
    int valid = bytes && bytes % sizeof(features[0]) == 0 &&
                fgetc(input) == EOF && !ferror(input);
    fclose(input);
    if (!valid)
        return 1;

    const OrtApi *api = OrtGetApiBase()->GetApi(ORT_API_VERSION);
    if (!api)
        return 1;
    OrtEnv *env = NULL;
    OrtSessionOptions *options = NULL;
    OrtSession *session = NULL;
    int64_t frames = bytes / sizeof(features[0]);
    int64_t length = -1;
    struct OrtProbeTensor in[] = {
        {"x", ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, 3, {1, frames, 80}, features, bytes, 0},
        {"x_lens", ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, 1, {1}, &frames, sizeof(frames), 0}
    };
    struct OrtProbeTensor out[] = {
        {"log_probs", ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, 0, {0}, scores, sizeof(scores), 0},
        {"log_probs_len", ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, 0, {0}, &length, sizeof(length) - 1, 0}
    };
    int status = 1;
    report_memory("before");
    double setup_start_wall = wall_seconds();
    if (check(api, api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "bound-run", &env)) ||
        check(api, api->CreateSessionOptions(&options)) ||
        check(api, api->SetIntraOpNumThreads(options, 1)) ||
        check(api, api->SetInterOpNumThreads(options, 1)) ||
        (no_arena && (check(api, api->DisableCpuMemArena(options)) ||
                      check(api, api->DisableMemPattern(options)))) ||
        check(api, api->CreateSession(env, argv[1], options, &session)))
        goto done;
    double setup_end_wall = wall_seconds();
    if (setup_start_wall < 0 || setup_end_wall < setup_start_wall)
        goto done;
    printf("setup_wall_seconds=%.6f\n", setup_end_wall - setup_start_wall);
    report_memory("loaded");
    scores[0][0] = 12345;
    if (!ort_probe_run(api, session, in, 2, out, 2) || length != -1 ||
        scores[0][0] != 12345 || out[0].used || out[1].used)
        goto done;
    out[1].capacity = sizeof(length);
    double start_wall = wall_seconds();
    if (ort_probe_run(api, session, in, 2, out, 2) ||
        out[0].rank != 3 || out[0].dimensions[0] != 1 || out[0].dimensions[2] != 500 ||
        out[1].rank != 1 || out[1].dimensions[0] != 1 ||
        length <= 0 || length > out[0].dimensions[1])
        goto done;
    double end_wall = wall_seconds();
    if (start_wall < 0 || end_wall < start_wall)
        goto done;
    report_memory("after_run");
    FILE *result = fopen(argv[3], "wb");
    if (!result)
        goto done;
    status = fwrite(scores, sizeof(scores[0]), (size_t)length, result) != (size_t)length;
    status |= (fclose(result) != 0);
    printf("feature_frames=%lld allocated_score_frames=%lld valid_score_frames=%lld "
           "inference_wall_seconds=%.6f short_buffer_atomic=pass\n",
           (long long)frames, (long long)out[0].dimensions[1], (long long)length, end_wall - start_wall);
done:
    if (session)
        api->ReleaseSession(session);
    if (options)
        api->ReleaseSessionOptions(options);
    if (env)
        api->ReleaseEnv(env);
    report_memory("released");
    return status;
}
