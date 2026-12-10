/* WebRTC GMM VAD probe with a shared endpoint path for replay and AHI. */
#include "common_audio/vad/include/webrtc_vad.h"
#include "endpoint.h"
#ifdef __AROS__
#include "ahi_pcm_input.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Probe {
    VadInst *vad;
    struct VoiceEndpoint endpoint;
    unsigned frames, speech, silent_preroll_hits, onsets, ends, gaps;
};

static int consume(void *user, const struct VoicePcm *pcm)
{
    struct Probe *probe = user;
    enum Event event = voice_endpoint_block(&probe->endpoint, pcm);
    if (event == INVALID)
        return 1;
    unsigned frame = probe->frames++;
    if (event == GAP) {
        ++probe->gaps;
        printf("gap frame=%u first_sample=%llu\n", frame, (unsigned long long)pcm->first_sample);
        return WebRtcVad_Init(probe->vad) || WebRtcVad_set_mode(probe->vad, 1);
    }
    int decision = WebRtcVad_Process(probe->vad, pcm->rate, pcm->samples, pcm->count);
    if (decision < 0)
        return 1;
    if (decision) {
        ++probe->speech;
        if (frame < 25)
            ++probe->silent_preroll_hits;
    }
    event = voice_endpoint_decide(&probe->endpoint, decision);
    if (event == ONSET || event == END) {
        probe->onsets += event == ONSET;
        probe->ends += event == END;
        printf("%s frame=%u\n", event == ONSET ? "onset" : "end", frame);
    }
    return 0;
}

static int replay(const char *path, int inject_gap, struct Probe *probe)
{
    FILE *input = fopen(path, "rb");
    if (!input)
        return 1;
    int16_t samples[VOICE_VAD_FRAME];
    struct VoicePcm pcm = {samples, VOICE_VAD_FRAME, VOICE_VAD_RATE, 1, 0};
    int status = 0;
    size_t count;
    while ((count = fread(samples, 1, sizeof(samples), input)) == sizeof(samples)) {
        if (inject_gap && probe->frames == 60)
            ++pcm.generation;
        if (consume(probe, &pcm)) {
            status = 1;
            break;
        }
        pcm.first_sample += VOICE_VAD_FRAME;
    }
    status |= count != 0 || ferror(input) || !probe->frames || probe->silent_preroll_hits;
    fclose(input);
    return status;
}

int main(int argc, char **argv)
{
    int inject_gap = argc >= 3 && strcmp(argv[argc - 1], "--gap") == 0;
#ifdef __AROS__
    int live = argc >= 3 && strcmp(argv[1], "--ahi") == 0;
    if (live && argc != 3 + inject_gap)
        return 2;
#else
    int live = 0;
#endif
    if (!live && argc != 2 + inject_gap)
        return 2;

    struct Probe probe = {.vad = WebRtcVad_Create()};
    if (!probe.vad)
        return 1;
    int status = WebRtcVad_Init(probe.vad) || WebRtcVad_set_mode(probe.vad, 1);
    if (!status) {
#ifdef __AROS__
        if (live) {
            char *end;
            unsigned long seconds = strtoul(argv[2], &end, 10);
            status = *end || !seconds || seconds > 300 ? 2 :
                     ahi_pcm_run(VOICE_VAD_RATE, seconds, inject_gap, consume, &probe);
        } else
#endif
            status = replay(argv[1], inject_gap, &probe);
    }
    printf("frames=%u activity=%u silent_preroll_hits=%u onsets=%u ends=%u gaps=%u\n",
           probe.frames, probe.speech, probe.silent_preroll_hits,
           probe.onsets, probe.ends, probe.gaps);
    WebRtcVad_Free(probe.vad);
    return status;
}
