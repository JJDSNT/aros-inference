/* Hosted capture input for the WebRTC VAD probe. The sampler only copies PCM. */
#include "ahi_vad_input.h"

#include <devices/ahi.h>
#include <dos/dos.h>
#include <proto/ahi.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <time.h>
#include <utility/hooks.h>

struct Library *AHIBase;

enum { slots = 8 };
struct Block {
    int16_t samples[VOICE_VAD_FRAME];
    uint64_t first;
};

struct Input {
    struct Block blocks[slots];
    unsigned head, count, received, dropped, invalid;
    uint64_t next_sample;
    int inject_gap;
};

static IPTR sampler(struct Hook *hook, APTR audio, struct AHIRecordMessage *message)
{
    struct Input *input = hook->h_Data;
    (void)audio;
    if (message->ahirm_Type != AHIST_S16S || !message->ahirm_Buffer ||
        message->ahirm_Length != VOICE_VAD_FRAME) {
        ++input->invalid;
        return 0;
    }
    uint64_t first = input->next_sample;
    input->next_sample += VOICE_VAD_FRAME;
    ++input->received;
    if (input->count == slots || (input->inject_gap && input->received == 121)) {
        ++input->dropped;
        return 0;
    }
    struct Block *block = &input->blocks[(input->head + input->count) % slots];
    const WORD *stereo = message->ahirm_Buffer;
    for (unsigned i = 0; i < VOICE_VAD_FRAME; ++i)
        block->samples[i] = ((int32_t)stereo[2 * i] + stereo[2 * i + 1]) / 2;
    block->first = first;
    ++input->count;
    return 0;
}

static int capture(unsigned seconds, struct Input *input,
                   int (*consume)(void *, const struct VoicePcm *), void *user)
{
    struct Hook hook = {.h_Entry = (HOOKFUNC)sampler, .h_Data = input};
    struct AHIAudioCtrl *audio = AHI_AllocAudio(AHIA_AudioID, 0x00420002,
                                              AHIA_MixFreq, VOICE_VAD_RATE,
                                              AHIA_Channels, 1, AHIA_Sounds, 1,
                                              AHIA_RecordFunc, (IPTR)&hook, TAG_DONE);
    if (!audio)
        return 1;
    ULONG rate = 0;
    AHI_ControlAudio(audio, AHIC_MixFreq_Query, (IPTR)&rate, TAG_DONE);
    ULONG start = rate == VOICE_VAD_RATE ?
        AHI_ControlAudio(audio, AHIC_Record, TRUE, TAG_DONE) : AHIE_UNKNOWN;
    printf("ahi_capture_rate=%lu start=%lu\n", (unsigned long)rate, (unsigned long)start);
    fflush(stdout);
    int status = start != 0;
    int interrupted = 0;
    if (!status) {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        const time_t deadline = now.tv_sec + seconds;
        while (now.tv_sec < deadline) {
            if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
                interrupted = 1;
                break;
            }
            struct Block block;
            /* The hosted ALSA sampler runs in a guest task on this non-SMP
             * guest. Do not hold Forbid while running VAD or doing I/O. */
            Forbid();
            unsigned count = input->count;
            if (count) {
                block = input->blocks[input->head];
                input->head = (input->head + 1) % slots;
                --input->count;
            }
            Permit();
            if (count) {
                struct VoicePcm pcm = {block.samples, VOICE_VAD_FRAME, VOICE_VAD_RATE, 1, block.first};
                if (consume(user, &pcm)) {
                    status = 1;
                    break;
                }
            } else {
                Delay(1);
            }
            clock_gettime(CLOCK_MONOTONIC, &now);
        }
        ULONG stop = AHI_ControlAudio(audio, AHIC_Record, FALSE, TAG_DONE);
        unsigned received = input->received;
        Delay(3);
        printf("ahi_stop=%lu interrupted=%d blocks=%u dropped=%u invalid=%u after_stop=%u\n",
               (unsigned long)stop, interrupted, received, input->dropped, input->invalid,
               input->received - received);
        status |= stop != 0 || input->received != received || input->invalid || !received;
    }
    AHI_FreeAudio(audio);
    return status;
}

int ahi_vad_run(unsigned seconds, int inject_gap,
                int (*consume)(void *, const struct VoicePcm *), void *user)
{
    struct Input input = {.inject_gap = inject_gap};
    struct MsgPort *port = CreateMsgPort();
    struct AHIRequest *request = port ? (struct AHIRequest *)CreateIORequest(port, sizeof(*request)) : NULL;
    int status = 1;
    if (request) {
        request->ahir_Version = 4;
        if (!OpenDevice((CONST_STRPTR)AHINAME, AHI_NO_UNIT, (struct IORequest *)request, 0)) {
            AHIBase = (struct Library *)request->ahir_Std.io_Device;
            status = capture(seconds, &input, consume, user);
            CloseDevice((struct IORequest *)request);
        }
        DeleteIORequest((struct IORequest *)request);
    }
    if (port)
        DeleteMsgPort(port);
    return status;
}
