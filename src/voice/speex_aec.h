#ifndef VOICE_SPEEX_AEC_H
#define VOICE_SPEEX_AEC_H

#include "pcm.h"

enum { VOICE_AEC_RATE = 16000, VOICE_AEC_FRAME = 320 };

struct VoiceSpeexAec;

enum VoiceAecResult {
    VOICE_AEC_INVALID = -1,
    VOICE_AEC_OK,
    VOICE_AEC_RESET
};

struct VoiceSpeexAec *voice_speex_aec_open(void);
void voice_speex_aec_close(struct VoiceSpeexAec *aec);

/* Paired replay uses one clock and generation for both inputs. On a gap,
 * reset the filter and process the new block, returning VOICE_AEC_RESET.
 * The caller supplies VOICE_AEC_FRAME output samples, disjoint from inputs.
 */
enum VoiceAecResult voice_speex_aec_step(
    struct VoiceSpeexAec *aec, const struct VoicePcm *capture,
    const struct VoicePcm *render, int16_t output[VOICE_AEC_FRAME]);

#endif
