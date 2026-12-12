#ifndef AHI_PCM_INPUT_H
#define AHI_PCM_INPUT_H

#include "pcm.h"

/* Consumer: zero continues, positive fails, negative completes normally.
 * Return 6 for Ctrl-C after capture has been closed. */
int ahi_pcm_run(unsigned rate, unsigned seconds, int inject_gap,
                int (*consume)(void *, const struct VoicePcm *), void *user);

#endif
