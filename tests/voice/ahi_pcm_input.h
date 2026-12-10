#ifndef AHI_PCM_INPUT_H
#define AHI_PCM_INPUT_H

#include "pcm.h"

int ahi_pcm_run(unsigned rate, unsigned seconds, int inject_gap,
                int (*consume)(void *, const struct VoicePcm *), void *user);

#endif
