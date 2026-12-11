#ifndef INF_ORT_BACKEND_H
#define INF_ORT_BACKEND_H

#include <libraries/inference.h>

#ifdef __cplusplus
extern "C" {
#endif
LONG inf_ort_load(CONST_STRPTR path, void **result);
void inf_ort_release(void *data);
LONG inf_ort_run(void *data, const struct InfTensorRequest *request);
#ifdef __cplusplus
}
#endif
#endif
