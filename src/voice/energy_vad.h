#ifndef VOICE_ENERGY_VAD_H
#define VOICE_ENERGY_VAD_H

#include "pcm.h"

enum { VOICE_VAD_RATE = 16000, VOICE_VAD_FRAME = 320 };

struct EnergyVad {
    uint32_t generation;
    uint64_t next_sample;
    unsigned quiet_frames;
    int active;
};

enum Event { INVALID = -1, NO_EVENT, ONSET, END, GAP };

enum Event voice_energy_vad_step(struct EnergyVad *vad, const struct VoicePcm *pcm);

#endif
