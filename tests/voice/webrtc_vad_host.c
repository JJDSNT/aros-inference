/* WebRTC GMM VAD host probe, independent of the AEC3/APM pipeline. */
#include "common_audio/vad/include/webrtc_vad.h"
#include "endpoint.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    int inject_gap = argc == 3 && strcmp(argv[2], "--gap") == 0;
    if (argc != 2 && !inject_gap)
        return 2;
    FILE *input = fopen(argv[1], "rb");
    VadInst *vad = WebRtcVad_Create();
    int status = 1;
    if (input && vad && !WebRtcVad_Init(vad) && !WebRtcVad_set_mode(vad, 1)) {
        int16_t samples[VOICE_VAD_FRAME];
        struct VoiceEndpoint endpoint = {0};
        struct VoicePcm pcm = {samples, VOICE_VAD_FRAME, VOICE_VAD_RATE, 1, 0};
        unsigned frames = 0, speech = 0, silent_preroll_hits = 0;
        size_t count;
        while ((count = fread(samples, 1, sizeof(samples), input)) == sizeof(samples)) {
            if (inject_gap && frames == 60)
                ++pcm.generation;
            enum Event event = voice_endpoint_block(&endpoint, &pcm);
            if (event == GAP) {
                if (WebRtcVad_Init(vad) || WebRtcVad_set_mode(vad, 1))
                    break;
                printf("gap frame=%u\n", frames++);
                pcm.first_sample = endpoint.next_sample;
                continue;
            }
            if (event == INVALID)
                break;
            int decision = WebRtcVad_Process(vad, VOICE_VAD_RATE, samples, VOICE_VAD_FRAME);
            if (decision < 0)
                break;
            if (decision) {
                ++speech;
                if (frames < 25)
                    ++silent_preroll_hits;
            }
            event = voice_endpoint_decide(&endpoint, decision);
            if (event == ONSET || event == END)
                printf("%s frame=%u\n", event == ONSET ? "onset" : "end", frames);
            ++frames;
            pcm.first_sample = endpoint.next_sample;
        }
        if (!count && !ferror(input)) {
            printf("frames=%u activity=%u silent_preroll_hits=%u\n",
                   frames, speech, silent_preroll_hits);
            status = !frames || silent_preroll_hits;
        }
    }
    if (vad)
        WebRtcVad_Free(vad);
    if (input)
        fclose(input);
    return status;
}
