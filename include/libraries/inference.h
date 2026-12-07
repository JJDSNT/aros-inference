#ifndef LIBRARIES_INFERENCE_H
#define LIBRARIES_INFERENCE_H

#include <exec/types.h>

#define INF_EXPERIMENTAL_VERSION 1
#define INF_BACKEND_NCNN_CPU 1
#define INF_FORMAT_MNIST12_FP32 1
#define INF_ELEMENT_FP32 1
#define INF_LAYOUT_NCHW 1
#define INF_LAYOUT_NC 2
#define INF_INPUT 0
#define INF_OUTPUT 1

#define INF_OK 0
#define INF_INVALID 1
#define INF_UNSUPPORTED 2
#define INF_MALFORMED 3
#define INF_NO_MEMORY 4
#define INF_BUSY 5
#define INF_EXECUTION_FAILED 6

struct InfModel;
struct InfSession;

struct InfTensorInfo {
    ULONG element;
    ULONG layout;
    ULONG rank;
    ULONG dimensions[4];
    ULONG bytes;
    ULONG alignment;
};

struct InfTensor {
    struct InfTensorInfo info;
    APTR data;
    ULONG capacity;
};

#endif
