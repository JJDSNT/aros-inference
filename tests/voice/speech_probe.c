/* Track A probe. Without --speak, the probe leaves playback untouched. */
#include <devices/speech.h>
#include <proto/exec.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 1 && (argc != 2 || strcmp(argv[1], "--speak") != 0))
        return 2;

    int status = 1;
    struct MsgPort *port = CreateMsgPort();
    if (!port)
        return status;
    struct IOSpeech *io = (struct IOSpeech *)CreateIORequest(port, sizeof(*io));
    if (!io)
        goto done;
    if (OpenDevice((CONST_STRPTR)SPEECHNAME, 0, (struct IORequest *)io, 0) != 0) {
        puts("speech.device open failed");
        goto done;
    }

    struct SpeechDeviceQuery query = {0};
    io->ios_APIVersion = SPEECH_API_VERSION;
    io->ios_Req.io_Command = SDCMD_QUERY;
    io->ios_Req.io_Data = &query;
    io->ios_Req.io_Length = sizeof(query);
    int error = DoIO((struct IORequest *)io);
    if (error || io->ios_Req.io_Actual != sizeof(query) ||
        query.sdq_Size < sizeof(query) || query.sdq_APIVersion != SPEECH_API_VERSION ||
        !query.sdq_DefaultEngine || !query.sdq_Engines || !query.sdq_EngineCount) {
        printf("speech query failed error=%d\n", error);
        goto close;
    }

    const struct SpeechEngineInfo *engine = query.sdq_Engines[0];
    if (!engine || engine->sei_Size < offsetof(struct SpeechEngineInfo, sei_Voices) ||
        !engine->sei_Name || !engine->sei_Languages || !engine->sei_Languages[0] ||
        strcmp((const char *)engine->sei_Name, "narrator") != 0 ||
        strcmp((const char *)engine->sei_Languages[0], "en-US") != 0 ||
        !(engine->sei_Capabilities & SPEECHCAP_PLAYBACK)) {
        puts("unsupported speech catalog");
        goto close;
    }
    printf("speech query passed engine=%s language=%s caps=%lx\n",
           (const char *)engine->sei_Name, (const char *)engine->sei_Languages[0],
           (unsigned long)engine->sei_Capabilities);
    if (argc == 2) {
        char text[] = "Hello from AROS.";
        struct TagItem tags[] = {
            {SPEECHA_Engine, (IPTR)"narrator"},
            {SPEECHA_Language, (IPTR)"en-US"},
            {TAG_DONE, 0}
        };
        io->ios_Attrs = tags;
        io->ios_Req.io_Command = CMD_WRITE;
        io->ios_Req.io_Data = text;
        io->ios_Req.io_Length = strlen(text);
        error = DoIO((struct IORequest *)io);
        printf("speech write error=%d bytes=%lu\n", error, (unsigned long)io->ios_Req.io_Actual);
        io->ios_Attrs = NULL;
        io->ios_Req.io_Data = NULL;
        if (error || io->ios_Req.io_Actual != strlen(text))
            goto close;
    }
    status = 0;
close:
    CloseDevice((struct IORequest *)io);
done:
    if (io)
        DeleteIORequest((struct IORequest *)io);
    DeleteMsgPort(port);
    return status;
}
