#include "endpoint.h"

enum Event voice_endpoint_block(struct VoiceEndpoint *state, const struct VoicePcm *pcm)
{
    if (!pcm->samples || pcm->rate != VOICE_VAD_RATE || pcm->count != VOICE_VAD_FRAME ||
        !pcm->generation || pcm->first_sample > UINT64_MAX - VOICE_VAD_FRAME)
        return INVALID;
    if (pcm->generation < state->generation ||
        (pcm->generation == state->generation && pcm->first_sample < state->next_sample))
        return INVALID;

    int gap = state->generation &&
        (pcm->generation != state->generation || pcm->first_sample != state->next_sample);
    if (gap) {
        state->active = 0;
        state->quiet_frames = 0;
    }
    state->generation = pcm->generation;
    state->next_sample = pcm->first_sample + VOICE_VAD_FRAME;

    return gap ? GAP : NO_EVENT;
}

enum Event voice_endpoint_decide(struct VoiceEndpoint *state, int speech)
{
    if (speech) {
        state->quiet_frames = 0;
        if (!state->active) {
            state->active = 1;
            return ONSET;
        }
    } else if (state->active && ++state->quiet_frames == 8) {
        state->active = 0;
        state->quiet_frames = 0;
        return END;
    }
    return NO_EVENT;
}
