#ifndef VOICE_ENDPOINT_H
#define VOICE_ENDPOINT_H

#include "pcm.h"

enum { VOICE_VAD_RATE = 16000, VOICE_VAD_FRAME = 320 };
enum Event { INVALID = -1, NO_EVENT, ONSET, END, GAP };

struct VoiceEndpoint {
    uint32_t generation;
    uint64_t next_sample;
    unsigned quiet_frames;
    int active;
};

/* Call decide only after block accepts the contiguous frame. A gap ends the
 * prior state and asks the caller to reset its classifier and skip the frame. */
enum Event voice_endpoint_block(struct VoiceEndpoint *state, const struct VoicePcm *pcm);
enum Event voice_endpoint_decide(struct VoiceEndpoint *state, int speech);

#endif
