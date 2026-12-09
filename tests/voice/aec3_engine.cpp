#include "aec3_engine.h"

#include "modules/audio_processing/include/audio_processing.h"

#include <array>
#include <new>

struct VoiceAec3 {
    rtc::scoped_refptr<webrtc::AudioProcessing> engine;
    uint32_t generation = 0;
    uint64_t next_sample = 0;
    bool reset_required = false;
};

constexpr uint32_t rate = 16000;
constexpr size_t frame = 320;
constexpr size_t subframe = 160;

VoiceAec3 *voice_aec3_open()
{
    auto *state = new (std::nothrow) VoiceAec3;
    if (!state)
        return nullptr;
    state->engine = webrtc::AudioProcessingBuilder().Create();
    if (!state->engine) {
        delete state;
        return nullptr;
    }
    webrtc::AudioProcessing::Config config;
    config.echo_canceller.enabled = true;
    config.echo_canceller.mobile_mode = false;
    config.echo_canceller.enforce_high_pass_filtering = false;
    state->engine->ApplyConfig(config);
    return state;
}

void voice_aec3_close(VoiceAec3 *state)
{
    delete state;
}

static bool valid(const VoicePcm *block)
{
    return block && block->samples && block->rate == rate &&
        block->count == frame && block->generation &&
        block->first_sample <= UINT64_MAX - frame;
}

enum VoiceAecResult voice_aec3_step(VoiceAec3 *state, const VoicePcm *capture,
                                  const VoicePcm *render, int16_t *output)
{
    if (!state || !output || !valid(capture) || !valid(render) ||
        capture->generation != render->generation ||
        capture->first_sample != render->first_sample ||
        capture->generation < state->generation ||
        (capture->generation == state->generation && capture->first_sample < state->next_sample))
        return VOICE_AEC_INVALID;

    bool reset = state->reset_required ||
        (state->generation && (capture->generation != state->generation ||
                               capture->first_sample != state->next_sample));
    if (reset && state->engine->Initialize() != 0)
        return VOICE_AEC_INVALID;

    const webrtc::StreamConfig format(rate, 1);
    std::array<int16_t, subframe> reverse_output{};
    for (size_t offset = 0; offset < frame; offset += subframe) {
        if (state->engine->ProcessReverseStream(render->samples + offset, format, format,
                                                reverse_output.data()) != 0 ||
            state->engine->set_stream_delay_ms(0) != 0 ||
            state->engine->ProcessStream(capture->samples + offset, format, format,
                                         output + offset) != 0) {
            state->reset_required = true;
            return VOICE_AEC_INVALID;
        }
    }
    state->generation = capture->generation;
    state->next_sample = capture->first_sample + frame;
    state->reset_required = false;
    return reset ? VOICE_AEC_RESET : VOICE_AEC_OK;
}
