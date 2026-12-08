#ifndef INFERENCE_SNN_ARTIFACT_H
#define INFERENCE_SNN_ARTIFACT_H
#include "lif.h"

#ifdef __cplusplus
extern "C" {
#endif
enum LifStatus lif_parse_model(const uint8_t *, size_t, struct LifModel **);
void lif_free_model(struct LifModel *);
#ifdef __cplusplus
}
#endif
#endif
