#include "ort_bound_run.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failure(const OrtApi *api, OrtStatus *status)
{
    if (!status)
        return 0;
    fprintf(stderr, "%s\n", api->GetErrorMessage(status));
    api->ReleaseStatus(status);
    return 1;
}

static int extent(struct OrtProbeTensor *tensor)
{
    size_t bytes;
    switch (tensor->type) {
    case ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT:
    case ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32:
        bytes = 4;
        break;
    case ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64:
        bytes = 8;
        break;
    case ONNX_TENSOR_ELEMENT_DATA_TYPE_UINT8:
    case ONNX_TENSOR_ELEMENT_DATA_TYPE_INT8:
        bytes = 1;
        break;
    default:
        return 0;
    }
    if (tensor->rank > ort_probe_rank || !tensor->data || !tensor->name)
        return 0;
    for (size_t i = 0; i < tensor->rank; ++i) {
        if (tensor->dimensions[i] <= 0 || (uint64_t)tensor->dimensions[i] > SIZE_MAX / bytes)
            return 0;
        bytes *= (size_t)tensor->dimensions[i];
    }
    if (bytes > tensor->capacity)
        return 0;
    tensor->used = bytes;
    return 1;
}

int ort_probe_run(const OrtApi *api, OrtSession *session,
                  struct OrtProbeTensor *inputs, size_t input_count,
                  struct OrtProbeTensor *outputs, size_t output_count)
{
    if (!input_count || !output_count ||
        input_count > ort_probe_bindings || output_count > ort_probe_bindings)
        return 1;
    OrtMemoryInfo *memory = NULL;
    OrtValue *in[ort_probe_bindings] = {0}, *out[ort_probe_bindings] = {0};
    const char *in_names[ort_probe_bindings], *out_names[ort_probe_bindings];
    struct OrtProbeTensor descriptors[ort_probe_bindings];
    void *result_data[ort_probe_bindings];
    int bad = 1;
    if (failure(api, api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &memory)))
        goto done;
    for (size_t i = 0; i < input_count; ++i) {
        struct OrtProbeTensor input = inputs[i];
        if (!extent(&input) ||
            failure(api, api->CreateTensorWithDataAsOrtValue(memory, input.data, input.used,
                        input.dimensions, input.rank, input.type, &in[i])))
            goto done;
        in_names[i] = input.name;
    }
    for (size_t i = 0; i < output_count; ++i) {
        if (!outputs[i].name || !outputs[i].data)
            goto done;
        out_names[i] = outputs[i].name;
    }
    if (failure(api, api->Run(session, NULL, in_names, (const OrtValue *const *)in,
                              input_count, out_names, output_count, out)))
        goto done;
    for (size_t i = 0; i < output_count; ++i) {
        struct OrtProbeTensor *desc = &descriptors[i];
        *desc = outputs[i];
        OrtTensorTypeAndShapeInfo *shape = NULL;
        ONNXTensorElementDataType type;
        int invalid = failure(api, api->GetTensorTypeAndShape(out[i], &shape)) ||
            failure(api, api->GetTensorElementType(shape, &type)) || type != desc->type ||
            failure(api, api->GetDimensionsCount(shape, &desc->rank)) || desc->rank > (outputs[i].rank ? outputs[i].rank : ort_probe_rank) ||
            failure(api, api->GetDimensions(shape, desc->dimensions, desc->rank));
        if (shape)
            api->ReleaseTensorTypeAndShapeInfo(shape);
        if (invalid || !extent(desc) ||
            failure(api, api->GetTensorMutableData(out[i], &result_data[i])))
            goto done;
    }
    for (size_t i = 0; i < output_count; ++i) {
        memcpy(outputs[i].data, result_data[i], descriptors[i].used);
        outputs[i] = descriptors[i];
    }
    bad = 0;
done:
    for (size_t i = 0; i < input_count; ++i)
        if (in[i])
            api->ReleaseValue(in[i]);
    for (size_t i = 0; i < output_count; ++i)
        if (out[i])
            api->ReleaseValue(out[i]);
    if (memory)
        api->ReleaseMemoryInfo(memory);
    return bad;
}
