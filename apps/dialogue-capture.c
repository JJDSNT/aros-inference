/* Bounded turn capture with the shared PCM and WebRTC endpoint contracts. */
#include "ahi_pcm_input.h"
#include "common_audio/vad/include/webrtc_vad.h"
#include "endpoint.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

enum { max_samples = 12 * VOICE_VAD_RATE, preroll = 5 * VOICE_VAD_FRAME };
static int16_t audio[max_samples];

struct Capture {
    VadInst *vad;
    struct VoiceEndpoint endpoint;
    unsigned used;
    int complete;
    double last_speech, speech_end;
};

static double seconds(void)
{
    struct timespec now;
    return clock_gettime(CLOCK_MONOTONIC, &now) ? -1 : now.tv_sec + now.tv_nsec * 1e-9;
}

static int consume(void *context, const struct VoicePcm *pcm)
{
    struct Capture *capture = context;
    enum Event event = voice_endpoint_block(&capture->endpoint, pcm);
    if (event == INVALID)
        return 1;
    if (event == GAP) {
        capture->used = 0;
        puts("capture_gap=discarded");
        return WebRtcVad_Init(capture->vad) || WebRtcVad_set_mode(capture->vad, 1);
    }
    int speech = WebRtcVad_Process(capture->vad, pcm->rate, pcm->samples, pcm->count);
    if (speech < 0 || capture->used + pcm->count > max_samples)
        return 1;
    if (speech)
        capture->last_speech = seconds();
    event = voice_endpoint_decide(&capture->endpoint, speech);
    memcpy(audio + capture->used, pcm->samples, pcm->count * sizeof(*audio));
    capture->used += pcm->count;
    if (event == END) {
        capture->complete = 1;
        double endpoint = seconds();
        printf("vad_endpoint=%.6f vad_hangover_seconds=%.6f sample=%llu\n",
               endpoint, endpoint - capture->last_speech,
               (unsigned long long)capture->endpoint.next_sample);
        fflush(stdout);
        capture->speech_end = capture->last_speech;
        return -1; /* Completed turn, stop and close the capture. */
    }
    if (!capture->endpoint.active && capture->used > preroll) {
        memmove(audio, audio + pcm->count, preroll * sizeof(*audio));
        capture->used = preroll;
    }
    return 0;
}

static int replay(const char *path, struct Capture *capture)
{
    FILE *input = fopen(path, "rb");
    if (!input)
        return 1;
    int16_t frame[VOICE_VAD_FRAME];
    struct VoicePcm pcm = {frame, VOICE_VAD_FRAME, VOICE_VAD_RATE, 1, 0};
    int status = 0;
    size_t size;
    while ((size = fread(frame, 1, sizeof(frame), input)) == sizeof(frame)) {
        status = consume(capture, &pcm);
        if (status)
            break;
        pcm.first_sample += VOICE_VAD_FRAME;
    }
    status = status > 0 || ferror(input) || (!capture->complete && size != 0);
    fclose(input);
    return status;
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 3)
        return 20;
    remove(argv[1]);
    char stale[256];
    if (snprintf(stale, sizeof(stale), "%s.endpoint", argv[1]) < (int)sizeof(stale))
        remove(stale);
    struct Capture capture = {.vad = WebRtcVad_Create()};
    if (!capture.vad)
        return 20;
    int status = WebRtcVad_Init(capture.vad) || WebRtcVad_set_mode(capture.vad, 1);
    if (!status)
        status = argc == 3 ? replay(argv[2], &capture)
                          : ahi_pcm_run(VOICE_VAD_RATE, 12, 0, consume, &capture);
    WebRtcVad_Free(capture.vad);
    /* 6: stopped by Ctrl-C, reported by the AHI input with a clean stop. */
    if (status)
        return status == 6 ? 6 : 20;
    puts("capture_closed=pass");
    if (!capture.complete) {
        puts("capture=no_utterance");
        return 5;
    }
    FILE *output = fopen(argv[1], "wb");
    if (!output)
        return 20;
    int ok = fwrite(audio, sizeof(*audio), capture.used, output) == capture.used;
    ok = fclose(output) == 0 && ok;
    /* The end of speech on the monotonic clock, for the caller's latency
       record: OUTPUT.endpoint holds "speech_end=SECONDS". */
    char path[256];
    int length = snprintf(path, sizeof(path), "%s.endpoint", argv[1]);
    FILE *endpoint = length > 0 && length < (int)sizeof(path) ? fopen(path, "w") : NULL;
    if (endpoint) {
        fprintf(endpoint, "speech_end=%.6f\n", capture.speech_end);
        fclose(endpoint);
    }
    return ok ? 0 : 20;
}
