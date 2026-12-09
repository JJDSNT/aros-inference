/* Non-voice graph exercises shape derivation and planar channel alignment. */
#include <proto/exec.h>
#include <proto/inference.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { printf("IFG1 control failure line %d\n", __LINE__); return 20; } } while (0)

int main(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    CHECK(InferenceBase);
    /* Native x86_64 little-endian artifact, two planes with a 15-element stride. */
    uint32_t artifact[] = {
        UINT32_C(0x31474649), 5, 3, 2, 1,
        2, 0, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0
    };
    struct InfModel *model = NULL;
    CHECK(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_NCNN_FIXED_FP32,
                       artifact, sizeof(artifact), &model, NULL) == INF_MALFORMED && !model);
    artifact[1] = 0;
    CHECK(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_NCNN_FIXED_FP32,
                       artifact, sizeof(artifact) - 4, &model, NULL) == INF_MALFORMED && !model);
    artifact[1] = 5;
    CHECK(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_NCNN_FIXED_FP32,
                       artifact, sizeof(artifact) - 4, &model, NULL) == INF_OK);
    float input_values[30], output_values[4] = {0};
    for (unsigned i = 0; i < 15; ++i) {
        input_values[i] = (float)i;
        input_values[15 + i] = (float)(100 + i);
    }
    struct InfTensor input = {.data = input_values, .capacity = sizeof(input_values)};
    struct InfTensor output = {.data = output_values, .capacity = sizeof(output_values)};
    CHECK(InfGetTensorInfo(model, INF_INPUT, &input.info) == INF_OK);
    CHECK(InfGetTensorInfo(model, INF_OUTPUT, &output.info) == INF_OK);
    CHECK(output.info.layout == INF_LAYOUT_NCHW && output.info.rank == 4 &&
          output.info.dimensions[0] == 1 && output.info.dimensions[1] == 2 &&
          output.info.dimensions[2] == 1 && output.info.dimensions[3] == 2);
    struct InfSession *session = NULL;
    CHECK(InfCreateSession(model, &session, NULL) == INF_OK);
    CHECK(InfReleaseModel(model) == INF_OK);
    CHECK(InfExecute(session, &input, &output, NULL) == INF_OK);
    static const float expected[] = {3, 5, 103, 105};
    CHECK(!memcmp(output_values, expected, sizeof(expected)));
    input_values[0] = 257;
    CHECK(InfExecute(session, &input, &output, NULL) == INF_INVALID);
    CHECK(!memcmp(output_values, expected, sizeof(expected)));
    CHECK(InfReleaseSession(session) == INF_OK);
    CloseLibrary(InferenceBase);
    puts("IFG1 non-voice spatial control passed: 3 5 103 105");
    return 0;
}
