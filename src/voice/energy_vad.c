#include "energy_vad.h"

enum Event voice_energy_vad_step(struct VoiceEndpoint *state, const struct VoicePcm *pcm)
{
    enum Event event = voice_endpoint_block(state, pcm);
    if (event != NO_EVENT)
        return event;

    uint64_t energy = 0;
    for (size_t i = 0; i < pcm->count; ++i) {
        int64_t sample = pcm->samples[i];
        energy += (uint64_t)(sample * sample);
    }
    return voice_endpoint_decide(state, energy >= UINT64_C(500) * 500 * VOICE_VAD_FRAME);
}
