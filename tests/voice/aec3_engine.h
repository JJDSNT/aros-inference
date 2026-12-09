#ifndef VOICE_TEST_AEC3_ENGINE_H
#define VOICE_TEST_AEC3_ENGINE_H

#include "aec.h"

#ifdef __cplusplus
extern "C" {
#endif

struct VoiceAec3;
struct VoiceAec3 *voice_aec3_open(void);
void voice_aec3_close(struct VoiceAec3 *engine);
enum VoiceAecResult voice_aec3_step(struct VoiceAec3 *engine,
                                  const struct VoicePcm *capture,
                                  const struct VoicePcm *render, int16_t *output);

#ifdef __cplusplus
}
#endif

#endif
