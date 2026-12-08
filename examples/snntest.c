#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/inference.h>

static int require(int pass, const char *name)
{
    printf("%s %s\n", pass ? "PASS" : "FAIL", name);
    fflush(stdout);
    return pass;
}
#define CHECK(expr, label) do { if (!require((expr), (label))) goto done; } while (0)

int main(int argc, char **argv)
{
    unsigned char model_bytes[512], initial[32], learned[32], comparison[32];
    struct InfModel *model = NULL, *explicit_model = NULL;
    struct InfSession *a = NULL, *b = NULL;
    struct Library *InferenceBase = NULL;
    int exit_code = 20;
    if (argc != 2)
        return exit_code;
    FILE *file = fopen(argv[1], "rb");
    if (!file)
        return exit_code;
    ULONG size = fread(model_bytes, 1, sizeof(model_bytes), file);
    int ok = !ferror(file) && feof(file);
    fclose(file);
    if (!ok)
        return exit_code;

    InferenceBase = OpenLibrary("inference.library", INF_E2_VERSION);
    CHECK(InferenceBase, "disk OpenLibrary version 2");
    struct InfBackendInfo info;
    CHECK(InfGetBackendInfo(0, &info) == INF_OK && info.backend == INF_BACKEND_NCNN_CPU &&
          info.capabilities == INF_CAP_EVALUATE, "registry ncnn");
    CHECK(InfGetBackendInfo(1, &info) == INF_OK && info.backend == INF_BACKEND_SNN_CPU &&
          (info.capabilities & INF_CAP_LEARNING) && info.tick_microseconds == 1000 &&
          info.max_ticks == 400, "registry SNN");
    CHECK(InfGetBackendInfo(2, &info) == INF_UNSUPPORTED, "registry end");

    struct TagItem caps[] = {{INF_TAG_REQUIRED_CAPS, INF_CAP_ADVANCE | INF_CAP_LEARNING},
                             {TAG_DONE, 0}};
    CHECK(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_LIF_BINARY64, model_bytes, size,
                       &model, NULL) == INF_UNSUPPORTED && !model, "explicit incompatibility");
    caps[0].ti_Data = INF_CAP_EVALUATE;
    CHECK(InfLoadModel(INF_BACKEND_AUTO, INF_FORMAT_LIF_BINARY64, model_bytes, size,
                       &model, caps) == INF_UNSUPPORTED && !model, "missing capability");
    caps[0].ti_Data = INF_CAP_ADVANCE | INF_CAP_LEARNING;
    CHECK(InfLoadModel(INF_BACKEND_AUTO, INF_FORMAT_LIF_BINARY64, model_bytes, size - 1,
                       &model, caps) == INF_MALFORMED && !model, "truncated model");
    CHECK(InfLoadModel(INF_BACKEND_SNN_CPU, INF_FORMAT_LIF_BINARY64, model_bytes, size,
                       &explicit_model, NULL) == INF_OK, "explicit SNN selection");
    CHECK(InfLoadModel(INF_BACKEND_AUTO, INF_FORMAT_LIF_BINARY64, model_bytes, size,
                       &model, caps) == INF_OK, "automatic SNN selection");

    double level = 1, rates[3] = {0}, baseline[3];
    struct InfTensor in = {.data = &level, .capacity = sizeof(level)};
    struct InfTensor out = {.data = rates, .capacity = sizeof(rates)};
    CHECK(InfGetTensorInfo(model, INF_INPUT, &in.info) == INF_OK &&
          in.info.element == INF_ELEMENT_FP64 && in.info.dimensions[0] == 1 &&
          InfGetTensorInfo(model, INF_OUTPUT, &out.info) == INF_OK &&
          out.info.dimensions[0] == 3, "FP64 binding metadata");
    CHECK(InfCreateSession(model, &a, NULL) == INF_OK &&
          InfCreateSession(model, &b, NULL) == INF_OK, "two sessions sharing one model");
    CHECK(InfReleaseModel(model) == INF_OK, "sessions retain model");
    model = NULL;
    CHECK(InfExecute(a, &in, &out, NULL) == INF_UNSUPPORTED, "stateless operation rejected");

    struct InfSessionControl control = {.size = sizeof(control), .operation = INF_CONTROL_SAVE_LEARNING};
    CHECK(InfSessionControlA(b, &control) == INF_OK && control.used == sizeof(initial),
          "learned blob size query");
    control.bytes = initial;
    control.capacity = sizeof(initial);
    CHECK(InfSessionControlA(b, &control) == INF_OK, "initial learned blob");
    struct InfRequest request = {.size = sizeof(request), .ticks = 401, .input = &in, .output = &out};
    CHECK(InfRunRequestA(a, &request) == INF_INVALID && rates[0] == 0, "invalid request leaves output");
    request.ticks = 4;
    CHECK(InfRunRequestA(b, &request) == INF_OK && rates[2] > 0, "signed recurrent network executes");
    memcpy(baseline, rates, sizeof(rates));
    request.flags = INF_REQUEST_REWARD;
    request.reward = 1;
    request.learning_rate = 1;
    CHECK(InfRunRequestA(a, &request) == INF_OK && !memcmp(rates, baseline, sizeof(rates)),
          "same-seed trajectory and reward after advancement");
    request.ticks = 400;
    CHECK(InfRunRequestA(a, &request) == INF_OK, "adaptive advancement");
    control.bytes = learned;
    CHECK(InfSessionControlA(a, &control) == INF_OK &&
          memcmp(learned + 24, initial + 24, 8), "reward modifies learned coefficient");
    control.bytes = comparison;
    CHECK(InfSessionControlA(b, &control) == INF_OK &&
          !memcmp(comparison + 24, initial + 24, 8), "other session learning isolated");

    struct InfSessionControl reset = {.size = sizeof(reset), .operation = INF_CONTROL_RESET};
    CHECK(InfSessionControlA(a, &reset) == INF_OK, "reset");
    reset.operation = INF_CONTROL_RESET_KEEP_LEARNING;
    control.operation = INF_CONTROL_LOAD_LEARNING;
    control.bytes = learned;
    learned[8] ^= 1;
    CHECK(InfSessionControlA(a, &control) == INF_MALFORMED, "foreign model identity rejected");
    learned[8] ^= 1;
    CHECK(InfSessionControlA(a, &control) == INF_OK &&
          InfSessionControlA(a, &reset) == INF_OK, "learned import and temporal reset");
    control.operation = INF_CONTROL_SAVE_LEARNING;
    control.bytes = comparison;
    CHECK(InfSessionControlA(a, &control) == INF_OK &&
          !memcmp(comparison, learned, sizeof(learned)), "learned state survives reset");
    printf("baseline rates=%.9g %.9g %.9g\n", baseline[0], baseline[1], baseline[2]);
    puts("INFERENCE SNN COMPLETE");
    exit_code = 0;
done:
    if (b) InfReleaseSession(b);
    if (a) InfReleaseSession(a);
    if (explicit_model) InfReleaseModel(explicit_model);
    if (model) InfReleaseModel(model);
    if (InferenceBase) CloseLibrary(InferenceBase);
    return exit_code;
}
