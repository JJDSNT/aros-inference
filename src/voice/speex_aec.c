#include "speex_aec.h"

#include <speex/speex_echo.h>
#include <stdlib.h>

struct VoiceSpeexAec {
    SpeexEchoState *filter;
    uint32_t generation;
    uint64_t next_sample;
};

struct VoiceSpeexAec *voice_speex_aec_open(void)
{
    enum { FILTER_SAMPLES = 2048 };
    struct VoiceSpeexAec *aec = calloc(1, sizeof(*aec));
    if (!aec)
        return NULL;

    aec->filter = speex_echo_state_init(VOICE_AEC_FRAME, FILTER_SAMPLES);
    int rate = VOICE_AEC_RATE;
    if (!aec->filter || speex_echo_ctl(aec->filter, SPEEX_ECHO_SET_SAMPLING_RATE, &rate)) {
        voice_speex_aec_close(aec);
        return NULL;
    }
    return aec;
}

void voice_speex_aec_close(struct VoiceSpeexAec *aec)
{
    if (aec) {
        if (aec->filter)
            speex_echo_state_destroy(aec->filter);
        free(aec);
    }
}

static int valid_block(const struct VoicePcm *block)
{
    return block && block->samples && block->count == VOICE_AEC_FRAME &&
        block->rate == VOICE_AEC_RATE && block->generation &&
        block->first_sample <= UINT64_MAX - VOICE_AEC_FRAME;
}

enum VoiceAecResult voice_speex_aec_step(
    struct VoiceSpeexAec *aec, const struct VoicePcm *capture,
    const struct VoicePcm *render, int16_t output[VOICE_AEC_FRAME])
{
    if (!aec || !output || !valid_block(capture) || !valid_block(render) ||
        capture->generation != render->generation ||
        capture->first_sample != render->first_sample ||
        capture->generation < aec->generation ||
        (capture->generation == aec->generation && capture->first_sample < aec->next_sample))
        return VOICE_AEC_INVALID;

    int gap = aec->generation && (capture->generation != aec->generation ||
                                  capture->first_sample != aec->next_sample);
    if (gap)
        speex_echo_state_reset(aec->filter);
    speex_echo_cancellation(aec->filter, capture->samples, render->samples, output);
    aec->generation = capture->generation;
    aec->next_sample = capture->first_sample + VOICE_AEC_FRAME;
    return gap ? VOICE_AEC_RESET : VOICE_AEC_OK;
}
