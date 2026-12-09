#ifndef VOICE_PCM_H
#define VOICE_PCM_H

#include <stddef.h>
#include <stdint.h>

/* Owner-task replay contract. Samples are borrowed until the call returns. */
struct VoicePcm {
    const int16_t *samples; /* mono, host byte order */
    size_t count;
    uint32_t rate;
    uint32_t generation;   /* strictly increases on restart within a session */
    uint64_t first_sample; /* local to the generation */
};

#endif
