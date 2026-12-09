#ifndef VOICE_MFCC_H
#define VOICE_MFCC_H

#include <stdint.h>

enum { VOICE_MFCC_SAMPLES = 44100, VOICE_MFCC_FEATURES = 490 };

/* The fixed 44.1 kHz, one-second frontend from the reference manifests. */
int voice_mfcc_44100(const int16_t samples[VOICE_MFCC_SAMPLES],
                     float features[VOICE_MFCC_FEATURES]);

#endif
