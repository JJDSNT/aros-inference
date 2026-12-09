#ifndef VOICE_ENERGY_VAD_H
#define VOICE_ENERGY_VAD_H

#include "endpoint.h"

enum Event voice_energy_vad_step(struct VoiceEndpoint *state, const struct VoicePcm *pcm);

#endif
