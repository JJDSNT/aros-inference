#include "voice-client.h"

#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>

static void release_ports(struct VoiceClient *client)
{
    if (client->events) {
        RemPort(client->events);
        DeleteMsgPort(client->events);
    }
    if (client->replies)
        DeleteMsgPort(client->replies);
    client->events = client->replies = NULL;
}

int voice_client_start(struct VoiceClient *client, const char *model, const char *mode)
{
    memset(client, 0, sizeof(*client));
    snprintf(client->name, sizeof(client->name), "voice-worker.%p", (void *)FindTask(NULL));
    client->events = CreateMsgPort();
    client->replies = CreateMsgPort();
    char arguments[256];
    int length = snprintf(arguments, sizeof(arguments), "%s \"%s\" %s\n", client->name, model, mode);
    BPTR segment = BNULL, input = BNULL;
    if (client->events && client->replies && length > 0 && (size_t)length < sizeof(arguments) &&
        !strchr(model, '"')) {
        segment = LoadSeg((CONST_STRPTR)"PROGDIR:voice-worker");
        input = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
    }
    if (!segment || !input) {
        if (segment)
            UnLoadSeg(segment);
        if (input)
            Close(input);
        release_ports(client);
        return 0;
    }
    client->events->mp_Node.ln_Name = client->name;
    client->events->mp_Node.ln_Pri = 0;
    AddPort(client->events);
    struct CommandLineInterface *cli = Cli();
    IPTR stack = cli ? cli->cli_DefaultStack * CLI_DEFAULTSTACK_UNIT : 0;
    if (stack < 262144)
        stack = 262144;
    BPTR error = ErrorOutput() ? ErrorOutput() : Output();
    fflush(stdout);
    /* Read the ID before the new process can run and exit. */
    Forbid();
    struct Process *worker = CreateNewProcTags(
        NP_Seglist, (IPTR)segment, NP_FreeSeglist, TRUE, NP_Name, (IPTR)"voice-worker",
        NP_CommandName, (IPTR)"voice-worker", NP_Cli, TRUE, NP_Arguments, (IPTR)arguments,
        NP_Input, (IPTR)input, NP_CloseInput, TRUE, NP_Output, (IPTR)Output(),
        NP_CloseOutput, FALSE, NP_Error, (IPTR)error, NP_CloseError, FALSE,
        NP_StackSize, stack, NP_NotifyOnDeath, TRUE, TAG_DONE);
    if (worker) {
        client->worker = &worker->pr_Task;
        client->worker_id = GetETaskID(&worker->pr_Task);
    }
    Permit();
    if (!worker) {
        UnLoadSeg(segment);
        Close(input);
        release_ports(client);
        return 0;
    }
    return 1;
}

static void collect_replies(struct VoiceClient *client)
{
    struct Message *message;
    while ((message = GetMsg(client->replies))) {
        FreeVec(message);
        --client->outstanding;
    }
}

int voice_client_send(struct VoiceClient *client, ULONG type, const char *text,
                      const char *replay, const char *stt_model)
{
    if (!client->control)
        return 0;
    struct VoiceCommand *command = AllocVec(sizeof(*command), MEMF_PUBLIC | MEMF_CLEAR);
    if (!command)
        return 0;
    command->message.mn_ReplyPort = client->replies;
    command->message.mn_Length = sizeof(*command);
    command->type = type;
    snprintf(command->text, sizeof(command->text), "%s", text ? text : "");
    snprintf(command->replay, sizeof(command->replay), "%s", replay ? replay : "");
    snprintf(command->stt_model, sizeof(command->stt_model), "%s", stt_model ? stt_model : "");
    ++client->outstanding;
    Forbid();
    PutMsg(client->control, &command->message);
    if ((type == VOICE_STOP || type == VOICE_QUIT) && ChildStatus(client->worker_id) == CHILD_ACTIVE)
        Signal(client->worker, SIGBREAKF_CTRL_C);
    Permit();
    return 1;
}

struct VoiceEvent *voice_client_next(struct VoiceClient *client, ULONG extra, ULONG *received,
                                     int *exited)
{
    *received = 0;
    *exited = 0;
    ULONG mask = (1UL << client->events->mp_SigBit) | (1UL << client->replies->mp_SigBit) |
                 SIGF_CHILD | extra;
    for (;;) {
        collect_replies(client);
        struct VoiceEvent *event = (struct VoiceEvent *)GetMsg(client->events);
        if (event) {
            if (event->type == VOICE_READY)
                client->control = event->control;
            return event;
        }
        if (ChildStatus(client->worker_id) != CHILD_ACTIVE) {
            *exited = 1;
            return NULL;
        }
        ULONG signals = Wait(mask);
        if (signals & extra) {
            *received = signals & extra;
            return NULL;
        }
    }
}

void voice_client_done(struct VoiceClient *client, struct VoiceEvent *event)
{
    (void)client;
    ReplyMsg(&event->message);
}

int voice_client_finish(struct VoiceClient *client)
{
    ChildWait(client->worker_id);
    ChildFree(client->worker_id);
    /* The worker returns every command before it exits. */
    collect_replies(client);
    int complete = client->outstanding == 0;
    /* A worker that exits normally has every event back first. Events left
     * by a worker that died would go to its deleted reply port: drop them. */
    while (GetMsg(client->events))
        ;
    release_ports(client);
    client->control = NULL;
    client->worker = NULL;
    return complete;
}
