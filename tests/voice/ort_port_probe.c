/* Minimal-runtime control. Load a small graph from bytes on either target. */
#include "ort_bound_run.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef __AROS__
#include <exec/memory.h>
#include <proto/exec.h>
#endif

static int failed(const OrtApi *api, OrtStatus *status)
{
    if (!status)
        return 0;
    fprintf(stderr, "%s\n", api->GetErrorMessage(status));
    api->ReleaseStatus(status);
    return 1;
}

int main(int argc, char **argv)
{
    const int file_mode = argc == 3 && strcmp(argv[1], "--file") == 0;
    if (argc != 2 && !file_mode)
        return 2;
    unsigned char model[16384];
    size_t size = 0;
    if (!file_mode) {
        FILE *input = fopen(argv[1], "rb");
        if (!input)
            return 1;
        size = fread(model, 1, sizeof(model), input);
        int valid = size && fgetc(input) == EOF && !ferror(input);
        fclose(input);
        if (!valid)
            return 1;
    }

    const OrtApiBase *base = OrtGetApiBase();
    const OrtApi *api = base->GetApi(ORT_API_VERSION);
    if (!api)
        return 1;
    int status = 1;
    OrtEnv *env = NULL;
    OrtSessionOptions *options = NULL;
    OrtSession *session = NULL;
#ifdef __AROS__
    ULONG mem_before = AvailMem(MEMF_ANY);
#endif
    clock_t begin = clock();
    if (failed(api, api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "ort-port", &env)) ||
        failed(api, api->CreateSessionOptions(&options)) ||
        failed(api, api->SetIntraOpNumThreads(options, 1)) ||
        failed(api, api->SetInterOpNumThreads(options, 1)))
        goto done;
    OrtStatus *load = file_mode ? api->CreateSession(env, argv[2], options, &session)
                                : api->CreateSessionFromArray(env, model, size, options, &session);
    if (failed(api, load))
        goto done;
    clock_t loaded = clock();

    int64_t data[] = {-100, -7, 0, 4294967296LL, -4294967296LL};
    int64_t values[5];
    struct OrtProbeTensor in = {"input", ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64,
                                1, {1}, data, sizeof(data), 0};
    struct OrtProbeTensor out = {"output", ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64,
                                 0, {0}, values, sizeof(values), 0};
    for (int shape = 1; shape <= 5; shape += 4) {
        in.dimensions[0] = shape;
        if (ort_probe_run(api, session, &in, 1, &out, 1) || out.rank != 1 ||
            out.dimensions[0] != shape || out.used != (size_t)shape * sizeof(*values))
            goto done;
        for (int i = 0; i < shape; ++i)
            if (values[i] != data[i] + 7)
                goto done;
        printf("rank=1 extent=%d int64=pass\n", shape);
    }
    printf("runtime=%s input=%s setup_cpu_ms=%.3f run_cpu_ms=%.3f\n",
           base->GetVersionString(), file_mode ? "file" : "buffer",
           1000.0 * (loaded - begin) / CLOCKS_PER_SEC,
           1000.0 * (clock() - loaded) / CLOCKS_PER_SEC);
#ifdef __AROS__
    printf("guest_free_before=%lu guest_free_with_session=%lu\n",
           (unsigned long)mem_before, (unsigned long)AvailMem(MEMF_ANY));
#endif
    status = 0;
done:
    if (session)
        api->ReleaseSession(session);
    if (options)
        api->ReleaseSessionOptions(options);
    if (env)
        api->ReleaseEnv(env);
#ifdef __AROS__
    printf("guest_free_after_release=%lu\n", (unsigned long)AvailMem(MEMF_ANY));
#endif
    return status;
}
