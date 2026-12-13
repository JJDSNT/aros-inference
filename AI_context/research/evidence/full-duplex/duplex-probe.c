/* Capture (AHI_AllocAudio record hook, 16 kHz, like voice-audio) while
 * ahi.device unit 0 plays a tone in the middle. Prints, every 500 ms,
 * the capture blocks received and the peak level in that interval. */
#include <devices/ahi.h>
#include <exec/memory.h>
#include <proto/ahi.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <utility/hooks.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

struct Library *AHIBase;
#include <dos/dostags.h>
static volatile int hog_stop;
static volatile ULONG hog_running;
static void hog(void)
{
    volatile double x = 1;
    ++hog_running;
    while (!hog_stop)
        for (int i = 0; i < 100000; ++i) x = x * 1.0000001 + 1e-9;
    --hog_running;
}
static volatile ULONG blocks, invalid;
static volatile LONG peak;

static IPTR sampler(struct Hook *hook, APTR audio, struct AHIRecordMessage *m)
{
    (void)hook; (void)audio;
    if (m->ahirm_Type != AHIST_S16S || !m->ahirm_Buffer) { ++invalid; return 0; }
    const WORD *s = m->ahirm_Buffer;
    for (ULONG i = 0; i < 2 * m->ahirm_Length; ++i) {
        LONG v = s[i] < 0 ? -s[i] : s[i];
        if (v > peak) peak = v;
    }
    ++blocks;
    return 0;
}

static void report(const char *phase, int ticks)
{
    for (int i = 0; i < ticks; ++i) {
        ULONG b0 = blocks; peak = 0;
        Delay(25);
        printf("probe phase=%s blocks=%lu peak=%ld\n", phase, (unsigned long)(blocks - b0), (long)peak);
        fflush(stdout);
    }
}

int main(void)
{
    struct MsgPort *port = CreateMsgPort();
    struct AHIRequest *ahi = (struct AHIRequest *)CreateIORequest(port, sizeof(struct AHIRequest));
    ahi->ahir_Version = 4;
    if (OpenDevice((CONST_STRPTR)AHINAME, AHI_NO_UNIT, (struct IORequest *)ahi, 0)) { puts("probe no_ahi"); return 20; }
    AHIBase = (struct Library *)ahi->ahir_Std.io_Device;
    struct Hook hook = {.h_Entry = (HOOKFUNC)sampler};
    struct AHIAudioCtrl *audio = AHI_AllocAudio(AHIA_AudioID, 0x00420002, AHIA_MixFreq, 16000,
        AHIA_Channels, 1, AHIA_Sounds, 1, AHIA_RecordFunc, (IPTR)&hook, TAG_DONE);
    if (!audio || AHI_ControlAudio(audio, AHIC_Record, TRUE, TAG_DONE)) { puts("probe no_record"); return 20; }
    report("before", 6);
    struct Process *h = CreateNewProcTags(NP_Entry, (IPTR)hog, NP_Name, (IPTR)"probe hog",
                                          NP_Priority, 0, TAG_DONE);
    report(h ? "cpu_hog_pri0" : "no_hog", 6);
    hog_stop = 1;
    while (hog_running) Delay(1);
    report("hog_stopped", 2);

    struct MsgPort *pport = CreateMsgPort();
    struct AHIRequest *play = (struct AHIRequest *)CreateIORequest(pport, sizeof(struct AHIRequest));
    play->ahir_Version = 4;
    if (OpenDevice((CONST_STRPTR)AHINAME, 0, (struct IORequest *)play, 0)) { puts("probe no_unit"); return 20; }
    report("unit_open", 4);
    ULONG n = 22050 * 4;
    WORD *tone = AllocVec(n * 2, MEMF_PUBLIC);
    for (ULONG i = 0; i < n; ++i) tone[i] = (WORD)(3000 * sin(2 * M_PI * 440 * i / 22050.0));
    play->ahir_Std.io_Command = CMD_WRITE; play->ahir_Std.io_Data = tone;
    play->ahir_Std.io_Length = n * 2; play->ahir_Std.io_Offset = 0;
    play->ahir_Type = AHIST_M16S; play->ahir_Frequency = 22050;
    play->ahir_Volume = 0x10000; play->ahir_Position = 0x8000; play->ahir_Link = NULL;
    SendIO((struct IORequest *)play);
    report("playing", 8);
    WaitIO((struct IORequest *)play);
    printf("probe write_error=%d actual=%lu\n", play->ahir_Std.io_Error, (unsigned long)play->ahir_Std.io_Actual);
    report("after_write_unit_open", 4);
    CloseDevice((struct IORequest *)play);
    report("unit_closed", 4);
    AHI_ControlAudio(audio, AHIC_Record, FALSE, TAG_DONE);
    Delay(3);
    AHI_FreeAudio(audio);
    CloseDevice((struct IORequest *)ahi);
    printf("probe done invalid=%lu\n", (unsigned long)invalid);
    return 0;
}
