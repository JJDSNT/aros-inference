#include "backend.h"
#include "ort_bound_run.h"

#include <stdint.h>
#include <stdlib.h>

struct OrtModel {
    const OrtApi *api;
    OrtEnv *environment;
    OrtSession *session;
};

static int failed(const OrtApi *api, OrtStatus *status)
{
    if (!status)
        return 0;
    api->ReleaseStatus(status);
    return 1;
}

void inf_ort_release(void *data)
{
    struct OrtModel *model = data;
    if (!model)
        return;
    if (model->session)
        model->api->ReleaseSession(model->session);
    if (model->environment)
        model->api->ReleaseEnv(model->environment);
    free(model);
}

LONG inf_ort_load(CONST_STRPTR path, void **result)
{
    const OrtApi *api = OrtGetApiBase()->GetApi(ORT_API_VERSION);
    if (!api)
        return INF_UNSUPPORTED;
    struct OrtModel *model = calloc(1, sizeof(*model));
    if (!model)
        return INF_NO_MEMORY;
    model->api = api;
    OrtSessionOptions *options = NULL;
    LONG status = INF_EXECUTION_FAILED;
    if (failed(api, api->CreateEnv(ORT_LOGGING_LEVEL_WARNING, "inference", &model->environment)) ||
        failed(api, api->CreateSessionOptions(&options)) ||
        failed(api, api->SetIntraOpNumThreads(options, 1)) ||
        failed(api, api->SetInterOpNumThreads(options, 1)) ||
        failed(api, api->DisableCpuMemArena(options)) ||
        failed(api, api->DisableMemPattern(options)))
        goto done;
    if (failed(api, api->CreateSession(model->environment, (const char *)path, options, &model->session))) {
        status = INF_MALFORMED;
        goto done;
    }
    status = INF_OK;
    *result = model;
done:
    if (options)
        api->ReleaseSessionOptions(options);
    if (status != INF_OK)
        inf_ort_release(model);
    return status;
}

static int bind(const struct InfNamedTensor *binding, struct OrtProbeTensor *out, int input)
{
    const struct InfTensor *tensor = &binding->tensor;
    ULONG width;
    switch (tensor->info.element) {
    case INF_ELEMENT_FP32: out->type = ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT; width = 4; break;
    case INF_ELEMENT_INT64: out->type = ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64; width = 8; break;
    default: return 0;
    }
    if (!binding->name || !*binding->name || !tensor->data ||
        (uintptr_t)tensor->data % width || tensor->info.layout != INF_LAYOUT_CONTIGUOUS ||
        tensor->info.rank > 4 || !tensor->capacity ||
        tensor->capacity > UINTPTR_MAX - (uintptr_t)tensor->data)
        return 0;
    out->name = (const char *)binding->name;
    out->data = tensor->data;
    out->capacity = tensor->capacity;
    if (!input) {
        out->rank = 4;
        return 1;
    }
    out->rank = tensor->info.rank;
    ULONG bytes = width;
    for (size_t i = 0; i < out->rank; ++i) {
        ULONG dimension = tensor->info.dimensions[i];
        if (!dimension || dimension > ((ULONG)~0) / bytes)
            return 0;
        bytes *= dimension;
        out->dimensions[i] = dimension;
    }
    return bytes == tensor->info.bytes && bytes <= tensor->capacity;
}

static int overlaps(const struct OrtProbeTensor *a, const void *other, size_t bytes)
{
    uintptr_t left = (uintptr_t)a->data, right = (uintptr_t)other;
    return left < right + bytes && right < left + a->capacity;
}

LONG inf_ort_run(void *data, const struct InfTensorRequest *request)
{
    struct OrtModel *model = data;
    struct OrtProbeTensor in[INF_NAMED_BINDINGS_MAX] = {0};
    struct OrtProbeTensor out[INF_NAMED_BINDINGS_MAX] = {0};
    if (!request->inputs || !request->outputs || !request->input_count || !request->output_count ||
        request->input_count > INF_NAMED_BINDINGS_MAX || request->output_count > INF_NAMED_BINDINGS_MAX)
        return INF_INVALID;
    for (ULONG i = 0; i < request->input_count; ++i)
        if (!bind(&request->inputs[i], &in[i], 1))
            return INF_INVALID;
    for (ULONG i = 0; i < request->output_count; ++i) {
        if (!bind(&request->outputs[i], &out[i], 0) ||
            overlaps(&out[i], request, sizeof(*request)) ||
            overlaps(&out[i], request->inputs, request->input_count * sizeof(*request->inputs)) ||
            overlaps(&out[i], request->outputs, request->output_count * sizeof(*request->outputs)))
            return INF_INVALID;
        for (ULONG j = 0; j < request->input_count; ++j)
            if (overlaps(&out[i], in[j].data, in[j].capacity))
                return INF_INVALID;
        for (ULONG j = 0; j < i; ++j)
            if (overlaps(&out[i], out[j].data, out[j].capacity))
                return INF_INVALID;
    }
    if (ort_probe_run(model->api, model->session, in, request->input_count, out, request->output_count))
        return INF_EXECUTION_FAILED;
    for (ULONG i = 0; i < request->output_count; ++i) {
        struct InfTensorInfo *info = &request->outputs[i].tensor.info;
        info->rank = out[i].rank;
        info->bytes = out[i].used;
        info->alignment = info->element == INF_ELEMENT_INT64 ? 8 : 4;
        for (size_t d = 0; d < 4; ++d)
            info->dimensions[d] = d < out[i].rank ? out[i].dimensions[d] : 0;
    }
    return INF_OK;
}
