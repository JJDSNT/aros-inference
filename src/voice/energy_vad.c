#include "energy_vad.h"

/* Fixed-window host control, with independent continuity and hangover state. */
enum Event voice_energy_vad_step(struct EnergyVad *vad, const struct VoicePcm *pcm)
{
    if (!pcm->samples || pcm->rate != VOICE_VAD_RATE || pcm->count != VOICE_VAD_FRAME ||
        !pcm->generation || pcm->first_sample > UINT64_MAX - VOICE_VAD_FRAME)
        return INVALID;
    if (pcm->generation < vad->generation ||
        (pcm->generation == vad->generation && pcm->first_sample < vad->next_sample))
        return INVALID;

    int gap = vad->generation &&
        (pcm->generation != vad->generation || pcm->first_sample != vad->next_sample);
    if (gap) {
        vad->active = 0;
        vad->quiet_frames = 0;
    }
    vad->generation = pcm->generation;
    vad->next_sample = pcm->first_sample + VOICE_VAD_FRAME;

    /* Suppress decisions on the discontinuous block itself. */
    if (gap)
        return GAP;

    uint64_t energy = 0;
    for (size_t i = 0; i < pcm->count; ++i) {
        int64_t sample = pcm->samples[i];
        energy += (uint64_t)(sample * sample);
    }
    if (energy >= UINT64_C(500) * 500 * VOICE_VAD_FRAME) {
        vad->quiet_frames = 0;
        if (!vad->active) {
            vad->active = 1;
            return ONSET;
        }
    } else if (vad->active && ++vad->quiet_frames == 8) {
        vad->active = 0;
        vad->quiet_frames = 0;
        return END;
    }
    return NO_EVENT;
}
