#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/dos.h>
#include <proto/exec.h>

#include <stdio.h>
#include <string.h>

#include "voice-audio-client.h"

static void release(struct VoiceAudioClient *client)
{
    if (client->events) {
        if (client->events->mp_Node.ln_Name)
            RemPort(client->events);
        DeleteMsgPort(client->events);
    }
    if (client->replies)
        DeleteMsgPort(client->replies);
    memset(client, 0, sizeof(*client));
}

int voice_audio_start(struct VoiceAudioClient *client, const char *program)
{
    memset(client, 0, sizeof(*client));
    snprintf(client->name, sizeof(client->name), "voice-audio.%p", (void *)FindTask(NULL));
    client->events = CreateMsgPort();
    client->replies = CreateMsgPort();
    BPTR segment = client->events && client->replies ? LoadSeg((CONST_STRPTR)program) : BNULL;
    BPTR input = segment ? Open((CONST_STRPTR)"NIL:", MODE_OLDFILE) : BNULL;
    if (!segment || !input) {
        if (segment)
            UnLoadSeg(segment);
        release(client);
        return 0;
    }
    client->events->mp_Node.ln_Name = client->name;
    client->events->mp_Node.ln_Pri = 0;
    AddPort(client->events);
    char arguments[64];
    snprintf(arguments, sizeof(arguments), "%s\n", client->name);
    struct Process *process = CreateNewProcTags(
        NP_Seglist, (IPTR)segment, NP_FreeSeglist, TRUE, NP_Name, (IPTR)"voice-audio",
        NP_CommandName, (IPTR)"voice-audio", NP_Cli, TRUE, NP_Arguments, (IPTR)arguments,
        NP_Input, (IPTR)input, NP_CloseInput, TRUE, NP_Output, (IPTR)Output(),
        NP_CloseOutput, FALSE, NP_StackSize, 65536, TAG_DONE);
    if (!process) {
        UnLoadSeg(segment);
        Close(input);
        release(client);
        return 0;
    }
    client->running = 1;
    /* READY arrives first; it may report that the devices did not open. */
    WaitPort(client->events);
    struct VoiceAudioEvent *ready = (struct VoiceAudioEvent *)GetMsg(client->events);
    LONG status = ready->type == VOICE_AUDIO_READY ? ready->status : -1;
    client->control = ready->control;
    ReplyMsg(&ready->message);
    if (status) {
        /* It does not serve commands after a failed READY: it only exits. */
        client->control = NULL;
        voice_audio_stop(client, NULL);
        return 0;
    }
    return 1;
}

LONG voice_audio_command(struct VoiceAudioClient *client, struct VoiceAudioCommand *command)
{
    if (!client->running || !client->control)
        return 0;
    command->message.mn_ReplyPort = client->replies;
    command->message.mn_Length = sizeof(*command);
    PutMsg(client->control, &command->message);
    WaitPort(client->replies);
    GetMsg(client->replies);
    return command->result;
}

ULONG voice_audio_signal(const struct VoiceAudioClient *client)
{
    return client->running ? 1UL << client->events->mp_SigBit : 0;
}

struct VoiceAudioEvent *voice_audio_next(struct VoiceAudioClient *client)
{
    return client->running ? (struct VoiceAudioEvent *)GetMsg(client->events) : NULL;
}

void voice_audio_done(struct VoiceAudioClient *client, struct VoiceAudioEvent *event)
{
    (void)client;
    ReplyMsg(&event->message);
}

void voice_audio_stop(struct VoiceAudioClient *client,
                      void (*handle)(struct VoiceAudioEvent *event))
{
    if (!client->running) {
        release(client);
        return;
    }
    if (client->control) {
        struct VoiceAudioCommand quit = {.type = VOICE_AUDIO_QUIT};
        quit.message.mn_ReplyPort = client->replies;
        quit.message.mn_Length = sizeof(quit);
        PutMsg(client->control, &quit.message);
        WaitPort(client->replies);
        GetMsg(client->replies);
    }
    /* Reply to every event until EXIT, which is the last. */
    for (int exited = 0; !exited;) {
        WaitPort(client->events);
        struct VoiceAudioEvent *event;
        while ((event = (struct VoiceAudioEvent *)GetMsg(client->events))) {
            exited |= event->type == VOICE_AUDIO_EXIT;
            if (handle)
                handle(event);
            ReplyMsg(&event->message);
        }
    }
    printf("voice_audio_closed=pass\n");
    fflush(stdout);
    release(client);
}
