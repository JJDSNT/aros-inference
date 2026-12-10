#ifndef AHI_VAD_INPUT_H
#define AHI_VAD_INPUT_H

#include "endpoint.h"

int ahi_vad_run(unsigned seconds, int inject_gap,
                int (*consume)(void *, const struct VoicePcm *), void *user);

#endif
