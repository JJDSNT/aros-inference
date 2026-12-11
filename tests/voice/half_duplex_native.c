/* Bounded VO9 turn using the qualified native replay clients and AHI. */
#include "ahi_pcm_input.h"

#include <devices/ahi.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>

enum { rate = 16000, seconds = 4, max_samples = rate * seconds };
static int16_t utterance[max_samples], reply[22050 * 20];

struct Capture {
    size_t used;
};

static int collect(void *data, const struct VoicePcm *pcm)
{
    struct Capture *capture = data;
    if (pcm->rate != rate || pcm->generation != 1 ||
        pcm->first_sample != capture->used || pcm->count > max_samples - capture->used)
        return 1;
    memcpy(utterance + capture->used, pcm->samples, pcm->count * sizeof(*utterance));
    capture->used += pcm->count;
    return 0;
}

static size_t read_pcm(const char *path, int16_t *pcm, size_t capacity)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return 0;
    size_t bytes = fread(pcm, 1, capacity * sizeof(*pcm), file);
    int valid = bytes % sizeof(*pcm) == 0 && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    return valid ? bytes / sizeof(*pcm) : 0;
}

static int save_utterance(size_t samples)
{
    FILE *file = fopen("SYS:turn.pcm", "wb");
    if (!file)
        return 0;
    size_t written = fwrite(utterance, sizeof(*utterance), samples, file);
    return fclose(file) == 0 && written == samples;
}

static int playback(size_t samples)
{
    struct MsgPort *port = CreateMsgPort();
    if (!port)
        return 0;
    struct AHIRequest *request = (struct AHIRequest *)CreateIORequest(port, sizeof(*request));
    int played = 0;
    if (request) {
        request->ahir_Version = 4;
        struct IORequest *io = (struct IORequest *)request;
        if (!OpenDevice((CONST_STRPTR)AHINAME, 0, io, 0)) {
            request->ahir_Std.io_Command = CMD_WRITE;
            request->ahir_Std.io_Data = reply;
            request->ahir_Std.io_Length = samples * sizeof(*reply);
            request->ahir_Frequency = 22050;
            request->ahir_Type = AHIST_M16S;
            request->ahir_Volume = 0x10000;
            request->ahir_Position = 0x8000;
            int status = DoIO(io);
            size_t bytes = request->ahir_Std.io_Actual;
            printf("ahi_playback=%d bytes=%lu\n", status, (unsigned long)bytes);
            played = !status && bytes == samples * sizeof(*reply);
            CloseDevice(io);
        }
        DeleteIORequest((struct IORequest *)request);
    }
    DeleteMsgPort(port);
    return played;
}

static char *read_transcript(char *text, size_t capacity)
{
    FILE *log = fopen("SYS:turn-stt.log", "r");
    if (!log)
        return NULL;
    char line[256];
    int found = 0;
    while (fgets(line, sizeof(line), log)) {
        const char prefix[] = "native_transcript=";
        if (!strncmp(line, prefix, sizeof(prefix) - 1)) {
            const char *value = line + sizeof(prefix) - 1;
            size_t bytes = strcspn(value, "\r\n");
            if (bytes < capacity) {
                memcpy(text, value, bytes);
                text[bytes] = 0;
                found = 1;
            }
            break;
        }
    }
    fclose(log);
    return found ? text : NULL;
}

static int command(const char *name)
{
    LONG result = SystemTags((CONST_STRPTR)name, TAG_DONE);
    if (result)
        fprintf(stderr, "turn command status=%ld: %s\n", (long)result, name);
    return result == 0;
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 20;
    size_t samples;
    if (!strcmp(argv[1], "--live")) {
        struct Capture capture = {0};
        puts("phase=capture");
        fflush(stdout);
        if (ahi_pcm_run(rate, seconds, 0, collect, &capture) || capture.used < rate * 3)
            return 20;
        samples = capture.used;
    } else {
        samples = read_pcm(argv[1], utterance, max_samples);
        if (!samples)
            return 20;
        puts("phase=replay");
    }

    printf("phase=input_closed samples=%lu\n", (unsigned long)samples);
    int energy = 0;
    for (size_t i = 0; i < samples; ++i)
        if (utterance[i] > 128 || utterance[i] < -128)
            energy = 1;
    if (!energy) {
        puts("turn=silent_no_reply");
        return 0;
    }
    if (!save_utterance(samples))
        return 20;

    puts("phase=recognize");
    if (!command("C:Copy SYS:stt/inference.library SYS:Libs/inference.library QUIET") ||
        !command("C:stt-fbank SYS:turn.pcm SYS:turn.f32") ||
        !command("C:jvscribe-library >SYS:turn-stt.log SYS:jvscribe.ort SYS:turn.f32 "
                 "SYS:turn.scores SYS:tokens.txt"))
        return 20;
    char text[128];
    if (!read_transcript(text, sizeof(text)))
        return 20;
    printf("turn_transcript=%s\n", text);
    if (strcmp(text, "ol\xc3\xa1 mundo")) {
        puts("turn=unsupported_transcript");
        return 0;
    }

    puts("phase=synthesize");
    if (!command("C:Copy SYS:tts/inference.library SYS:Libs/inference.library QUIET") ||
        !command("C:piper-library >SYS:turn-tts.log SYS:faber.ort SYS:response.in SYS:response.pcm"))
        return 20;
    samples = read_pcm("SYS:response.pcm", reply, sizeof(reply) / sizeof(reply[0]));
    if (!samples)
        return 20;
    puts("phase=playback");
    fflush(stdout);
    if (!playback(samples))
        return 20;
    puts("turn=complete");
    return 0;
}
