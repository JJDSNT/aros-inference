#ifndef ORT_BOUND_RUN_H
#define ORT_BOUND_RUN_H

#include <onnxruntime_c_api.h>

enum { ort_probe_rank = 8, ort_probe_bindings = 8 };

struct OrtProbeTensor {
    const char *name;
    ONNXTensorElementDataType type;
    size_t rank;
    int64_t dimensions[ort_probe_rank];
    void *data;
    size_t capacity;
    size_t used;
};

/* Host backend experiment. Output descriptors and bytes are committed
 * together, after the runtime results all fit the caller's bindings. */
int ort_probe_run(const OrtApi *api, OrtSession *session,
                  struct OrtProbeTensor *inputs, size_t input_count,
                  struct OrtProbeTensor *outputs, size_t output_count);

#endif
