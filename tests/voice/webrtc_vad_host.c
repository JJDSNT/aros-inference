/* WebRTC GMM VAD host probe, independent of the AEC3/APM pipeline. */
#include "common_audio/vad/include/webrtc_vad.h"

#include <stdint.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    FILE *input = fopen(argv[1], "rb");
    VadInst *vad = WebRtcVad_Create();
    int status = 1;
    if (input && vad && !WebRtcVad_Init(vad) && !WebRtcVad_set_mode(vad, 1)) {
        int16_t samples[320];
        unsigned frames = 0, speech = 0, silent_preroll_hits = 0;
        size_t count;
        while ((count = fread(samples, 1, sizeof(samples), input)) == sizeof(samples)) {
            int decision = WebRtcVad_Process(vad, 16000, samples, 320);
            if (decision < 0)
                break;
            if (decision) {
                ++speech;
                if (frames < 25)
                    ++silent_preroll_hits;
            }
            ++frames;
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
