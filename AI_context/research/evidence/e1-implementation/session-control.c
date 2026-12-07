#include <stdio.h>
#include <string.h>
#include <proto/exec.h>
#include <proto/inference.h>

#define REQUIRE(condition) do { if (!(condition)) return 20; } while (0)

static unsigned char weights[23988];
static float zeros[784], ramp[784], first[10], second[10], again[10];

int main(void)
{
    FILE *file = fopen("SYS:mnist.bin", "rb");
    REQUIRE(file);
    REQUIRE(fread(weights, 1, sizeof(weights), file) == sizeof(weights));
    fclose(file);
    struct Library *InferenceBase = OpenLibrary("inference.library", INF_EXPERIMENTAL_VERSION);
    REQUIRE(InferenceBase);
    for (unsigned i = 0; i < 784; ++i)
        ramp[i] = (float)(i % 17) / 16.0f;

    for (unsigned i = 0; i < 4; ++i) {
        IPTR before = AvailMem(0);
        struct InfModel *model = NULL;
        struct InfSession *a = NULL, *b = NULL;
        struct InfTensor input = {.data = zeros, .capacity = sizeof(zeros)};
        struct InfTensor output = {.data = first, .capacity = sizeof(first)};
        REQUIRE(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_MNIST12_FP32, weights,
                             sizeof(weights), &model, NULL) == INF_OK);
        REQUIRE(InfGetTensorInfo(model, INF_INPUT, &input.info) == INF_OK);
        REQUIRE(InfGetTensorInfo(model, INF_OUTPUT, &output.info) == INF_OK);
        REQUIRE(InfCreateSession(model, &a, NULL) == INF_OK);
        REQUIRE(InfCreateSession(model, &b, NULL) == INF_OK);
        REQUIRE(InfReleaseModel(model) == INF_OK);
        REQUIRE(InfExecute(a, &input, &output, NULL) == INF_OK);
        input.data = ramp;
        output.data = second;
        REQUIRE(InfExecute(b, &input, &output, NULL) == INF_OK);
        REQUIRE(memcmp(first, second, sizeof(first)) != 0);
        REQUIRE(InfReleaseSession(b) == INF_OK);
        input.data = zeros;
        output.data = again;
        REQUIRE(InfExecute(a, &input, &output, NULL) == INF_OK);
        REQUIRE(memcmp(first, again, sizeof(first)) == 0);
        REQUIRE(InfReleaseSession(a) == INF_OK);
        printf("shared-model cycle=%u separate-results=PASS retained=%ld\n",
               i, (long)(before - AvailMem(0)));
    }
    RemLibrary(InferenceBase);
    CloseLibrary(InferenceBase);
    return 0;
}
