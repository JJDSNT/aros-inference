/* Hosted AHI capture probe. Test hooks without requiring advertised record. */
#include <devices/ahi.h>
#include <dos/dos.h>
#include <exec/errors.h>
#include <exec/memory.h>
#include <time.h>
#include <stdlib.h>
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
    ULONG expected;
    IPTR lowest_stack;
    struct timespec first;
    struct timespec last;
    struct timespec first_signal;
    BOOL signal_seen;
};

static IPTR record_hook(struct Hook *hook, APTR audio, struct AHIRecordMessage *message)
{
    struct Capture *capture = hook->h_Data;
    const WORD *samples = message->ahirm_Buffer;
    (void)audio;
    if (message->ahirm_Type != AHIST_S16S || !samples ||
        message->ahirm_Length != (capture->expected ? capture->expected : 882) || samples == capture->previous) {
        ++capture->bad_blocks;
        return 0;
    }
    capture->previous = samples;
    IPTR stack = (IPTR)&stack - (IPTR)FindTask(NULL)->tc_SPLower;
    if (!capture->lowest_stack || stack < capture->lowest_stack)
        capture->lowest_stack = stack;
    clock_gettime(CLOCK_MONOTONIC, &capture->last);
    if (!capture->blocks)
        capture->first = capture->last;
    for (ULONG i = 0; i < message->ahirm_Length * 2; ++i) {
        ULONG amplitude = samples[i] < 0 ? -(LONG)samples[i] : samples[i];
        if (amplitude > capture->peak)
            capture->peak = amplitude;
    }
    if (!capture->signal_seen && capture->peak > 100) {
        capture->signal_seen = TRUE;
        capture->first_signal = capture->last;
    }
    ++capture->blocks;
    capture->frames += message->ahirm_Length;
    return 0;
}

static long long elapsed_ms(struct timespec a, struct timespec b)
{
    return (b.tv_sec - a.tv_sec) * 1000LL + (b.tv_nsec - a.tv_nsec) / 1000000LL;
}

static int check_capture(ULONG rate, unsigned cycles, unsigned ticks)
{
    struct Capture capture = {0};
    struct Hook hook = {.h_Entry = (HOOKFUNC)record_hook, .h_Data = &capture};
    struct AHIAudioCtrl *audio = AHI_AllocAudio(AHIA_AudioID, 0x00420002,
                                               AHIA_MixFreq, rate,
                                               AHIA_Channels, 1,
                                               AHIA_Sounds, 1,
                                               AHIA_RecordFunc, (IPTR)&hook,
                                               TAG_DONE);
    if (!audio) {
        puts("AHI_AllocAudio failed");
        return 1;
    }

    ULONG actual = 0;
    AHI_ControlAudio(audio, AHIC_MixFreq_Query, (IPTR)&actual, TAG_DONE);
    int failed = actual != rate;
    for (unsigned cycle = 0; cycle < cycles; ++cycle) {
        capture = (struct Capture){.expected = actual / 50};
        struct timespec begin, stop_begin, stop_end;
        clock_gettime(CLOCK_MONOTONIC, &begin);
        ULONG start = AHI_ControlAudio(audio, AHIC_Record, TRUE, TAG_DONE);
        Delay(ticks);
        clock_gettime(CLOCK_MONOTONIC, &stop_begin);
        ULONG stop = AHI_ControlAudio(audio, AHIC_Record, FALSE, TAG_DONE);
        clock_gettime(CLOCK_MONOTONIC, &stop_end);
        ULONG blocks = capture.blocks;
        Delay(10);
        printf("cycle=%u start=%lu stop=%lu blocks=%lu frames=%lu peak=%lu invalid=%lu after_stop=%lu\n",
               cycle, (unsigned long)start, (unsigned long)stop,
               (unsigned long)blocks, (unsigned long)capture.frames,
               (unsigned long)capture.peak, (unsigned long)capture.bad_blocks,
               (unsigned long)(capture.blocks - blocks));
        if (blocks)
            printf("rate=%lu first_callback_ms=%lld callback_span_ms=%lld stop_ms=%lld hook_stack_margin=%lu\n",
                   (unsigned long)actual, elapsed_ms(begin, capture.first),
                   elapsed_ms(capture.first, capture.last), elapsed_ms(stop_begin, stop_end),
                   (unsigned long)capture.lowest_stack);
        if (start || stop || !blocks || capture.bad_blocks || capture.blocks != blocks)
            failed = 1;
    }
    AHI_FreeAudio(audio);
    return failed;
}

