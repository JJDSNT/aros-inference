/* Hosted AHI capture probe. Test hooks without requiring advertised record. */
#include <devices/ahi.h>
#include <dos/dos.h>
#include <proto/ahi.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <utility/hooks.h>

struct Library *AHIBase;

struct Capture {
    ULONG blocks;
    ULONG frames;
    ULONG bad_blocks;
    ULONG peak;
    const WORD *previous;
};

static IPTR record_hook(struct Hook *hook, APTR audio, struct AHIRecordMessage *message)
{
    struct Capture *capture = hook->h_Data;
    const WORD *samples = message->ahirm_Buffer;
    (void)audio;
    if (message->ahirm_Type != AHIST_S16S || !samples ||
        message->ahirm_Length != 882 || samples == capture->previous) {
        ++capture->bad_blocks;
        return 0;
    }
    capture->previous = samples;
    for (ULONG i = 0; i < message->ahirm_Length * 2; ++i) {
        ULONG amplitude = samples[i] < 0 ? -(LONG)samples[i] : samples[i];
        if (amplitude > capture->peak)
            capture->peak = amplitude;
    }
    ++capture->blocks;
    capture->frames += message->ahirm_Length;
    return 0;
}

static int check_capture(void)
{
    struct Capture capture = {0};
    struct Hook hook = {.h_Entry = (HOOKFUNC)record_hook, .h_Data = &capture};
    struct AHIAudioCtrl *audio = AHI_AllocAudio(AHIA_AudioID, 0x00420002,
                                               AHIA_MixFreq, 44100,
                                               AHIA_Channels, 1,
                                               AHIA_Sounds, 1,
                                               AHIA_RecordFunc, (IPTR)&hook,
                                               TAG_DONE);
    if (!audio) {
        puts("AHI_AllocAudio failed");
        return 1;
    }

    int failed = 0;
    for (unsigned cycle = 0; cycle < 2; ++cycle) {
        capture = (struct Capture){0};
        ULONG start = AHI_ControlAudio(audio, AHIC_Record, TRUE, TAG_DONE);
        Delay(80);
        ULONG stop = AHI_ControlAudio(audio, AHIC_Record, FALSE, TAG_DONE);
        ULONG blocks = capture.blocks;
        Delay(10);
        printf("cycle=%u start=%lu stop=%lu blocks=%lu frames=%lu peak=%lu invalid=%lu after_stop=%lu\n",
               cycle, (unsigned long)start, (unsigned long)stop,
               (unsigned long)blocks, (unsigned long)capture.frames,
               (unsigned long)capture.peak, (unsigned long)capture.bad_blocks,
               (unsigned long)(capture.blocks - blocks));
        if (start || stop || blocks < 25 || capture.bad_blocks || capture.blocks != blocks)
            failed = 1;
    }
    AHI_FreeAudio(audio);
    return failed;
}

static int check_duplex(void)
{
    static WORD tone[44100 * 5];
    for (unsigned i = 0; i < sizeof(tone) / sizeof(*tone); ++i)
        tone[i] = (WORD)(400 * sin(6.283185307179586 * 660 * i / 44100));
    struct AHISampleInfo sample = {AHIST_M16S, tone, sizeof(tone) / sizeof(*tone)};
    struct Capture capture = {0};
    struct Hook hook = {.h_Entry = (HOOKFUNC)record_hook, .h_Data = &capture};
    struct AHIAudioCtrl *audio = AHI_AllocAudio(AHIA_AudioID, 0x00420002,
                                               AHIA_MixFreq, 44100,
                                               AHIA_Channels, 1,
                                               AHIA_Sounds, 1,
                                               AHIA_RecordFunc, (IPTR)&hook,
                                               TAG_DONE);
    if (!audio)
        return 1;
    if (AHI_LoadSound(0, AHIST_SAMPLE, &sample, audio)) {
        AHI_FreeAudio(audio);
        return 1;
    }

    int failed = 0;
    for (unsigned order = 0; order < 3; ++order) {
        capture = (struct Capture){0};
        ULONG first = 0;
        ULONG second;
        if (order == 2) {
            second = AHI_ControlAudio(audio, AHIC_Play, TRUE, AHIC_Record, TRUE, TAG_DONE);
        } else {
            first = AHI_ControlAudio(audio, order ? AHIC_Record : AHIC_Play, TRUE, TAG_DONE);
            Delay(5);
            second = AHI_ControlAudio(audio, order ? AHIC_Play : AHIC_Record, TRUE, TAG_DONE);
        }
        AHI_SetSound(0, 0, 0, 0, audio, AHISF_IMM);
        AHI_SetFreq(0, 44100, audio, AHISF_IMM);
        AHI_SetVol(0, 0x10000, 0x8000, audio, AHISF_IMM);
        Delay(100);
        ULONG before = capture.blocks;
        ULONG stop = AHI_ControlAudio(audio, order == 1 ? AHIC_Play : AHIC_Record, FALSE, TAG_DONE);
        Delay(25);
        ULONG after = capture.blocks;
        ULONG finish = AHI_ControlAudio(audio, order == 1 ? AHIC_Record : AHIC_Play, FALSE, TAG_DONE);
        printf("order=%u start=%lu,%lu stop=%lu,%lu blocks=%lu,%lu invalid=%lu\n",
               order, (unsigned long)first, (unsigned long)second, (unsigned long)stop,
               (unsigned long)finish, (unsigned long)before, (unsigned long)after,
               (unsigned long)capture.bad_blocks);
        if (first || second || stop || finish ||
            before < 25 || capture.bad_blocks || (order == 1 ? after <= before : after != before))
            failed = 1;
    }
    AHI_UnloadSound(0, audio);
    AHI_FreeAudio(audio);
    return failed;
}

static int check_device_read(struct AHIRequest *request)
{
    static WORD samples[4410 * 2];
    struct IORequest *io = (struct IORequest *)request;
    request->ahir_Std.io_Command = CMD_READ;
    request->ahir_Std.io_Data = samples;
    request->ahir_Std.io_Length = sizeof(samples);
    request->ahir_Frequency = 44100;
    request->ahir_Type = AHIST_S16S;
    SendIO(io);
    for (unsigned tick = 0; tick < 150 && !CheckIO(io); ++tick)
        Delay(1);
    BOOL expired = !CheckIO(io);
    if (expired)
        AbortIO(io);
    int error = WaitIO(io);
    ULONG peak = 0;
    for (unsigned i = 0; i < sizeof(samples) / sizeof(*samples); ++i) {
        ULONG amplitude = samples[i] < 0 ? -(LONG)samples[i] : samples[i];
        if (amplitude > peak)
            peak = amplitude;
    }
    printf("read=%d expired=%d bytes=%lu peak=%lu\n", error, !!expired,
           (unsigned long)request->ahir_Std.io_Actual, (unsigned long)peak);
    return error || expired || request->ahir_Std.io_Actual != sizeof(samples);
}

int main(int argc, char **argv)
{
    BOOL device = argc == 2 && strcmp(argv[1], "--device") == 0;
    BOOL duplex = argc == 2 && strcmp(argv[1], "--duplex") == 0;
    if (argc != 1 && !device && !duplex)
        return 2;
    int status = 1;
    struct MsgPort *port = CreateMsgPort();
    struct AHIRequest *request = port ? (struct AHIRequest *)CreateIORequest(port, sizeof(*request)) : NULL;
    if (request) {
        request->ahir_Version = 4;
        if (!OpenDevice((CONST_STRPTR)AHINAME, device ? 0 : AHI_NO_UNIT, (struct IORequest *)request, 0)) {
            AHIBase = (struct Library *)request->ahir_Std.io_Device;
            status = device ? check_device_read(request) : duplex ? check_duplex() : check_capture();
            CloseDevice((struct IORequest *)request);
        }
        DeleteIORequest((struct IORequest *)request);
    }
    if (port)
        DeleteMsgPort(port);
    return status;
}