static int check_duplex(BOOL endurance, BOOL disconnect)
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
    ULONG record_frames = 0;
    AHI_GetAudioAttrs(AHI_INVALID_ID, audio, AHIDB_MaxRecordSamples,
                      (IPTR)&record_frames, TAG_DONE);
    printf("advertised_record_frames=%lu\n", (unsigned long)record_frames);
    if (record_frames != 882) {
        AHI_FreeAudio(audio);
        return 1;
    }
    if (AHI_LoadSound(0, AHIST_SAMPLE, &sample, audio)) {
        AHI_FreeAudio(audio);
        return 1;
    }

    int failed = 0;
    for (unsigned order = (endurance || disconnect) ? 2 : 0; order < 3; ++order) {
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
        AHI_SetFreq(0, 44100, audio, AHISF_IMM);
        AHI_SetVol(0, 0x10000, 0x8000, audio, AHISF_IMM);
        struct timespec tone_begin, tone_end;
        clock_gettime(CLOCK_MONOTONIC, &tone_begin);
        for (unsigned segment = 0; segment < (endurance ? 30U : disconnect ? 4U : 1U); ++segment) {
            AHI_SetSound(0, 0, 0, 0, audio, AHISF_IMM);
            Delay(100);
        }
        clock_gettime(CLOCK_MONOTONIC, &tone_end);
        ULONG before = capture.blocks;
        if (disconnect) {
            printf("before_stop=%lu\n", (unsigned long)before);
            fflush(stdout);
        }
        ULONG stop = AHI_ControlAudio(audio, order == 1 ? AHIC_Play : AHIC_Record, FALSE, TAG_DONE);
        Delay(25);
        ULONG after = capture.blocks;
        ULONG finish = AHI_ControlAudio(audio, order == 1 ? AHIC_Record : AHIC_Play, FALSE, TAG_DONE);
        printf("order=%u start=%lu,%lu stop=%lu,%lu blocks=%lu,%lu invalid=%lu\n",
               order, (unsigned long)first, (unsigned long)second, (unsigned long)stop,
               (unsigned long)finish, (unsigned long)before, (unsigned long)after,
               (unsigned long)capture.bad_blocks);
        if (endurance && before) {
            printf("guest_elapsed_ms=%lld capture_span_ms=%lld frames=%lu first_signal_ms=%lld hook_stack_margin=%lu\n",
                   elapsed_ms(tone_begin, tone_end), elapsed_ms(capture.first, capture.last),
                   (unsigned long)capture.frames,
                   capture.signal_seen ? elapsed_ms(tone_begin, capture.first_signal) : -1,
                   (unsigned long)capture.lowest_stack);
        }
        if (first || second || stop || finish ||
            before < 25 || capture.bad_blocks || (order == 1 ? after <= before : after != before))
            failed = 1;
    }
    if (disconnect) {
        capture = (struct Capture){0};
        ULONG restart = AHI_ControlAudio(audio, AHIC_Play, TRUE, AHIC_Record, TRUE, TAG_DONE);
        AHI_SetSound(0, 0, 0, 0, audio, AHISF_IMM);
        Delay(100);
        ULONG stop = AHI_ControlAudio(audio, AHIC_Play, FALSE, AHIC_Record, FALSE, TAG_DONE);
        printf("restart=%lu stop=%lu blocks=%lu invalid=%lu\n",
               (unsigned long)restart, (unsigned long)stop, (unsigned long)capture.blocks,
               (unsigned long)capture.bad_blocks);
        if (restart || stop || !capture.blocks || capture.bad_blocks)
            failed = 1;
    }
    AHI_UnloadSound(0, audio);
    AHI_FreeAudio(audio);
    return failed;
}

static int check_device_read(struct AHIRequest *request, BOOL abort_pending)
{
    static WORD samples[44100 * 4];
    ULONG bytes = abort_pending ? sizeof(samples) : 17640;
    struct IORequest *io = (struct IORequest *)request;
    request->ahir_Std.io_Command = CMD_READ;
    request->ahir_Std.io_Data = samples;
    request->ahir_Std.io_Length = bytes;
    request->ahir_Frequency = 44100;
    request->ahir_Type = AHIST_S16S;
    SendIO(io);
    if (abort_pending)
        Delay(25);
    else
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
    if (abort_pending) {
        if (error != IOERR_ABORTED || !expired || !request->ahir_Std.io_Actual ||
            request->ahir_Std.io_Actual >= bytes)
            return 1;
        return check_device_read(request, FALSE);
    }
    return error || expired || request->ahir_Std.io_Actual != bytes;
}

int main(int argc, char **argv)
{
    BOOL abort_pending = argc == 2 && strcmp(argv[1], "--abort") == 0;
    BOOL device = abort_pending || (argc == 2 && strcmp(argv[1], "--device") == 0);
    BOOL timed = argc == 4;
    ULONG rate = timed ? strtoul(argv[1], NULL, 10) : 44100;
    unsigned loops = timed ? strtoul(argv[2], NULL, 10) : 2;
    unsigned ticks = timed ? strtoul(argv[3], NULL, 10) : 80;
    BOOL endurance = argc == 2 && strcmp(argv[1], "--duplex-long") == 0;
    BOOL reopen = argc == 2 && strcmp(argv[1], "--reopen") == 0;
    BOOL disconnect = argc == 2 && strcmp(argv[1], "--duplex-loss") == 0;
    BOOL duplex = disconnect || endurance || (argc == 2 && strcmp(argv[1], "--duplex") == 0);
    if ((argc != 1 && !device && !duplex && !timed && !reopen) || !rate || !loops || !ticks)
        return 2;
    int status = 1;
    struct MsgPort *port = CreateMsgPort();
    struct AHIRequest *request = port ? (struct AHIRequest *)CreateIORequest(port, sizeof(*request)) : NULL;
    if (request) {
        request->ahir_Version = 4;
        if (!OpenDevice((CONST_STRPTR)AHINAME, device ? 0 : AHI_NO_UNIT, (struct IORequest *)request, 0)) {
            AHIBase = (struct Library *)request->ahir_Std.io_Device;
            ULONG memory = AvailMem(MEMF_ANY);
            status = device ? check_device_read(request, abort_pending) :
                     duplex ? check_duplex(endurance, disconnect) : reopen ? 0 : check_capture(rate, loops, ticks);
            if (reopen) {
                for (unsigned cycle = 0; cycle < 20; ++cycle) {
                    status |= check_capture(44100, 1, 60);
                    printf("reopen=%u free=%lu\n", cycle, (unsigned long)AvailMem(MEMF_ANY));
                }
            }
            printf("free_before=%lu free_after=%lu status=%d\n", (unsigned long)memory,
                   (unsigned long)AvailMem(MEMF_ANY), status);
            CloseDevice((struct IORequest *)request);
        }
        DeleteIORequest((struct IORequest *)request);
    }
    if (port)
        DeleteMsgPort(port);
    return status;
}
